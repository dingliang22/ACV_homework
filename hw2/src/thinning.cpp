#include "hw2/processing.hpp"

#include <algorithm>
#include <array>

namespace hw2 {
    namespace {
        int localComponents(const std::array<int, 9>& patch, int foreground, bool eight) {
            std::array<bool, 9> visited{};
            int count = 0;
            for (int seed = 0; seed < 9; ++seed) {
                if (seed == 4 || visited[seed] || patch[seed] != foreground) {
                    continue;
                }
                ++count;
                std::array<int, 9> queue{};
                int head = 0, tail = 1;
                queue[0] = seed;
                visited[seed] = true;
                while (head < tail) {
                    int i = queue[head++];
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            if ((dx == 0 && dy == 0) || (!eight && dx != 0 && dy != 0)) {
                                continue;
                            }
                            int x = i % 3 + dx, y = i / 3 + dy;
                            if (x < 0 || x >= 3 || y < 0 || y >= 3) {
                                continue;
                            }
                            int j = y * 3 + x;
                            if (j == 4 || visited[j] || patch[j] != foreground) {
                                continue;
                            }
                            visited[j] = true;
                            queue[tail++] = j;
                        }
                    }
                }
            }
            return count;
        }
    } // namespace

    Image thin4(const Image& mask, int& iterations) {
        requireMask(mask);
        Image out = mask;
        iterations = 0;
        bool changed;
        // Sequential simple-point deletion preserves 4-connected foreground and 8-connected background.
        do {
            changed = false;
            ++iterations;
            for (auto direction : std::array<Offset, 4>{{{0, -1}, {0, 1}, {-1, 0}, {1, 0}}}) {
                for (int y = 0; y < out.height; ++y) {
                    for (int x = 0; x < out.width; ++x) {
                        const int i = y * out.width + x;
                        if (!out.pixels[i]) {
                            continue;
                        }
                        auto on = [&](int px, int py) {
                            return px >= 0 && px < out.width && py >= 0 && py < out.height &&
                                   out.pixels[py * out.width + px] != 0;
                        };
                        if (on(x + direction.x, y + direction.y)) {
                            continue;
                        }
                        std::array<int, 9> patch{};
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                patch[(dy + 1) * 3 + dx + 1] = on(x + dx, y + dy);
                            }
                        }
                        if (std::count(patch.begin(), patch.end(), 1) <= 2) {
                            continue;
                        }
                        if (localComponents(patch, 1, false) != 1 || localComponents(patch, 0, true) != 1) {
                            continue;
                        }
                        out.pixels[i] = 0;
                        changed = true;
                    }
                }
            }
        } while (changed);
        return out;
    }
} // namespace hw2
