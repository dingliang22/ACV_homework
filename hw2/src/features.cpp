#include "hw2/processing.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hw2 {
    Features extract(const Image& image, bool withStructure) {
        if (image.empty() || image.channels != 3) {
            throw std::invalid_argument("RGB input required");
        }
        Features f{image.width, image.height, Plane(image.size()), Plane(image.size()), Plane(image.size())};
        for (std::size_t i = 0; i < image.size(); ++i) {
            const double r = image.pixels[3 * i], g = image.pixels[3 * i + 1], b = image.pixels[3 * i + 2];
            const double hi = std::max({r, g, b}), lo = std::min({r, g, b});
            f.brightness[i] = (299 * r + 587 * g + 114 * b) / 255000.0;
            f.saturation[i] = hi > 0 ? (hi - lo) / hi : 0;
        }
        if (!withStructure) {
            return f;
        }
        const Plane gray = smooth(f.brightness, f.width, f.height);
        constexpr double pi = 3.14159265358979323846;
        for (int radius : {3, 5, 8, 12}) {
            for (int degrees = 0; degrees < 180; degrees += 15) {
                const double a = degrees * pi / 180, ux = std::cos(a), uy = std::sin(a);
                std::vector<Offset> center, left, right;
                for (int k = -2; k <= 2; ++k) {
                    const double x = k * radius * ux, y = k * radius * uy;
                    center.push_back({static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y))});
                    left.push_back({static_cast<int>(std::lround(x - radius * uy)),
                                    static_cast<int>(std::lround(y + radius * ux))});
                    right.push_back({static_cast<int>(std::lround(x + radius * uy)),
                                     static_cast<int>(std::lround(y - radius * ux))});
                }
                const Plane c = averageOffsets(gray, f.width, f.height, center);
                const Plane l = averageOffsets(gray, f.width, f.height, left);
                const Plane r = averageOffsets(gray, f.width, f.height, right);
                for (std::size_t i = 0; i < image.size(); ++i) {
                    const double center = std::min(c[i], gray[i]);
                    const double response = std::min(center - l[i], center - r[i]);
                    // Quantize below pixel precision to align scalar and OpenCV floating-point paths.
                    f.ridge[i] = std::max(f.ridge[i], std::round(response * 1e6) / 1e6);
                }
            }
        }
        return f;
    }

    Image closeMask(const Image& binary, int radius) {
        requireMask(binary);
        return radius > 0 ? morph(morph(binary, true, radius), false, radius) : binary;
    }

    void retainRegions(Image& mask, Labels& labels, std::size_t minimumArea, const Image& seeds) {
        std::vector<bool> seeded(labels.count + 1);
        for (std::size_t i = 0; i < mask.size(); ++i) {
            if (seeds.pixels[i]) {
                seeded[labels.ids[i]] = true;
            }
        }
        std::vector<std::size_t> areas(labels.count + 1);
        for (int id : labels.ids) {
            ++areas[id];
        }
        std::vector<int> mapping(labels.count + 1);
        int count = 0;
        for (int i = 1; i <= labels.count; ++i) {
            if (areas[i] >= minimumArea && seeded[i]) {
                mapping[i] = ++count;
            }
        }
        for (std::size_t i = 0; i < mask.size(); ++i) {
            labels.ids[i] = mapping[labels.ids[i]];
            mask.pixels[i] = labels.ids[i] ? 255 : 0;
        }
        labels.count = count;
    }

    Image featureImage(const Plane& values, int width, int height, double scale) {
        Image out(width, height);
        for (std::size_t i = 0; i < out.size(); ++i) {
            out.pixels[i] = static_cast<std::uint8_t>(std::clamp(std::lround(values[i] * 255 * scale), 0L, 255L));
        }
        return out;
    }
} // namespace hw2
