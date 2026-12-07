#include "hw3/pipeline.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

#include "hw3/calib.hpp"
#include "hw3/fisheye.hpp"
#include "hw3/image.hpp"
#include "hw3/timing.hpp"
#include "hw3/topview.hpp"

namespace hw3 {
    namespace fs = std::filesystem;

    Paths makePaths(const fs::path& root, const std::string& set, int repeats) {
        Paths p;
        p.root = root;
        p.set = set;
        p.repeats = repeats;
        for (const auto& e : fs::directory_iterator(root / "hw3_img")) { // the folder name contains a ligature, so search by content
            if (e.is_directory() && fs::exists(e.path() / "stitch.json")) {
                p.data = e.path();
            }
        }
        if (p.data.empty()) {
            throw std::runtime_error("Cannot find the folder holding stitch.json under " + (root / "hw3_img").string());
        }
        p.result = root / "hw3_img_result" / backendName();
        fs::create_directories(p.result);
        return p;
    }

    std::vector<fs::path> missingInputs(const Paths& p, const std::string& action) {
        std::vector<fs::path> need;
        const fs::path set = p.data / p.set;
        auto cams = [&](std::initializer_list<int> ids) {
            need.push_back(p.data / "stitch.json");
            need.push_back(p.data / "param.yaml");
            for (int i : ids) {
                need.push_back(set / ("Camera" + std::to_string(i) + ".jpg"));
            }
        };
        if (action == "panorama" || action == "all") {
            need.push_back(p.root / "hw3_img" / "360degree.bmp");
        }
        if (action == "forward" || action == "warp" || action == "lines" || action == "all") {
            cams({0, 1, 2, 3});
        }
        if (action == "stitch" || action == "all") {
            cams({0, 1, 2, 3});
            need.push_back(set / "reference_topview.jpg");
        }
        if (action == "bonus") {
            cams({0, 2});
        }
        std::vector<fs::path> missing;
        for (const auto& f : need) {
            if (!fs::is_regular_file(f) && std::find(missing.begin(), missing.end(), f) == missing.end()) {
                missing.push_back(f);
            }
        }
        return missing;
    }

    void requireInputs(const Paths& p, const std::string& action) {
        const auto missing = missingInputs(p, action);
        if (!missing.empty()) {
            std::string msg = "Missing input file(s) for '" + action + "':";
            for (const auto& f : missing) {
                msg += "\n  " + f.string();
            }
            throw std::runtime_error(msg);
        }
    }

    namespace {
        std::string out(const Paths& p, const std::string& name) { return (p.result / name).string(); }

        const std::uint8_t kColors[4][3] = {{255, 128, 0}, {0, 200, 0}, {0, 0, 255}, {0, 200, 255}}; // B,G,R per camera
    } // namespace

    // ---------------------------------------------------------------- Q1
    void runPanorama(const Paths& p) {
        const Image src = loadImage((p.root / "hw3_img" / "360degree.bmp").string());
        const int cx = 512, cy = 512, W = 1024, H = 512;
        const double pi = std::acos(-1.0);
        Map m(W, H);
        for (int r = 0; r < H; ++r) {          // row    = r (radius in pixels)
            for (int a = 0; a < W; ++a) {      // column = theta, 1 pixel = 2*pi/1024
                const double th = a * 2.0 * pi / W;
                const std::size_t i = static_cast<std::size_t>(r) * W + a;
                m.x[i] = static_cast<float>(r * std::cos(th) + cx); // inverse warping: (r,theta) -> (x,y)
                m.y[i] = static_cast<float>(r * std::sin(th) + cy);
            }
        }
        Image pano;
        const double ms = timeMs("Q1 panorama remap", p.repeats, [&] { pano = remap(src, m); });
        std::cout << "Q1 panorama " << pano.w << "x" << pano.h << " from " << src.w << "x" << src.h << ", " << std::fixed << std::setprecision(2)
                  << ms << " ms\n";
        saveImage(out(p, "q1_panorama.bmp"), pano);
        // r = 0 at the top is the formula of the slide; flip vertically so the far scene is on top (easier to read)
        Image flip(W, H, src.c);
        for (int y = 0; y < H; ++y) {
            std::copy(pano.px(0, H - 1 - y), pano.px(0, H - 1 - y) + W * src.c, flip.px(0, y));
        }
        saveImage(out(p, "q1_panorama_flipped.bmp"), flip);
    }

    // ---------------------------------------------------------------- Q2 forward warping
    void runForward(const Paths& p) {
        const auto cams = loadCameras((p.data / "stitch.json").string());
        const TopView tv = loadTopView((p.data / "param.yaml").string());
        std::vector<Image> src;
        timeMs("Load 4 fisheye JPEG", p.repeats, [&] { src = loadCams(p); });
        Image all(tv.w, tv.h, 3);
        std::cout << "Q2 forward warping (image -> world, ground Z=0), theta <= " << kMaxTheta << " rad\n";
        for (int c = 0; c < 4; ++c) {
            Image sparse(tv.w, tv.h, 3);
            double xmin = 1e30, xmax = -1e30, ymin = 1e30, ymax = -1e30;
            double ixmin = 1e30, ixmax = -1e30, iymin = 1e30, iymax = -1e30; // only inside the top view
            long hit = 0, skipped = 0, plotted = 0, newton = 0;
            for (int v = 0; v < src[c].h; ++v) {
                for (int u = 0; u < src[c].w; ++u) {
                    const double xn = (u - cams[c].cx) / cams[c].fx, yn = (v - cams[c].cy) / cams[c].fy;
                    int it = 0;
                    const double th = invertTheta(cams[c].k, std::hypot(xn, yn), &it);
                    newton += it;
                    double X, Y;
                    if (th > kMaxTheta || !imageToGround(cams[c], u, v, X, Y)) {
                        ++skipped; // outside the lens circle or above the horizon
                        continue;
                    }
                    ++hit;
                    xmin = std::min(xmin, X);
                    xmax = std::max(xmax, X);
                    ymin = std::min(ymin, Y);
                    ymax = std::max(ymax, Y);
                    const int xp = static_cast<int>(std::lround(tv.cx + X * tv.ppm)), yp = static_cast<int>(std::lround(tv.cy - Y * tv.ppm));
                    if (xp < 0 || yp < 0 || xp >= tv.w || yp >= tv.h) {
                        continue;
                    }
                    ixmin = std::min(ixmin, X);
                    ixmax = std::max(ixmax, X);
                    iymin = std::min(iymin, Y);
                    iymax = std::max(iymax, Y);
                    ++plotted;
                    std::copy(src[c].px(u, v), src[c].px(u, v) + 3, sparse.px(xp, yp));
                    std::copy(kColors[c], kColors[c] + 3, all.px(xp, yp));
                }
            }
            std::cout << std::fixed << std::setprecision(2) << "  Camera" << c << " " << cams[c].name << ": rays on ground " << hit << ", skipped "
                      << skipped << ", avg Newton iterations " << std::setprecision(1) << double(newton) / (src[c].w * src[c].h) << "\n"
                      << std::setprecision(2) << "    X [" << xmin << ", " << xmax << "] m  Y [" << ymin << ", " << ymax << "] m (all hits)\n"
                      << "    X [" << ixmin << ", " << ixmax << "] m  Y [" << iymin << ", " << iymax << "] m (inside the " << tv.w << "x" << tv.h
                      << " top view, " << plotted << " px)\n";
            saveImage(out(p, "q2_forward_cam" + std::to_string(c) + ".bmp"), sparse);
        }
        saveImage(out(p, "q2_forward_all.bmp"), all);
    }

    // ---------------------------------------------------------------- Q2 inverse warping
    void runWarp(const Paths& p) {
        std::cout << "Q2 inverse warping (top view (x',y') -> world (X,Y) -> fisheye (u,v))\n";
        Warps w;
        w.cams = loadCameras((p.data / "stitch.json").string());
        w.tv = loadTopView((p.data / "param.yaml").string());
        w.src = loadCams(p);
        w.maps.assign(4, Map(0, 0));
        w.warp.assign(4, Image());
        const double tMap = timeMs("Q2 build maps (4 cameras)", p.repeats, [&] {
            for (int i = 0; i < 4; ++i) {
                w.maps[i] = buildMap(w.cams[i], w.tv, w.src[i].w, w.src[i].h);
            }
        });
        const double tRemap = timeMs("Q2 remap (4 cameras)", p.repeats, [&] {
            for (int i = 0; i < 4; ++i) {
                w.warp[i] = remap(w.src[i], w.maps[i]);
            }
        });
        std::cout << std::fixed << std::setprecision(1) << "  build maps " << tMap << " ms, remap " << tRemap << " ms (4 cameras)\n";
        for (int i = 0; i < 4; ++i) {
            saveImage(out(p, "q2_warp_cam" + std::to_string(i) + ".bmp"), w.warp[i]);
        }
    }

    // ---------------------------------------------------------------- Q3 stitching
    namespace {
        void compare(const Image& a, const Image& ref, const std::string& label, Image* diff) {
            double sum = 0;
            long n = 0;
            if (diff) {
                *diff = Image(a.w, a.h, 3);
            }
            for (int y = 0; y < a.h; ++y) {
                for (int x = 0; x < a.w; ++x) {
                    const std::uint8_t *p = a.px(x, y), *q = ref.px(x, y);
                    const bool pb = p[0] + p[1] + p[2] == 0, qb = q[0] + q[1] + q[2] == 0;
                    if (pb || qb) {
                        continue;
                    }
                    int d = 0;
                    for (int k = 0; k < 3; ++k) {
                        d += std::abs(p[k] - q[k]);
                        if (diff) {
                            diff->px(x, y)[k] = static_cast<std::uint8_t>(std::min(255, std::abs(p[k] - q[k]) * 2));
                        }
                    }
                    sum += d / 3.0;
                    ++n;
                }
            }
            std::cout << "  " << label << ": mean absolute difference vs reference = " << std::fixed << std::setprecision(2) << sum / std::max(1L, n)
                      << " (0-255, " << n << " compared px)\n";
        }
    } // namespace

    void runStitch(const Paths& p) {
        std::cout << "Q3 stitching\n";
        const Warps w = buildWarps(p);
        Image top;
        timeMs("Q3 stitch (blend 0.6)", p.repeats, [&] { top = stitch(w, 0.6); });
        const Image hard = stitch(w, 0.0);
        saveImage(out(p, "q3_topview.bmp"), top);
        saveImage(out(p, "q3_topview_hardseam.bmp"), hard);
        const Image ref = loadImage((p.data / p.set / "reference_topview.jpg").string());
        if (ref.w != top.w || ref.h != top.h) {
            std::cout << "  reference size differs, comparison skipped\n";
            return;
        }
        Image diff;
        compare(top, ref, "blended  ", &diff);
        compare(hard, ref, "hard seam", nullptr);
        saveImage(out(p, "q3_diff_vs_reference.bmp"), diff);
    }
} // namespace hw3

namespace hw3 {
    void runTiming(const Paths& p) {
        runPanorama(p);
        runForward(p);
        runWarp(p);
        runStitch(p);
        runLines(p);
        runBonus(p);
        printTimings(backendName(), p.repeats);
    }
} // namespace hw3
