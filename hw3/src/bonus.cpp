// Bonus: top view from Camera0 / Camera2 with a projective transform (Heckbert), no extrinsics used.
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

#include "hw3/fisheye.hpp"
#include "hw3/image.hpp"
#include "hw3/pipeline.hpp"
#include "hw3/timing.hpp"
#include "hw3/topview.hpp"

namespace hw3 {
    namespace {
        struct Pt {
            double x, y;
        };

        // Solve the 3x3 projective matrix H (h33 = 1) with (u,v,q)^T = H (x,y,1)^T and (u,v)/q: top view (x,y) -> undistorted image.
        void solveHomography(const Pt dst[4], const Pt src[4], double H[9]) {
            double A[8][9] = {};
            for (int i = 0; i < 4; ++i) {
                const double x = dst[i].x, y = dst[i].y, u = src[i].x, v = src[i].y;
                const double r1[9] = {x, y, 1, 0, 0, 0, -u * x, -u * y, u};
                const double r2[9] = {0, 0, 0, x, y, 1, -v * x, -v * y, v};
                std::copy(r1, r1 + 9, A[2 * i]);
                std::copy(r2, r2 + 9, A[2 * i + 1]);
            }
            for (int c = 0; c < 8; ++c) { // Gauss-Jordan with partial pivoting
                int piv = c;
                for (int r = c + 1; r < 8; ++r) {
                    if (std::fabs(A[r][c]) > std::fabs(A[piv][c])) {
                        piv = r;
                    }
                }
                if (std::fabs(A[piv][c]) < 1e-12) {
                    throw std::runtime_error("Singular homography system");
                }
                std::swap_ranges(A[c], A[c] + 9, A[piv]);
                for (int r = 0; r < 8; ++r) {
                    if (r != c) {
                        const double f = A[r][c] / A[c][c];
                        for (int k = c; k < 9; ++k) {
                            A[r][k] -= f * A[c][k];
                        }
                    }
                }
            }
            for (int i = 0; i < 8; ++i) {
                H[i] = A[i][8] / A[i][i];
            }
            H[8] = 1.0;
        }

        // pinhole image (f = 230, centre (640,480), 1280x960) <- fisheye image with oriIntrinsics + Distortion only
        Map undistortMap(const Camera& cam, int w, int h) {
            constexpr double f = 230.0, cx = 640.0, cy = 480.0;
            Map m(1280, 960);
            for (int y = 0; y < 960; ++y) {
                for (int x = 0; x < 1280; ++x) {
                    const double xn = (x - cx) / f, yn = (y - cy) / f, r = std::hypot(xn, yn);
                    const double th = std::atan(r); // pinhole ray -> angle from the axis
                    const double t2 = th * th;
                    const double d = th * (1 + t2 * (cam.k[0] + t2 * (cam.k[1] + t2 * (cam.k[2] + t2 * cam.k[3]))));
                    const double s = r > 1e-12 ? d / r : 1.0;
                    const double u = cam.fx * xn * s + cam.cx, v = cam.fy * yn * s + cam.cy;
                    if (u >= 0 && v >= 0 && u <= w - 1 && v <= h - 1) {
                        const std::size_t i = static_cast<std::size_t>(y) * 1280 + x;
                        m.x[i] = static_cast<float>(u);
                        m.y[i] = static_cast<float>(v);
                    }
                }
            }
            return m;
        }

        // inverse warping Ps = Pd M: for every top-view pixel of columns [x0,x1) find (u,v) in the undistorted image
        Map homographyMap(const double H[9], int tw, int th, int x0, int x1, double qSign) {
            Map m(tw, th);
            for (int y = 0; y < th; ++y) {
                for (int x = x0; x < x1; ++x) {
                    const double q = H[6] * x + H[7] * y + H[8];
                    if (q * qSign <= 1e-9) { // behind the camera / above the horizon: the sign of q differs from the ground corners
                        continue;
                    }
                    const double u = (H[0] * x + H[1] * y + H[2]) / q, v = (H[3] * x + H[4] * y + H[5]) / q;
                    if (u >= 0 && v >= 0 && u <= 1279 && v <= 959) {
                        const std::size_t i = static_cast<std::size_t>(y) * tw + x;
                        m.x[i] = static_cast<float>(u);
                        m.y[i] = static_cast<float>(v);
                    }
                }
            }
            return m;
        }
    } // namespace

    void runBonus(const Paths& p) {
        std::cout << "Bonus projective-transform top view (Camera0 and Camera2)\n";
        const auto cams = loadCameras((p.data / "stitch.json").string());
        const TopView tv = loadTopView((p.data / "param.yaml").string());
        const int ids[2] = {0, 2};
        // painted slot corners: undistorted (u,v) and top-view (x,y)
        const Pt uv[2][4] = {{{517, 460}, {1070, 458}, {782, 342}, {594, 342}}, {{502, 421}, {892, 405}, {740, 340}, {572, 348}}};
        const Pt xy[2][4] = {{{425, 856}, {418, 416}, {-65, 423}, {-59, 863}}, {{1040, 599}, {1040, 1061}, {1524, 1071}, {1524, 589}}};
        const int range[2][2] = {{0, 569}, {785, tv.w}}; // left: x < 569, right: x > 784

        Image result(tv.w, tv.h, 3);
        double H[2][9];
        Image undist[2], paste[2];
        Map um[2] = {Map(0, 0), Map(0, 0)}, hm[2] = {Map(0, 0), Map(0, 0)};
        Image fish[2] = {loadImage((p.data / p.set / "Camera0.jpg").string()), loadImage((p.data / p.set / "Camera2.jpg").string())};
        for (int k = 0; k < 2; ++k) {
            solveHomography(xy[k], uv[k], H[k]);
            std::cout << "  Camera" << ids[k] << " H (top view -> undistorted):\n";
            for (int r = 0; r < 3; ++r) {
                std::cout << "    " << std::fixed << std::setprecision(5) << H[k][3 * r] << " " << H[k][3 * r + 1] << " " << H[k][3 * r + 2] << "\n";
            }
            double qs = 0; // sign of q at the four ground corners (they share it)
            for (int i = 0; i < 4; ++i) {
                qs += (H[k][6] * xy[k][i].x + H[k][7] * xy[k][i].y + H[k][8]) > 0 ? 1 : -1;
            }
            const double sign = qs > 0 ? 1.0 : -1.0;
            timeMs("Bonus undistort map (Cam" + std::to_string(ids[k]) + ")", p.repeats, [&] { um[k] = undistortMap(cams[ids[k]], fish[k].w, fish[k].h); });
            timeMs("Bonus undistort remap (Cam" + std::to_string(ids[k]) + ")", p.repeats, [&] { undist[k] = remap(fish[k], um[k]); });
            timeMs("Bonus projective map+remap (Cam" + std::to_string(ids[k]) + ")", p.repeats, [&] {
                hm[k] = homographyMap(H[k], tv.w, tv.h, range[k][0], range[k][1], sign);
                paste[k] = remap(undist[k], hm[k]);
            });
            saveImage((p.result / ("bonus_undistorted_cam" + std::to_string(ids[k]) + ".bmp")).string(), undist[k]);
            for (int y = 0; y < tv.h; ++y) {
                for (int x = range[k][0]; x < range[k][1]; ++x) {
                    std::copy(paste[k].px(x, y), paste[k].px(x, y) + 3, result.px(x, y));
                }
            }
        }
        saveImage((p.result / "bonus_topview.bmp").string(), result);
    }
} // namespace hw3
