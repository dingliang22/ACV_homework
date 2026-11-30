#pragma once

#include "processing.hpp"

#include <filesystem>
#include <string>

namespace hw2 {
    struct Config {
        std::string method = "combined";
        double threshold = 0.105, saturationMax = 0.4;
        int closingRadius = 1;
        std::size_t minimumArea = 100;
        double lowRatio = 1.0;
    };

    struct Timings {
        double binarizing = 0, morphology = 0, components = 0, properties = 0, drawing = 0, thinning = 0;
    };

    struct Result {
        Image binary, finalMask, annotated, skeleton;
        Plane structure;
        Labels labels;
        std::vector<Region> regions;
        Metrics metrics;
        Timings times;
        int thinningIterations = 0;
    };

    Config loadConfig(const std::filesystem::path& path);
    void saveConfig(const Config& config, const std::filesystem::path& path);
    Result process(const Image& image, const Config& config, bool skeleton = true);
    void runDataset(const std::filesystem::path& root, const std::string& method, const std::string& selected,
                    int repeats = 3);
    void tune(const std::filesystem::path& root);
    void runTaipei(const std::filesystem::path& root, int repeats = 3);
    std::filesystem::path findRoot();
    int application(int argc, char** argv);
} // namespace hw2
