#include "hw2/processing.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#ifdef HW2_OPENCV
#include <opencv2/imgproc.hpp>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry.hpp>
#endif
#endif

namespace hw2 {
    std::vector<Region> measure(const Labels& labels) {
        std::vector<Region> regions(labels.count);
        std::vector<std::array<double, 5>> sums(labels.count);
        for (int j = 0; j < labels.count; ++j) {
            regions[j] = {j + 1, 0, labels.width, labels.height, 0, 0};
        }
        for (int y = 0; y < labels.height; ++y) {
            for (int x = 0; x < labels.width; ++x) {
                const int id = labels.ids[y * labels.width + x];
                if (!id) {
                    continue;
                }
                auto& r = regions[id - 1];
                ++r.area;
                r.x0 = std::min(r.x0, x);
                r.y0 = std::min(r.y0, y);
                r.x1 = std::max(r.x1, x);
                r.y1 = std::max(r.y1, y);
#ifndef HW2_OPENCV
                auto& s = sums[id - 1];
                s[0] += x;
                s[1] += y;
                s[2] += double(x) * x;
                s[3] += double(y) * y;
                s[4] += double(x) * y;
#endif
            }
        }
#ifdef HW2_OPENCV
        cv::Mat ids(labels.height, labels.width, CV_32S, const_cast<int*>(labels.ids.data()));
        for (auto& r : regions) {
            const auto moments =
                cv::moments(ids(cv::Rect(r.x0, r.y0, r.x1 - r.x0 + 1, r.y1 - r.y0 + 1)) == r.label, true);
            auto& s = sums[r.label - 1];
            const double n = moments.m00;
            s = {moments.m10 + r.x0 * n, moments.m01 + r.y0 * n,
                 moments.m20 + 2 * r.x0 * moments.m10 + r.x0 * double(r.x0) * n,
                 moments.m02 + 2 * r.y0 * moments.m01 + r.y0 * double(r.y0) * n,
                 moments.m11 + r.x0 * moments.m01 + r.y0 * moments.m10 + r.x0 * double(r.y0) * n};
        }
#endif
        constexpr double pi = 3.14159265358979323846;
        for (auto& r : regions) {
            const auto& s = sums[r.label - 1];
            const double n = static_cast<double>(r.area);
            r.cx = s[0] / n;
            r.cy = s[1] / n;
            const double xx = s[2] / n - r.cx * r.cx, yy = s[3] / n - r.cy * r.cy;
            const double xy = -(s[4] / n - r.cx * r.cy); // Image Y points down; report CCW in Cartesian coordinates.
            double angle = .5 * std::atan2(2 * xy, xx - yy);
            if (angle < 0) {
                angle += pi;
            }
            r.orientation = angle * 180 / pi;
        }
        std::vector<double> lo(labels.count, std::numeric_limits<double>::infinity()),
            hi(labels.count, -std::numeric_limits<double>::infinity());
        std::vector<double> ux(labels.count), uy(labels.count);
        for (auto& r : regions) {
            ux[r.label - 1] = std::cos(r.orientation * pi / 180);
            uy[r.label - 1] = std::sin(r.orientation * pi / 180);
        }
        for (int y = 0; y < labels.height; ++y) {
            for (int x = 0; x < labels.width; ++x) {
                const int id = labels.ids[y * labels.width + x] - 1;
                if (id < 0) {
                    continue;
                }
                const double p = x * ux[id] - y * uy[id];
                lo[id] = std::min(lo[id], p);
                hi[id] = std::max(hi[id], p);
            }
        }
        for (auto& r : regions) {
            r.axisLength = hi[r.label - 1] - lo[r.label - 1] + 1;
        }
        return regions;
    }

    namespace {
        using Color = std::array<std::uint8_t, 3>;

        void line(Image& rgb, int x, int y, int ex, int ey, Color c) {
#ifdef HW2_OPENCV
            cv::Mat mat(rgb.height, rgb.width, CV_8UC3, rgb.pixels.data());
            cv::line(mat, {x, y}, {ex, ey}, cv::Scalar(c[0], c[1], c[2]), 1, cv::LINE_8);
#else
            const int dx = std::abs(ex - x), dy = -std::abs(ey - y), sx = x < ex ? 1 : -1, sy = y < ey ? 1 : -1;
            int error = dx + dy;
            for (;;) {
                if (x >= 0 && x < rgb.width && y >= 0 && y < rgb.height) {
                    for (int k = 0; k < 3; ++k) {
                        rgb.pixels[(y * rgb.width + x) * 3 + k] = c[k];
                    }
                }
                if (x == ex && y == ey) {
                    break;
                }
                int e2 = 2 * error;
                if (e2 >= dy) {
                    error += dy;
                    x += sx;
                }
                if (e2 <= dx) {
                    error += dx;
                    y += sy;
                }
            }
#endif
        }

        void compatible(const Image& a, const Image& b) {
            requireMask(a);
            requireMask(b);
            if (a.width != b.width || a.height != b.height) {
                throw std::invalid_argument("Mask dimensions differ");
            }
        }
    } // namespace

    Image drawRegions(const Image& image, const std::vector<Region>& regions, std::size_t minimumArea) {
        Image out = toRgb(image);
        for (const auto& r : regions) {
            if (r.area < minimumArea) {
                continue;
            }
            line(out, r.x0, r.y0, r.x1, r.y0, {255, 0, 0});
            line(out, r.x0, r.y1, r.x1, r.y1, {255, 0, 0});
            line(out, r.x0, r.y0, r.x0, r.y1, {255, 0, 0});
            line(out, r.x1, r.y0, r.x1, r.y1, {255, 0, 0});
            const int cx = static_cast<int>(std::lround(r.cx)), cy = static_cast<int>(std::lround(r.cy));
            line(out, cx - 4, cy, cx + 4, cy, {0, 255, 0});
            line(out, cx, cy - 4, cx, cy + 4, {0, 255, 0});
        }
        return out;
    }

    Metrics evaluate(const Image& prediction, const Image& truth) {
        compatible(prediction, truth);
        Metrics m;
        for (std::size_t i = 0; i < prediction.size(); ++i) {
            const bool p = prediction.pixels[i] != 0, t = truth.pixels[i] != 0;
            if (p && t) {
                ++m.tp;
            } else if (p) {
                ++m.fp;
            } else if (t) {
                ++m.fn;
            } else {
                ++m.tn;
            }
        }
        m.precision = m.tp + m.fp ? double(m.tp) / (m.tp + m.fp) : 0;
        m.recall = m.tp + m.fn ? double(m.tp) / (m.tp + m.fn) : 1;
        m.iou = m.tp + m.fp + m.fn ? double(m.tp) / (m.tp + m.fp + m.fn) : 1;
        m.dice = 2 * m.tp + m.fp + m.fn ? 2. * m.tp / (2 * m.tp + m.fp + m.fn) : 1;
        m.sad = 255ULL * (m.fp + m.fn);
        return m;
    }

    Image errorMap(const Image& prediction, const Image& truth) {
        compatible(prediction, truth);
        Image out(prediction.width, prediction.height, 3);
        for (std::size_t i = 0; i < prediction.size(); ++i) {
            const bool p = prediction.pixels[i] != 0, t = truth.pixels[i] != 0;
            out.pixels[3 * i] = p ? 255 : 0;
            out.pixels[3 * i + 1] = p && t ? 255 : 0;
            out.pixels[3 * i + 2] = t ? 255 : 0;
        }
        return out;
    }

    Image overlay(const Image& rgb, const Image& mask, bool skeleton) {
        Image out = toRgb(rgb);
        if (out.width != mask.width || out.height != mask.height) {
            throw std::invalid_argument("Overlay dimensions differ");
        }
        for (std::size_t i = 0; i < mask.size(); ++i) {
            if (mask.pixels[i]) {
                out.pixels[3 * i] /= 2;
                out.pixels[3 * i + 1] = skeleton ? 255 : static_cast<std::uint8_t>(out.pixels[3 * i + 1] / 2 + 127);
                out.pixels[3 * i + 2] /= 2;
            }
        }
        return out;
    }
} // namespace hw2
