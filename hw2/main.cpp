#include "hw2/pipeline.hpp"

#include <iostream>
#include <stdexcept>
#ifdef HW2_OPENCV
#include <opencv2/core.hpp>
#endif

namespace hw2 {
    std::filesystem::path findRoot() {
        for (auto p = std::filesystem::current_path();; p = p.parent_path()) {
            if (std::filesystem::is_directory(p / "hw2_img")) {
                return p;
            }
            if (std::filesystem::is_directory(p / "hw2" / "hw2_img")) {
                return p / "hw2";
            }
            if (p == p.parent_path()) {
                break;
            }
        }
#ifdef HW2_SOURCE_DIR
        if (std::filesystem::is_directory(std::filesystem::path(HW2_SOURCE_DIR) / "hw2_img")) {
            return HW2_SOURCE_DIR;
        }
#endif
        throw std::runtime_error("Run from the homework folder or specify --root PATH");
    }

    int application(int argc, char** argv) {
#ifdef HW2_OPENCV
        cv::setNumThreads(1);
#endif
        std::filesystem::path root;
        std::string action, method = "combined", image = "all";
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
            } else if (arg == "--method") {
                method = value();
            } else if (arg == "--image") {
                image = value();
            } else if (arg == "--repeats") {
                repeats = std::stoi(value());
            } else if (arg == "--help") {
                std::cout << "hw2 [--root PATH] [--action run|tune|compare|taipei|all] [--method color|structure|combined] "
                             "[--image all|forest_junction|hill_road|paddy_road|urban_grid] [--repeats 3]\n";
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
        auto run = [&](const std::string& cmd) {
            if (cmd == "tune") {
                tune(root);
            } else if (cmd == "run") {
                runDataset(root, method, image, repeats);
            } else if (cmd == "compare" || cmd == "all") {
                for (const std::string m : {"color", "structure", "combined"}) {
                    runDataset(root, m, "all", repeats);
                }
                if (cmd == "all") {
                    runTaipei(root, repeats);
                }
            } else if (cmd == "taipei") {
                runTaipei(root, repeats);
            } else {
                throw std::invalid_argument("Unknown action: " + cmd);
            }
        };
        if (!action.empty()) {
            run(action);
            return 0;
        }
        for (;;) {
            std::cout << "\n===== HW2 / " << backendName() << " =====\n"
                      << "1. Color baseline\n2. Color + road structure (includes skeleton)\n"
                      << "3. Tune parameters on the three TRAIN images\n4. Compare all methods on all four images\n"
                      << "5. Taipei bonus: all scenes at 20m / 50m / 100m (PNG or BMP)\n"
                      << "6. Run everything: all methods + Taipei bonus (current parameters)\n0. Exit\nSelect: ";
            std::string choice;
            if (!std::getline(std::cin, choice) || choice == "0") {
                break;
            }
            try {
                if (choice == "1" || choice == "2") {
                    std::cout << "Image: 1 forest / 2 hill / 3 paddy / 4 urban / 5 all: ";
                    std::string selected;
                    if (!std::getline(std::cin, selected)) {
                        break;
                    }
                    if (selected == "1") {
                        image = "forest_junction";
                    } else if (selected == "2") {
                        image = "hill_road";
                    } else if (selected == "3") {
                        image = "paddy_road";
                    } else if (selected == "4") {
                        image = "urban_grid";
                    } else if (selected == "5") {
                        image = "all";
                    } else {
                        std::cout << "Invalid image\n";
                        continue;
                    }
                    method = choice == "1" ? "color" : "combined";
                    run("run");
                } else if (choice == "3") {
                    run("tune");
                } else if (choice == "4") {
                    run("compare");
                } else if (choice == "5") {
                    run("taipei");
                } else if (choice == "6") {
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
} // namespace hw2

int main(int argc, char** argv) {
    try {
        return hw2::application(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
