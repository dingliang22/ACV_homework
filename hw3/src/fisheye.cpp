#include "hw3/fisheye.hpp"

#include <cmath>

namespace hw3 {
    namespace {
        double distort(const double k[4], double th) {
            const double t2 = th * th;
            return th * (1 + t2 * (k[0] + t2 * (k[1] + t2 * (k[2] + t2 * k[3]))));
        }
    } // namespace

    double invertTheta(const double k[4], double thetaD, int* iterations) {
        double th = thetaD; // good start: distortion is mild
        int it = 0;
        for (; it < 30; ++it) {
            const double t2 = th * th;
            const double f = th * (1 + t2 * (k[0] + t2 * (k[1] + t2 * (k[2] + t2 * k[3])))) - thetaD;
            const double df = 1 + t2 * (3 * k[0] + t2 * (5 * k[1] + t2 * (7 * k[2] + t2 * 9 * k[3])));
            const double step = f / df;
            th -= step;
            if (std::fabs(step) < 1e-12) {
                ++it;
                break;
            }
        }
        if (iterations) {
            *iterations = it;
        }
        return th;
    }

    bool worldToImage(const Camera& c, double X, double Y, double Z, double& u, double& v) {
        const double x = c.R[0] * X + c.R[1] * Y + c.R[2] * Z + c.t[0];
        const double y = c.R[3] * X + c.R[4] * Y + c.R[5] * Z + c.t[1];
        const double z = c.R[6] * X + c.R[7] * Y + c.R[8] * Z + c.t[2];
        const double r = std::hypot(x, y);
        const double theta = std::atan2(r, z); // fisheye: angle from the optical axis, not r/z
        if (theta > kMaxTheta) {
            return false;
        }
        const double d = distort(c.k, theta);
        const double s = r > 1e-12 ? d / r : 1.0 / z; // limit of d/r as r -> 0
        u = c.fx * x * s + c.cx;
        v = c.fy * y * s + c.cy;
        return true;
    }

    bool imageToGround(const Camera& c, double u, double v, double& X, double& Y) {
        const double xn = (u - c.cx) / c.fx, yn = (v - c.cy) / c.fy;
        const double thetaD = std::hypot(xn, yn);
        double dx = 0, dy = 0, dz = 1;
        if (thetaD > 1e-12) {
            const double th = invertTheta(c.k, thetaD);
            const double sn = std::sin(th) / thetaD;
            dx = sn * xn;
            dy = sn * yn;
            dz = std::cos(th);
        }
        // ray direction in the world: R^T * d
        const double wx = c.R[0] * dx + c.R[3] * dy + c.R[6] * dz;
        const double wy = c.R[1] * dx + c.R[4] * dy + c.R[7] * dz;
        const double wz = c.R[2] * dx + c.R[5] * dy + c.R[8] * dz;
        if (wz >= -1e-9) { // at or above the horizon
            return false;
        }
        const double s = -c.C[2] / wz;
        if (s <= 0) {
            return false;
        }
        X = c.C[0] + s * wx;
        Y = c.C[1] + s * wy;
        return true;
    }
} // namespace hw3
