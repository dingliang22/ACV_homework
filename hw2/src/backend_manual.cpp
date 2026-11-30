#include "hw2/processing.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hw2 {
    const char* backendName() {
        return "manual";
    }

    Plane averageOffsets(const Plane& input, int w, int h, const std::vector<Offset>& offsets) {
        Plane out(input.size());
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                double sum = 0;
                for (auto o : offsets) {
                    sum += input[static_cast<std::size_t>(std::clamp(y + o.y, 0, h - 1)) * w +
                                 std::clamp(x + o.x, 0, w - 1)];
                }
                out[static_cast<std::size_t>(y) * w + x] = sum / offsets.size();
            }
        }
        return out;
    }

    Plane smooth(const Plane& input, int w, int h) {
        Plane temp(input.size()), out(input.size());
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const auto i = static_cast<std::size_t>(y) * w + x;
                temp[i] =
                    (input[y * w + std::max(0, x - 1)] + 2 * input[i] + input[y * w + std::min(w - 1, x + 1)]) / 4;
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const auto i = static_cast<std::size_t>(y) * w + x;
                out[i] = (temp[std::max(0, y - 1) * w + x] + 2 * temp[i] + temp[std::min(h - 1, y + 1) * w + x]) / 4;
            }
        }
        return out;
    }

    Image morph(const Image& input, bool dilation, int radius) {
        requireMask(input);
        if (radius < 0 || radius > 100) {
            throw std::invalid_argument("Invalid morphology radius");
        }
        Image out(input.width, input.height);
        for (int y = 0; y < input.height; ++y) {
            for (int x = 0; x < input.width; ++x) {
                bool value = !dilation, done = false;
                for (int dy = -radius; dy <= radius && !done; ++dy) {
                    for (int dx = -radius; dx <= radius; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        const bool on = nx >= 0 && nx < input.width && ny >= 0 && ny < input.height &&
                                        input.pixels[ny * input.width + nx] != 0;
                        if (on == dilation) {
                            value = dilation;
                            done = true;
                            break;
                        }
                    }
                }
                out.pixels[y * input.width + x] = value ? 255 : 0;
            }
        }
        return out;
    }

    Labels label4(const Image& mask) {
        requireMask(mask);
        Labels result{mask.width, mask.height, 0, std::vector<int>(mask.size())};
        std::vector<int> queue;
        for (std::size_t seed = 0; seed < mask.size(); ++seed) {
            if (!mask.pixels[seed] || result.ids[seed]) {
                continue;
            }
            ++result.count;
            queue.clear();
            queue.push_back(static_cast<int>(seed));
            result.ids[seed] = result.count;
            for (std::size_t head = 0; head < queue.size(); ++head) {
                int pos = queue[head], x = pos % mask.width, y = pos / mask.width;
                for (auto d : std::array<Offset, 4>{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}}) {
                    int nx = x + d.x, ny = y + d.y;
                    if (nx < 0 || nx >= mask.width || ny < 0 || ny >= mask.height) {
                        continue;
                    }
                    const int j = ny * mask.width + nx;
                    if (mask.pixels[j] && !result.ids[j]) {
                        result.ids[j] = result.count;
                        queue.push_back(j);
                    }
                }
            }
        }
        return result;
    }

    Image threshold(const Features& f, const std::string& method, double value, double saturationMax) {
        Image out(f.width, f.height);
        for (std::size_t i = 0; i < out.size(); ++i) {
            bool on;
            if (method == "color") {
                on = f.brightness[i] * (1 - f.saturation[i]) >= value;
            } else if (method == "structure") {
                on = f.ridge[i] >= value;
            } else if (method == "combined") {
                on = f.ridge[i] >= value && f.saturation[i] <= saturationMax;
            } else {
                throw std::invalid_argument("Unknown method: " + method);
            }
            out.pixels[i] = on ? 255 : 0;
        }
        return out;
    }
} // namespace hw2
