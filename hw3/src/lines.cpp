// Q4: edge detection on the top view, labelling of the parking lines, transfer to the fisheye images.
#include <algorithm>
#include <cmath>
#include <iostream>
#include <queue>

#include "hw3/fisheye.hpp"
#include "hw3/image.hpp"
#include "hw3/pipeline.hpp"
#include "hw3/timing.hpp"
#include "hw3/topview.hpp"

namespace hw3 {
    namespace {
        constexpr float kHigh = 35.f, kLow = 14.f; // hysteresis thresholds on the Sobel magnitude
        constexpr int kMargin = 6;
        constexpr int kStripeMin = 3, kStripeMax = 20; // a painted line is a bright stripe of this width (px)
        constexpr double kMaxRms = 3.0;                // max RMS deviation (px) from a straight line
        constexpr int kGap = 3;                     // line pixels closer than this are one segment                  // pixels around the car mask / black area that are ignored
        enum Label : std::uint8_t { kNone = 0, kBlue = 1, kRed = 2, kGreen = 3 };

        struct Edges {
            std::vector<std::uint8_t> edge;  // 1 = edge point after NMS + hysteresis
            std::vector<std::uint8_t> label; // Label per pixel
        };

        // non-maximum suppression along the gradient direction + hysteresis, then the labelling
        Edges detect(const Image& top, const Gradient& g, const TopView& tv) {
            const int w = g.w, h = g.h;
            const std::size_t n = static_cast<std::size_t>(w) * h;
            std::vector<float> mag(n);
            for (std::size_t i = 0; i < n; ++i) {
                mag[i] = std::hypot(g.gx[i], g.gy[i]);
            }
            // pixels near black areas (car body, outside the lens) are not reliable
            std::vector<std::uint8_t> black(n), bad(n, 0), tmp(n, 0);
            for (std::size_t i = 0; i < n; ++i) {
                black[i] = top.d[i * 3] + top.d[i * 3 + 1] + top.d[i * 3 + 2] == 0;
            }
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    for (int d = -kMargin; d <= kMargin && !tmp[static_cast<std::size_t>(y) * w + x]; ++d) {
                        const int xx = x + d;
                        if (xx < 0 || xx >= w || black[static_cast<std::size_t>(y) * w + xx]) {
                            tmp[static_cast<std::size_t>(y) * w + x] = 1;
                        }
                    }
                }
            }
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    for (int d = -kMargin; d <= kMargin && !bad[static_cast<std::size_t>(y) * w + x]; ++d) {
                        const int yy = y + d;
                        if (yy < 0 || yy >= h || tmp[static_cast<std::size_t>(yy) * w + x]) {
                            bad[static_cast<std::size_t>(y) * w + x] = 1;
                        }
                    }
                }
            }
            auto M = [&](int x, int y) { return mag[static_cast<std::size_t>(y) * w + x]; };
            std::vector<std::uint8_t> nms(n, 0);
            for (int y = 1; y < h - 1; ++y) {
                for (int x = 1; x < w - 1; ++x) {
                    const std::size_t i = static_cast<std::size_t>(y) * w + x;
                    if (bad[i] || mag[i] < kLow) {
                        continue;
                    }
                    const float ax = std::fabs(g.gx[i]), ay = std::fabs(g.gy[i]);
                    float a, b;
                    if (ay < 0.414f * ax) {
                        a = M(x - 1, y);
                        b = M(x + 1, y);
                    } else if (ax < 0.414f * ay) {
                        a = M(x, y - 1);
                        b = M(x, y + 1);
                    } else if (g.gx[i] * g.gy[i] > 0) {
                        a = M(x - 1, y - 1);
                        b = M(x + 1, y + 1);
                    } else {
                        a = M(x - 1, y + 1);
                        b = M(x + 1, y - 1);
                    }
                    nms[i] = mag[i] >= a && mag[i] > b;
                }
            }
            Edges r;
            r.edge.assign(n, 0);
            r.label.assign(n, kNone);
            std::queue<std::size_t> q;
            for (std::size_t i = 0; i < n; ++i) {
                if (nms[i] && mag[i] >= kHigh) {
                    r.edge[i] = 1;
                    q.push(i);
                }
            }
            while (!q.empty()) {
                const std::size_t i = q.front();
                q.pop();
                const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h) {
                            continue;
                        }
                        const std::size_t j = static_cast<std::size_t>(yy) * w + xx;
                        if (nms[j] && !r.edge[j]) {
                            r.edge[j] = 1;
                            q.push(j);
                        }
                    }
                }
            }
            // gradient mostly along x -> the line runs vertically (aisle line); gradient mostly along y -> horizontal line (slot divider)
            // A painted line is a bright stripe: walking from an edge pixel towards the brighter side (the gradient direction) we must
            // meet a second edge of opposite gradient within the stripe width. Walls, shadows and stretched streaks are single steps.
            auto hasPartner = [&](std::size_t i) {
                const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
                const float len = std::hypot(g.gx[i], g.gy[i]);
                const float nx = g.gx[i] / len, ny = g.gy[i] / len;
                for (int d = kStripeMin; d <= kStripeMax; ++d) {
                    const int cx = static_cast<int>(std::lround(x + nx * d)), cy = static_cast<int>(std::lround(y + ny * d));
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int xx = cx + dx, yy = cy + dy;
                            if (xx < 0 || yy < 0 || xx >= w || yy >= h) {
                                continue;
                            }
                            const std::size_t j = static_cast<std::size_t>(yy) * w + xx;
                            if (r.edge[j] && g.gx[j] * nx + g.gy[j] * ny < -0.5f * len) {
                                return true;
                            }
                        }
                    }
                }
                return false;
            };
            std::vector<std::uint8_t> cls(n, 0); // 1 = vertical line pixel, 2 = horizontal line pixel
            for (std::size_t i = 0; i < n; ++i) {
                if (r.edge[i] && hasPartner(i)) {
                    const float ax = std::fabs(g.gx[i]), ay = std::fabs(g.gy[i]);
                    cls[i] = ax >= 1.5f * ay ? 1 : (ay >= 1.5f * ax ? 2 : 0);
                }
            }
            std::vector<std::uint8_t> seen(n, 0);
            std::vector<std::size_t> comp;
            for (std::size_t s = 0; s < n; ++s) {
                if (!cls[s] || seen[s]) {
                    continue;
                }
                comp.clear();
                seen[s] = 1;
                comp.push_back(s);
                int x0 = w, x1 = 0, y0 = h, y1 = 0;
                double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
                for (std::size_t k = 0; k < comp.size(); ++k) {
                    const std::size_t i = comp[k];
                    const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
                    x0 = std::min(x0, x);
                    x1 = std::max(x1, x);
                    y0 = std::min(y0, y);
                    y1 = std::max(y1, y);
                    sx += x;
                    sy += y;
                    sxx += static_cast<double>(x) * x;
                    syy += static_cast<double>(y) * y;
                    sxy += static_cast<double>(x) * y;
                    for (int dy = -kGap; dy <= kGap; ++dy) {
                        for (int dx = -kGap; dx <= kGap; ++dx) {
                            const int xx = x + dx, yy = y + dy;
                            if (xx < 0 || yy < 0 || xx >= w || yy >= h) {
                                continue;
                            }
                            const std::size_t j = static_cast<std::size_t>(yy) * w + xx;
                            if (cls[j] == cls[s] && !seen[j]) {
                                seen[j] = 1;
                                comp.push_back(j);
                            }
                        }
                    }
                }
                const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
                // straightness: RMS distance of the points to their least-squares line (a painted line is straight, a streak wiggles)
                const double cnt = static_cast<double>(comp.size());
                const double vx = sxx / cnt - (sx / cnt) * (sx / cnt), vy = syy / cnt - (sy / cnt) * (sy / cnt), cxy = sxy / cnt - (sx / cnt) * (sy / cnt);
                const double lam = 0.5 * (vx + vy) - std::sqrt(0.25 * (vx - vy) * (vx - vy) + cxy * cxy); // smaller eigenvalue = variance across the line
                const bool straight = std::sqrt(std::max(0.0, lam)) <= kMaxRms;
                Label l = kNone;
                if (cls[s] == 1 && straight && bh >= 200 && bw * 15 <= bh) {
                    l = kBlue;
                } else if (cls[s] == 2 && straight && bw >= 60 && bh * 6 <= bw) {
                    l = (sx / comp.size()) < tv.cx ? kRed : kGreen;
                }
                if (l != kNone) {
                    for (std::size_t i : comp) {
                        r.label[i] = l;
                    }
                }
            }
            return r;
        }

        void paint(Image& img, int x, int y, Label l, int radius) {
            static const std::uint8_t color[4][3] = {{0, 0, 0}, {255, 64, 64}, {0, 0, 255}, {0, 200, 0}}; // B,G,R : blue, red, green
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    const int xx = x + dx, yy = y + dy;
                    if (xx >= 0 && yy >= 0 && xx < img.w && yy < img.h) {
                        std::copy(color[l], color[l] + 3, img.px(xx, yy));
                    }
                }
            }
        }
    } // namespace

    void runLines(const Paths& p) {
        std::cout << "Q4 edge detection and parking-line labels\n";
        const Warps w = buildWarps(p);
        const Image top = stitch(w, 0.6);
        Gradient g;
        timeMs("Q4 Sobel gradient", p.repeats, [&] { g = sobelGradient(top); });
        Edges e;
        timeMs("Q4 NMS + hysteresis + labels", p.repeats, [&] { e = detect(top, g, w.tv); });

        Image edges(top.w, top.h, 3), labeled = top;
        long count[4] = {};
        for (int y = 0; y < top.h; ++y) {
            for (int x = 0; x < top.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * top.w + x;
                if (e.edge[i]) {
                    std::fill(edges.px(x, y), edges.px(x, y) + 3, 255);
                }
                if (e.label[i]) {
                    paint(labeled, x, y, static_cast<Label>(e.label[i]), 1);
                    ++count[e.label[i]];
                }
            }
        }
        std::cout << "  labelled points: blue (aisle line) " << count[kBlue] << ", red (left slot dividers) " << count[kRed] << ", green (right slot dividers) "
                  << count[kGreen] << "\n";
        saveImage((p.result / "q4_edges.bmp").string(), edges);
        saveImage((p.result / "q4_labeled_topview.bmp").string(), labeled);

        // transfer: top view (x',y') -> world (X,Y,0) -> fisheye (u,v), drawn on the camera that owns this ground area
        std::vector<Image> fish = w.src;
        for (int y = 0; y < top.h; ++y) {
            for (int x = 0; x < top.w; ++x) {
                const Label l = static_cast<Label>(e.label[static_cast<std::size_t>(y) * top.w + x]);
                if (!l) {
                    continue;
                }
                const double X = worldX(w.tv, x), Y = worldY(w.tv, y);
                for (int c = 0; c < 4; ++c) {
                    const Camera& cam = w.cams[c];
                    const double along = c == 0 ? -X : (c == 2 ? X : (c == 1 ? Y : -Y)); // distance beyond the car on this camera's side
                    if (along < cam.visStart || along > cam.visEnd) {
                        continue;
                    }
                    double u, v;
                    if (worldToImage(cam, X, Y, 0.0, u, v)) {
                        paint(fish[c], static_cast<int>(std::lround(u)), static_cast<int>(std::lround(v)), l, 1);
                    }
                }
            }
        }
        for (int c = 0; c < 4; ++c) {
            saveImage((p.result / ("q4_labeled_cam" + std::to_string(c) + ".bmp")).string(), fish[c]);
        }
    }
} // namespace hw3
