#pragma once

#include "hw3/calib.hpp"

namespace hw3 {
    constexpr double kMaxTheta = 1.75; // rad, beyond this the point is outside the lens image circle

    // World (X,Y,Z) -> fisheye image (u = column, v = row). False if theta > kMaxTheta or behind the camera.
    bool worldToImage(const Camera& cam, double X, double Y, double Z, double& u, double& v);
    // Fisheye image (u,v) -> intersection of the viewing ray with the ground Z = 0. False for rays above the horizon.
    bool imageToGround(const Camera& cam, double u, double v, double& X, double& Y);
    // Solve theta*(1 + k1 th^2 + k2 th^4 + k3 th^6 + k4 th^8) = thetaD with Newton's method.
    double invertTheta(const double k[4], double thetaD, int* iterations = nullptr);
} // namespace hw3
