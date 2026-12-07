#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace hw3 {
    struct Paths {
        std::filesystem::path root;   // .../hw3
        std::filesystem::path data;   // folder with stitch.json, param.yaml, set_A
        std::filesystem::path result; // output folder of this backend
        std::string set = "set_A";
        int repeats = 3; // timing repetitions
    };

    Paths makePaths(const std::filesystem::path& root, const std::string& set, int repeats);
    // Input files needed by an action ("panorama", "forward", "warp", "stitch", "lines", "bonus", "all"); returns the ones that do not exist.
    std::vector<std::filesystem::path> missingInputs(const Paths& p, const std::string& action);
    // Throws one error that lists every missing file, before any work starts.
    void requireInputs(const Paths& p, const std::string& action);

    void runPanorama(const Paths& p); // Q1
    void runForward(const Paths& p);  // Q2: forward warping, X/Y range of every camera
    void runWarp(const Paths& p);     // Q2: inverse warping, four top-view images
    void runStitch(const Paths& p);   // Q3: stitching and comparison with the reference
    void runLines(const Paths& p);    // Q4: edge detection and parking-line labels
    void runBonus(const Paths& p);    // Bonus: projective transform top view
    void runTiming(const Paths& p);   // time every stage and print the table
} // namespace hw3
