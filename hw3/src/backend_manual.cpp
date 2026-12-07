// Backend without any third-party library.
#include "hw3/codec.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hw3 {
    const char* backendName() { return "manual"; }

    Image loadImage(const std::string& path) {
        std::string ext = path.substr(path.find_last_of('.') + 1);
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
        if (ext == "bmp") {
            return readBmp(path);
        }
        if (ext == "jpg" || ext == "jpeg") {
            return decodeJpeg(readFile(path));
        }
        throw std::runtime_error("Unsupported image type: " + path);
    }

    void saveImage(const std::string& path, const Image& img) { writeBmp(path, img); }

    Image remap(const Image& src, const Map& map) {
        Image out(map.w, map.h, src.c);
        for (int y = 0; y < map.h; ++y) {
            for (int x = 0; x < map.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * map.w + x;
                const float sx = map.x[i], sy = map.y[i];
                if (sx < 0.f || sy < 0.f || sx > src.w - 1 || sy > src.h - 1) {
                    continue;
                }
                const int x0 = std::min(static_cast<int>(sx), src.w - 2), y0 = std::min(static_cast<int>(sy), src.h - 2);
                const float fx = sx - x0, fy = sy - y0;
                const std::uint8_t *p00 = src.px(x0, y0), *p10 = src.px(x0 + 1, y0), *p01 = src.px(x0, y0 + 1), *p11 = src.px(x0 + 1, y0 + 1);
                std::uint8_t* o = out.px(x, y);
                for (int k = 0; k < src.c; ++k) {
                    const float v = (1 - fy) * ((1 - fx) * p00[k] + fx * p10[k]) + fy * ((1 - fx) * p01[k] + fx * p11[k]);
                    o[k] = static_cast<std::uint8_t>(v + 0.5f);
                }
            }
        }
        return out;
    }

    Gradient sobelGradient(const Image& bgr) {
        const int w = bgr.w, h = bgr.h;
        std::vector<float> gray(static_cast<std::size_t>(w) * h), tmp(gray.size()), blur(gray.size());
        for (std::size_t i = 0; i < gray.size(); ++i) {
            const std::uint8_t* p = &bgr.d[i * bgr.c];
            gray[i] = bgr.c == 1 ? p[0] : 0.114f * p[0] + 0.587f * p[1] + 0.299f * p[2];
        }
        auto at = [&](const std::vector<float>& a, int x, int y) { return a[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)]; };
        const float k[5] = {1 / 16.f, 4 / 16.f, 6 / 16.f, 4 / 16.f, 1 / 16.f}; // Gaussian 5x5, separable
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float s = 0;
                for (int i = -2; i <= 2; ++i) {
                    s += k[i + 2] * at(gray, x + i, y);
                }
                tmp[static_cast<std::size_t>(y) * w + x] = s;
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float s = 0;
                for (int i = -2; i <= 2; ++i) {
                    s += k[i + 2] * at(tmp, x, y + i);
                }
                blur[static_cast<std::size_t>(y) * w + x] = s;
            }
        }
        Gradient g;
        g.w = w;
        g.h = h;
        g.gx.assign(gray.size(), 0.f);
        g.gy.assign(gray.size(), 0.f);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                g.gx[i] = (at(blur, x + 1, y - 1) + 2 * at(blur, x + 1, y) + at(blur, x + 1, y + 1)) - (at(blur, x - 1, y - 1) + 2 * at(blur, x - 1, y) + at(blur, x - 1, y + 1));
                g.gy[i] = (at(blur, x - 1, y + 1) + 2 * at(blur, x, y + 1) + at(blur, x + 1, y + 1)) - (at(blur, x - 1, y - 1) + 2 * at(blur, x, y - 1) + at(blur, x + 1, y - 1));
            }
        }
        return g;
    }
} // namespace hw3
