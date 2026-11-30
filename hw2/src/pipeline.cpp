#include "hw2/pipeline.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <regex>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace hw2 {
    namespace fs = std::filesystem;

    namespace {
        using Clock = std::chrono::steady_clock;

        double seconds(Clock::time_point t) {
            return std::chrono::duration<double>(Clock::now() - t).count();
        }

        constexpr const char* names[] = {"forest_junction", "hill_road", "paddy_road", "urban_grid"};

        void validate(const Config& c) {
            if ((c.method != "color" && c.method != "structure" && c.method != "combined") ||
                !std::isfinite(c.threshold) || c.threshold <= 0 || c.threshold > 1 || !std::isfinite(c.saturationMax) ||
                c.saturationMax < 0 || c.saturationMax > 1 || c.closingRadius < 0 || c.closingRadius > 10 ||
                c.minimumArea > 1000000 || !std::isfinite(c.lowRatio) || c.lowRatio <= 0 || c.lowRatio > 1) {
                throw std::invalid_argument("Invalid pipeline configuration");
            }
        }

        double median(std::vector<double> v) {
            std::sort(v.begin(), v.end());
            return v[v.size() / 2];
        }

        void execute(const fs::path& imagePath, const fs::path& gtPath, const fs::path& destination,
                     const Config& config, const std::string& name, int repeats) {
            const Image image = loadImage(imagePath);
            const bool hasGt = fs::is_regular_file(gtPath);
            Image gt;
            if (hasGt) {
                gt = loadImage(gtPath, true);
            }
            std::vector<Timings> samples;
            // Warm up using the same input; only subsequent processing runs enter the timing table.
            Result result = process(image, config, false);
            for (int repeat = 0; repeat < repeats; ++repeat) {
                result = process(image, config, false);
                samples.push_back(result.times);
            }
            auto medianField = [&](double Timings::* member) {
                std::vector<double> v;
                for (auto t : samples) {
                    v.push_back(t.*member);
                }
                return median(v);
            };
            result.times = {medianField(&Timings::binarizing), medianField(&Timings::morphology),
                            medianField(&Timings::components), medianField(&Timings::properties),
                            medianField(&Timings::drawing),    0};
            auto t = Clock::now();
            result.skeleton = thin4(result.finalMask, result.thinningIterations);
            result.times.thinning = seconds(t);
            const int skeletonRegions = label4(result.skeleton).count;
            if (skeletonRegions != result.labels.count) {
                throw std::runtime_error("Thinning changed 4-connectivity");
            }
            fs::create_directories(destination);
            saveBmp(result.binary, destination / "binary.bmp");
            saveBmp(result.finalMask, destination / "final.bmp");
            saveBmp(result.annotated, destination / "regions.bmp");
            saveBmp(result.skeleton, destination / "skeleton.bmp");
            if (hasGt) {
                result.metrics = evaluate(result.finalMask, gt);
            }
            const auto& m = result.metrics;
            const auto& tm = result.times;
            std::cout << backendName() << " / " << config.method << " / " << name
                      << ": regions=" << result.labels.count;
            if (hasGt) {
                std::cout << " IoU=" << m.iou << " precision=" << m.precision << " recall=" << m.recall
                          << " SAD=" << m.sad;
            }
            std::cout << " skeleton_regions=" << skeletonRegions << '\n' << std::flush;
            for (const auto& region : result.regions) {
                std::cout << "  Region " << region.label << ": area=" << region.area << " centroid=(" << region.cx
                          << ", " << region.cy << ") axis=" << region.axisLength
                          << " px orientation=" << region.orientation << " deg CCW\n";
            }
            const auto longest = std::max_element(result.regions.begin(), result.regions.end(),
                [](const Region& a, const Region& b) { return a.axisLength < b.axisLength; });
            if (longest != result.regions.end()) {
                std::cout << "  Longest axis: region=" << longest->label << " length=" << longest->axisLength
                          << " px orientation=" << longest->orientation << " deg CCW\n";
            }
            std::cout << "  Time (seconds, median of " << repeats << " runs):\n"
                      << "  binarizing=" << tm.binarizing << " morphology=" << tm.morphology
                      << " connected_components=" << tm.components << " property_analysis=" << tm.properties
                      << " drawing=" << tm.drawing << "\n  thinning=" << tm.thinning
                      << " iterations=" << result.thinningIterations << '\n';
        }
    } // namespace

    Config loadConfig(const fs::path& path) {
        std::ifstream in(path);
        if (!in) {
            throw std::runtime_error("Missing configuration: " + path.string() + "; choose menu 3 first");
        }
        Config c;
        std::string key;
        while (in >> key) {
            if (key == "method") {
                in >> c.method;
            } else if (key == "threshold") {
                in >> c.threshold;
            } else if (key == "saturation_max") {
                in >> c.saturationMax;
            } else if (key == "closing_radius") {
                in >> c.closingRadius;
            } else if (key == "low_ratio") {
                in >> c.lowRatio;
            } else if (key == "minimum_area") {
                in >> c.minimumArea;
            } else {
                throw std::runtime_error("Unknown setting: " + key);
            }
            if (!in) {
                throw std::runtime_error("Malformed setting: " + key);
            }
        }
        validate(c);
        return c;
    }

    void saveConfig(const Config& c, const fs::path& path) {
        validate(c);
        if (!path.parent_path().empty()) {
            fs::create_directories(path.parent_path());
        }
        std::ofstream out(path);
        out << std::setprecision(12) << "method " << c.method << "\nthreshold " << c.threshold << "\nsaturation_max "
            << c.saturationMax << "\nclosing_radius " << c.closingRadius << "\nminimum_area " << c.minimumArea
            << "\nlow_ratio " << c.lowRatio << '\n';
        if (!out) {
            throw std::runtime_error("Cannot save configuration");
        }
    }

    Result process(const Image& image, const Config& config, bool skeleton) {
        validate(config);
        Result r;
        auto t = Clock::now();
        auto f = extract(image, config.method != "color");
        r.binary = threshold(f, config.method, config.threshold, config.saturationMax);
        const auto weak = threshold(f, config.method, config.threshold * config.lowRatio, config.saturationMax);
        r.times.binarizing = seconds(t);
        t = Clock::now();
        r.finalMask = closeMask(weak, config.closingRadius);
        r.times.morphology = seconds(t);
        t = Clock::now();
        r.labels = label4(r.finalMask);
        retainRegions(r.finalMask, r.labels, config.minimumArea, r.binary);
        r.times.components = seconds(t);
        t = Clock::now();
        r.regions = measure(r.labels);
        r.times.properties = seconds(t);
        t = Clock::now();
        r.annotated = drawRegions(r.finalMask, r.regions, 1);
        r.times.drawing = seconds(t);
        r.structure = std::move(f.ridge);
        if (skeleton) {
            t = Clock::now();
            r.skeleton = thin4(r.finalMask, r.thinningIterations);
            r.times.thinning = seconds(t);
        }
        return r;
    }

    void runDataset(const fs::path& root, const std::string& method, const std::string& selected, int repeats) {
        if (repeats < 1 || repeats > 20) {
            throw std::invalid_argument("Repeats must be 1..20");
        }
        const auto cfg = loadConfig(root / "config" / (method + ".txt"));
        if (cfg.method != method) {
            throw std::runtime_error("Configuration method mismatch");
        }
        const auto output = root / "hw2_img_result" / backendName() / method;
        fs::create_directories(output);
        bool found = false;
        for (const auto* name : names) {
            if (selected != "all" && selected != name) {
                continue;
            }
            found = true;
            execute(root / "hw2_img" / (std::string(name) + ".bmp"),
                    root / "hw2_img" / (std::string(name) + "_mask.bmp"), output / name, cfg, name, repeats);
        }
        if (!found) {
            throw std::invalid_argument("Unknown image: " + selected);
        }
    }

    void tune(const fs::path& root) {
        std::vector<Features> features;
        std::vector<Image> truths;
        for (int i = 0; i < 3; ++i) {
            features.push_back(extract(loadBmp(root / "hw2_img" / (std::string(names[i]) + ".bmp"))));
            truths.push_back(loadBmp(root / "hw2_img" / (std::string(names[i]) + "_mask.bmp"), true));
            std::cout << "Loaded training features: " << names[i] << '\n' << std::flush;
        }
        fs::create_directories(root / "config");
        for (const std::string method : {"color", "structure", "combined"}) {
            Config best;
            best.method = method;
            best.closingRadius = 0;
            best.minimumArea = 0;
            double bestScore = -1;
            auto assess = [&](const Config& c) {
                std::array<double, 3> scores{};
                for (int i = 0; i < 3; ++i) {
                    const auto raw = threshold(features[i], method, c.threshold, c.saturationMax);
                    const auto weak = threshold(features[i], method, c.threshold * c.lowRatio, c.saturationMax);
                    auto finalMask = closeMask(weak, c.closingRadius);
                    auto labels = label4(finalMask);
                    retainRegions(finalMask, labels, c.minimumArea, raw);
                    scores[i] = evaluate(finalMask, truths[i]).iou;
                }
                const double score = (scores[0] + scores[1] + scores[2]) / 3;
                return score;
            };
            for (double gate : (method == "combined" ? std::vector<double>{.3, .4, .5, 1} : std::vector<double>{1})) {
                const int start = method == "color" ? 20 : 4, end = method == "color" ? 80 : 36;
                for (int step = start; step <= end; ++step) {
                    Config c{method, step * (method == "color" ? .01 : .005), gate, 0, 0};
                    double score = assess(c);
                    if (score > bestScore) {
                        bestScore = score;
                        best = c;
                    }
                }
            }
            const auto chosen = best;
            bestScore = -1;
            for (double ratio : (method == "color" ? std::vector<double>{1} : std::vector<double>{.5, .7, .85, 1})) {
                for (int radius : {0, 1, 2, 3, 4}) {
                    for (std::size_t area : {0, 50, 200, 500}) {
                        auto c = chosen;
                        c.lowRatio = ratio;
                        c.closingRadius = radius;
                        c.minimumArea = area;
                        double score = assess(c);
                        // The road-structure pipeline must include a connectivity repair step.
                        if ((method == "color" || radius > 0) && score > bestScore) {
                            bestScore = score;
                            best = c;
                        }
                    }
                }
            }
            saveConfig(best, root / "config" / (method + ".txt"));
            std::cout << "Selected " << method << ": macro train IoU=" << bestScore << ", threshold=" << best.threshold
                      << ", saturation=" << best.saturationMax << ", closing radius=" << best.closingRadius
                      << ", min area=" << best.minimumArea << ", low ratio=" << best.lowRatio << '\n'
                      << std::flush;
        }
    }

    void runTaipei(const fs::path& root, int repeats) {
        const auto directory = root / "hw2_img";
        const auto output = root / "hw2_img_result" / backendName() / "taipei";
        const auto config = loadConfig(root / "config" / "combined.txt");
        std::map<std::string, std::map<int, fs::path>> scenes;
        const std::regex pattern(R"(^(.+)_(20|50|100)m\.(png|bmp)$)", std::regex::icase);
        for (const auto& entry : fs::directory_iterator(directory)) {
            if (!entry.is_regular_file()) continue;
            std::smatch match;
            const auto filename = entry.path().filename().string();
            if (!std::regex_match(filename, match, pattern)) continue;
            auto& slot = scenes[match[1].str()][std::stoi(match[2].str())];
            if (!slot.empty()) throw std::runtime_error("Duplicate scene/scale: " + slot.string() + " and " + filename);
            slot = entry.path();
        }
        if (scenes.size() != 4)
            std::cout << "Found " << scenes.size() << " scenes; homework requires 4 scenes with 3 scales each.\n";
        int processed = 0;
        for (const auto& [scene, scales] : scenes) {
            std::cout << "\nScene: " << scene << " (using config/combined.txt)\n";
            int width = 0, height = 0;
            for (int scale : {20, 50, 100}) {
                const auto name = scene + "_" + std::to_string(scale) + "m";
                const auto found = scales.find(scale);
                if (found == scales.end()) {
                    std::cout << "Pending input: " << name << ".png\n";
                    continue;
                }
                const auto& input = found->second;
                const auto image = loadImage(input);
                if (width && (image.width != width || image.height != height)) {
                    std::cout << "Warning: " << input.filename().string() << " is "
                              << image.width << 'x' << image.height << "; first scale is "
                              << width << 'x' << height
                              << ". Processing original pixels; recapture with matching dimensions for the homework.\n";
                }
                if (!width) { width = image.width; height = image.height; }
                auto mask = directory / (name + "_mask.png");
                if (!fs::is_regular_file(mask)) mask = directory / (name + "_mask.bmp");
                execute(input, mask, output / name, config, name, repeats);
                ++processed;
            }
        }
        if (scenes.empty()) std::cout << "Example filename: urban_20m.png (inside hw2_img)\n";
        std::cout << "Taipei images processed: " << processed << " / 12\n";
    }
} // namespace hw2
