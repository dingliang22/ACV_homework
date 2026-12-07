#include "hw3/topview.hpp"

#include <algorithm>
#include <stdexcept>

#include "hw3/fisheye.hpp"

namespace hw3 {
    std::vector<Image> loadCams(const Paths& p) {
        std::vector<Image> v;
        for (int i = 0; i < 4; ++i) {
            v.push_back(loadImage((p.data / p.set / ("Camera" + std::to_string(i) + ".jpg")).string()));
        }
        return v;
    }

    // Inverse map for one camera: top-view pixel (x',y') -> world (X,Y,0) -> fisheye pixel (u,v).
    Map buildMap(const Camera& cam, const TopView& tv, int imgW, int imgH) {
        Map m(tv.w, tv.h);
        for (int y = 0; y < tv.h; ++y) {
            for (int x = 0; x < tv.w; ++x) {
                const double X = worldX(tv, x), Y = worldY(tv, y);
                double u, v;
                if (inCar(tv, X, Y) || !worldToImage(cam, X, Y, 0.0, u, v)) {
                    continue;
                }
                if (u < 0 || v < 0 || u > imgW - 1 || v > imgH - 1) {
                    continue;
                }
                const std::size_t i = static_cast<std::size_t>(y) * tv.w + x;
                m.x[i] = static_cast<float>(u);
                m.y[i] = static_cast<float>(v);
            }
        }
        return m;
    }

    Warps buildWarps(const Paths& p) {
        Warps w;
        w.cams = loadCameras((p.data / "stitch.json").string());
        w.tv = loadTopView((p.data / "param.yaml").string());
        w.src = loadCams(p);
        for (int i = 0; i < 4; ++i) {
            w.maps.push_back(buildMap(w.cams[i], w.tv, w.src[i].w, w.src[i].h));
            w.warp.push_back(remap(w.src[i], w.maps[i]));
        }
        return w;
    }

    // Each ground point: one side camera (left if X<0, else right) + one of front/back (front if Y>0, else back).
    // dx = |X|-1.13, dy = |Y|-2.586, w_side = clamp(0.5 + (dx-dy)/band, 0, 1), w_fb = 1 - w_side.
    Image stitch(const Warps& w, double band) {
        const TopView& tv = w.tv;
        Image out(tv.w, tv.h, 3);
        for (int y = 0; y < tv.h; ++y) {
            for (int x = 0; x < tv.w; ++x) {
                const double X = worldX(tv, x), Y = worldY(tv, y);
                if (inCar(tv, X, Y)) {
                    continue;
                }
                const int side = X < 0 ? 0 : 2, fb = Y > 0 ? 1 : 3;
                const double d = (std::fabs(X) - tv.carHalfW) - (std::fabs(Y) - tv.carHalfL);
                const double ws0 = band > 0 ? std::clamp(0.5 + d / band, 0.0, 1.0) : (d >= 0 ? 1.0 : 0.0);
                const bool vs = w.maps[side].valid(x, y), vf = w.maps[fb].valid(x, y);
                double ws = vs ? ws0 : 0.0, wf = vf ? 1.0 - ws0 : 0.0;
                if (ws + wf < 1e-9) { // the preferred camera does not see this point: use the other one
                    ws = vs ? 1.0 : 0.0;
                    wf = vf ? 1.0 : 0.0;
                }
                const double sum = ws + wf;
                if (sum < 1e-9) {
                    continue;
                }
                const std::uint8_t *a = w.warp[side].px(x, y), *b = w.warp[fb].px(x, y);
                std::uint8_t* o = out.px(x, y);
                for (int k = 0; k < 3; ++k) {
                    o[k] = static_cast<std::uint8_t>((ws * a[k] + wf * b[k]) / sum + 0.5);
                }
            }
        }
        return out;
    }
} // namespace hw3
