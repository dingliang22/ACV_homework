// Baseline (sequential, Huffman) JPEG decoder written from the ITU T.81 specification.
#include "hw3/codec.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hw3 {
    namespace {
        const int kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                                 41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                                 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

        struct Huffman {
            std::uint8_t sym[256] = {};
            int mincode[17] = {}, maxcode[17] = {}, valptr[17] = {};
            bool ok = false;
            void build(const std::uint8_t* counts, const std::uint8_t* symbols, int total) {
                std::copy(symbols, symbols + total, sym);
                int code = 0, k = 0;
                for (int l = 1; l <= 16; ++l) {
                    valptr[l] = k;
                    mincode[l] = code;
                    code += counts[l - 1];
                    k += counts[l - 1];
                    maxcode[l] = counts[l - 1] ? code - 1 : -1;
                    code <<= 1;
                }
                ok = true;
            }
        };

        struct Component {
            int id = 0, h = 1, v = 1, tq = 0, td = 0, ta = 0;
            int pw = 0, ph = 0; // plane size (multiple of 8 * sampling)
            std::vector<std::uint8_t> plane;
            int pred = 0;
        };

        struct BitReader {
            const std::uint8_t* p;
            std::size_t n, pos;
            int cur = 0, cnt = 0;
            BitReader(const std::uint8_t* data, std::size_t size, std::size_t start) : p(data), n(size), pos(start) {}
            int bit() {
                if (cnt == 0) {
                    int b = 0;
                    if (pos < n) {
                        b = p[pos++];
                        if (b == 0xFF) {
                            if (pos < n && p[pos] == 0x00) {
                                ++pos; // stuffed byte
                            } else {
                                --pos; // marker: stay on it and feed zeros
                                b = 0;
                            }
                        }
                    }
                    cur = b;
                    cnt = 8;
                }
                return (cur >> --cnt) & 1;
            }
            int receive(int s) {
                int v = 0;
                while (s--) {
                    v = (v << 1) | bit();
                }
                return v;
            }
            void restart() {
                cnt = 0;
                while (pos + 1 < n && !(p[pos] == 0xFF && p[pos + 1] >= 0xD0 && p[pos + 1] <= 0xD7)) {
                    ++pos;
                }
                pos += 2;
            }
        };

        int decodeSymbol(BitReader& br, const Huffman& h) {
            int code = 0;
            for (int l = 1; l <= 16; ++l) {
                code = (code << 1) | br.bit();
                if (h.maxcode[l] >= 0 && code <= h.maxcode[l] && code >= h.mincode[l]) {
                    return h.sym[h.valptr[l] + code - h.mincode[l]];
                }
            }
            throw std::runtime_error("JPEG: bad Huffman code");
        }

        int extend(int v, int s) { return v < (1 << (s - 1)) ? v - (1 << s) + 1 : v; }

        // 8x8 inverse DCT with a precomputed cosine table.
        struct Idct {
            float t[8][8];
            Idct() {
                for (int x = 0; x < 8; ++x) {
                    for (int u = 0; u < 8; ++u) {
                        t[x][u] = static_cast<float>(0.5 * (u == 0 ? 1.0 / std::sqrt(2.0) : 1.0) * std::cos((2 * x + 1) * u * M_PI / 16.0));
                    }
                }
            }
            void run(const float* in, std::uint8_t* out, int stride) const {
                float tmp[64];
                for (int y = 0; y < 8; ++y) { // rows: over u
                    for (int x = 0; x < 8; ++x) {
                        float s = 0;
                        for (int u = 0; u < 8; ++u) {
                            s += t[x][u] * in[y * 8 + u];
                        }
                        tmp[y * 8 + x] = s;
                    }
                }
                for (int x = 0; x < 8; ++x) { // columns: over v
                    for (int y = 0; y < 8; ++y) {
                        float s = 0;
                        for (int v = 0; v < 8; ++v) {
                            s += t[y][v] * tmp[v * 8 + x];
                        }
                        int val = static_cast<int>(std::lround(s + 128.f));
                        out[y * stride + x] = static_cast<std::uint8_t>(std::clamp(val, 0, 255));
                    }
                }
            }
        };
    } // namespace

    Image decodeJpeg(const std::vector<std::uint8_t>& data) {
        const std::size_t n = data.size();
        if (n < 4 || data[0] != 0xFF || data[1] != 0xD8) {
            throw std::runtime_error("JPEG: missing SOI");
        }
        int qt[4][64] = {};
        Huffman dc[4], ac[4];
        std::vector<Component> comps;
        int width = 0, height = 0, restartInterval = 0;
        std::size_t pos = 2, scanStart = 0;
        bool gotScan = false;
        while (pos + 4 <= n && !gotScan) {
            if (data[pos] != 0xFF) {
                ++pos;
                continue;
            }
            const int marker = data[pos + 1];
            if (marker == 0xFF || marker == 0x00 || (marker >= 0xD0 && marker <= 0xD8) || marker == 0x01) {
                pos += (marker == 0xFF) ? 1 : 2;
                continue;
            }
            const std::size_t len = (data[pos + 2] << 8) | data[pos + 3];
            const std::uint8_t* s = &data[pos + 4];
            const std::uint8_t* end = &data[pos] + 2 + len;
            if (pos + 2 + len > n) {
                throw std::runtime_error("JPEG: truncated segment");
            }
            if (marker == 0xDB) {
                while (s < end) {
                    const int pq = s[0] >> 4, tq = s[0] & 15;
                    ++s;
                    for (int i = 0; i < 64; ++i) {
                        qt[tq & 3][kZigzag[i]] = pq ? (s[2 * i] << 8) | s[2 * i + 1] : s[i];
                    }
                    s += pq ? 128 : 64;
                }
            } else if (marker == 0xC0 || marker == 0xC1) {
                height = (s[1] << 8) | s[2];
                width = (s[3] << 8) | s[4];
                const int nc = s[5];
                comps.resize(nc);
                for (int i = 0; i < nc; ++i) {
                    comps[i].id = s[6 + 3 * i];
                    comps[i].h = s[7 + 3 * i] >> 4;
                    comps[i].v = s[7 + 3 * i] & 15;
                    comps[i].tq = s[8 + 3 * i] & 3;
                }
            } else if (marker == 0xC2 || (marker >= 0xC3 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC)) {
                throw std::runtime_error("JPEG: only baseline / extended sequential Huffman is supported");
            } else if (marker == 0xC4) {
                while (s < end) {
                    const int tc = s[0] >> 4, th = s[0] & 3;
                    ++s;
                    int total = 0;
                    for (int i = 0; i < 16; ++i) {
                        total += s[i];
                    }
                    (tc ? ac : dc)[th].build(s, s + 16, total);
                    s += 16 + total;
                }
            } else if (marker == 0xDD) {
                restartInterval = (s[0] << 8) | s[1];
            } else if (marker == 0xDA) {
                const int ns = s[0];
                if (ns != static_cast<int>(comps.size())) {
                    throw std::runtime_error("JPEG: multi-scan files are not supported");
                }
                for (int i = 0; i < ns; ++i) {
                    for (auto& c : comps) {
                        if (c.id == s[1 + 2 * i]) {
                            c.td = s[2 + 2 * i] >> 4;
                            c.ta = s[2 + 2 * i] & 15;
                        }
                    }
                }
                scanStart = pos + 2 + len;
                gotScan = true;
            }
            pos += 2 + len;
        }
        if (!gotScan || comps.empty() || width <= 0 || height <= 0) {
            throw std::runtime_error("JPEG: no image data");
        }

        int hmax = 1, vmax = 1;
        for (const auto& c : comps) {
            hmax = std::max(hmax, c.h);
            vmax = std::max(vmax, c.v);
        }
        const int mcuW = 8 * hmax, mcuH = 8 * vmax;
        const int mcux = (width + mcuW - 1) / mcuW, mcuy = (height + mcuH - 1) / mcuH;
        for (auto& c : comps) {
            c.pw = mcux * c.h * 8;
            c.ph = mcuy * c.v * 8;
            c.plane.assign(static_cast<std::size_t>(c.pw) * c.ph, 0);
        }

        BitReader br(data.data(), n, scanStart);
        static const Idct idct;
        int count = 0;
        for (int my = 0; my < mcuy; ++my) {
            for (int mx = 0; mx < mcux; ++mx) {
                if (restartInterval && count == restartInterval) {
                    br.restart();
                    for (auto& c : comps) {
                        c.pred = 0;
                    }
                    count = 0;
                }
                ++count;
                for (auto& c : comps) {
                    for (int by = 0; by < c.v; ++by) {
                        for (int bx = 0; bx < c.h; ++bx) {
                            float block[64] = {};
                            const int* q = qt[c.tq];
                            const int t = decodeSymbol(br, dc[c.td]);
                            c.pred += t ? extend(br.receive(t), t) : 0;
                            block[0] = static_cast<float>(c.pred * q[0]);
                            for (int k = 1; k < 64;) {
                                const int rs = decodeSymbol(br, ac[c.ta]);
                                const int r = rs >> 4, sz = rs & 15;
                                if (sz == 0) {
                                    if (r == 15) {
                                        k += 16;
                                        continue;
                                    }
                                    break;
                                }
                                k += r;
                                if (k > 63) {
                                    break;
                                }
                                const int zz = kZigzag[k];
                                block[zz] = static_cast<float>(extend(br.receive(sz), sz) * q[zz]);
                                ++k;
                            }
                            const int ox = (mx * c.h + bx) * 8, oy = (my * c.v + by) * 8;
                            idct.run(block, &c.plane[static_cast<std::size_t>(oy) * c.pw + ox], c.pw);
                        }
                    }
                }
            }
        }

        Image img(width, height, comps.size() == 1 ? 1 : 3);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                auto sample = [&](const Component& c) {
                    const int sx = x * c.h / hmax, sy = y * c.v / vmax;
                    return static_cast<int>(c.plane[static_cast<std::size_t>(sy) * c.pw + sx]);
                };
                std::uint8_t* o = img.px(x, y);
                if (comps.size() == 1) {
                    o[0] = static_cast<std::uint8_t>(sample(comps[0]));
                } else {
                    const double Y = sample(comps[0]), cb = sample(comps[1]) - 128.0, cr = sample(comps[2]) - 128.0;
                    const double r = Y + 1.402 * cr, g = Y - 0.344136 * cb - 0.714136 * cr, b = Y + 1.772 * cb;
                    o[0] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(b)), 0, 255));
                    o[1] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(g)), 0, 255));
                    o[2] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(r)), 0, 255));
                }
            }
        }
        return img;
    }
} // namespace hw3
