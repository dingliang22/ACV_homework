#pragma once

#include <cmath>
#include <vector>

#include "hw3/calib.hpp"
#include "hw3/image.hpp"
#include "hw3/pipeline.hpp"

namespace hw3 {
    // top-view pixel (x',y') <-> world (X,Y); image y points down, world Y points forward
    inline double worldX(const TopView& t, double xp) { return (xp - t.cx) / t.ppm; }
    inline double worldY(const TopView& t, double yp) { return (t.cy - yp) / t.ppm; }
    inline double topX(const TopView& t, double X) { return t.cx + X * t.ppm; }
    inline double topY(const TopView& t, double Y) { return t.cy - Y * t.ppm; }
    inline bool inCar(const TopView& t, double X, double Y) { return std::fabs(X) < t.carHalfW && std::fabs(Y) < t.carHalfL; }

    struct Warps {
        TopView tv;
        std::vector<Camera> cams;
        std::vector<Image> src, warp; // fisheye images, warped top-view images
        std::vector<Map> maps;        // top view -> fisheye
    };

    std::vector<Image> loadCams(const Paths& p);
    Map buildMap(const Camera& cam, const TopView& tv, int imgW, int imgH); // inverse warping table of one camera
    Warps buildWarps(const Paths& p);                                       // loads data, builds the four warped images
    Image stitch(const Warps& w, double band);                              // band = 0.6 gives the slide's blending, 0 = hard seam
} // namespace hw3
