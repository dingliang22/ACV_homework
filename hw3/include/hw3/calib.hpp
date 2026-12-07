#pragma once

#include <string>
#include <vector>

namespace hw3 {
    struct Camera {
        std::string name;
        double fx = 0, fy = 0, cx = 0, cy = 0; // oriIntrinsics
        double k[4] = {};                      // fisheye distortion k1..k4
        double R[9] = {}, t[3] = {};           // world -> camera, row-major
        double C[3] = {};                      // camera centre in world = -R^T t
        double visStart = 0, visEnd = 0;
    };

    struct TopView {
        int w = 1354, h = 1632;
        double ppm = 95.0, cx = 676.5, cy = 815.5; // pixels per metre, principal point
        double carHalfW = 1.13, carHalfL = 2.586;  // car body mask half sizes (m)
    };

    std::vector<Camera> loadCameras(const std::string& stitchJson); // order: left, front, right, back
    TopView loadTopView(const std::string& paramYaml);
} // namespace hw3
