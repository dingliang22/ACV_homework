#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

#ifdef HW3_OPENCV
#include <opencv2/core.hpp>
#endif
#include "hw3/image.hpp"
#include "hw3/pipeline.hpp"

namespace {
    namespace fs = std::filesystem;

    fs::path findRoot() {
        for (auto p = fs::current_path();; p = p.parent_path()) {
            if (fs::is_directory(p / "hw3_img")) {
                return p;
            }
            if (fs::is_directory(p / "hw3" / "hw3_img")) {
                return p / "hw3";
            }
            if (p == p.parent_path()) {
                break;
            }
        }
#ifdef HW3_SOURCE_DIR
        if (fs::is_directory(fs::path(HW3_SOURCE_DIR) / "hw3_img")) {
            return HW3_SOURCE_DIR;
        }
#endif
        throw std::runtime_error("Run from the homework folder or specify --root PATH");
    }

    int application(int argc, char** argv) {
#ifdef HW3_OPENCV
        cv::setNumThreads(1); // single thread, fair comparison with the hand-written version
#endif
        fs::path root;
        std::string action, set = "set_A";
        int repeats = 3;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            auto value = [&]() {
                if (++i >= argc) {
                    throw std::invalid_argument("Missing value for " + arg);
                }
                return std::string(argv[i]);
            };
            if (arg == "--root") {
                root = value();
            } else if (arg == "--action") {
                action = value();
            } else if (arg == "--set") {
                set = value();
            } else if (arg == "--repeats") {
                repeats = std::stoi(value());
            } else if (arg == "--help") {
                std::cout << "hw3 [--root PATH] [--set set_A] [--action panorama|forward|warp|stitch|lines|bonus|all] [--repeats 3]\n";
                return 0;
            } else {
                throw std::invalid_argument("Unknown argument: " + arg);
            }
        }
        if (root.empty()) {
            root = findRoot();
        }
        if (repeats < 1 || repeats > 20) {
            throw std::invalid_argument("Repeats must be 1..20");
        }
        const hw3::Paths paths = hw3::makePaths(root, set, repeats);
        auto run = [&](const std::string& cmd) {
            hw3::requireInputs(paths, cmd); // check every needed file first, so nothing fails half way
            if (cmd == "panorama") {
                hw3::runPanorama(paths);
            } else if (cmd == "forward") {
                hw3::runForward(paths);
            } else if (cmd == "warp") {
                hw3::runWarp(paths);
            } else if (cmd == "stitch") {
                hw3::runStitch(paths);
            } else if (cmd == "lines") {
                hw3::runLines(paths);
            } else if (cmd == "bonus") {
                hw3::runBonus(paths);
            } else if (cmd == "all") {
                hw3::runTiming(paths); // every question, then the timing table
            } else {
                throw std::invalid_argument("Unknown action: " + cmd);
            }
            std::cout << "Results in " << paths.result.string() << "\n";
        };
        if (!action.empty()) {
            run(action);
            return 0;
        }
        for (const auto& f : hw3::missingInputs(paths, "all")) { // warn at start-up in menu mode
            std::cout << "Warning: missing " << f.string() << "\n";
        }
        for (;;) {
            std::cout << "\n===== HW3 / " << hw3::backendName() << " =====\n"
                      << "1. Q1 omnidirectional image -> panorama\n"
                      << "2. Q2 forward warping (X/Y range of every camera)\n"
                      << "3. Q2 inverse warping (four top-view images)\n"
                      << "4. Q3 stitching + comparison with reference_topview\n"
                      << "5. Q4 edge detection and parking-line labels\n"
                      << "6. Bonus projective-transform top view\n"
                      << "7. Run everything and print the timing table\n0. Exit\nSelect: ";
            std::string choice;
            if (!std::getline(std::cin, choice) || choice == "0") {
                break;
            }
            try {
                if (choice == "1") {
                    run("panorama");
                } else if (choice == "2") {
                    run("forward");
                } else if (choice == "3") {
                    run("warp");
                } else if (choice == "4") {
                    run("stitch");
                } else if (choice == "5") {
                    run("lines");
                } else if (choice == "6") {
                    run("bonus");
                } else if (choice == "7") {
                    run("all");
                } else {
                    std::cout << "Invalid selection\n";
                }
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << '\n';
            }
        }
        return 0;
    }
} // namespace

int main(int argc, char** argv) {
    try {
        return application(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
