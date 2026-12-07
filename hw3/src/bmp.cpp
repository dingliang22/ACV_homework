#include "hw3/codec.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace hw3 {
    std::vector<std::uint8_t> readFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            throw std::runtime_error("Cannot open " + path);
        }
        return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    }

    namespace {
        std::uint32_t u32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
        std::uint16_t u16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
    } // namespace

    Image readBmp(const std::string& path) {
        const auto b = readFile(path);
        if (b.size() < 54 || b[0] != 'B' || b[1] != 'M') {
            throw std::runtime_error("Not a BMP: " + path);
        }
        const std::uint32_t off = u32(&b[10]);
        const int w = static_cast<int>(u32(&b[18]));
        int h = static_cast<int>(u32(&b[22]));
        const int bpp = u16(&b[28]);
        if (u32(&b[30]) != 0 || (bpp != 24 && bpp != 32 && bpp != 8)) {
            throw std::runtime_error("Unsupported BMP format: " + path);
        }
        const bool topDown = h < 0;
        h = std::abs(h);
        const int ch = bpp == 8 ? 1 : 3;
        Image img(w, h, ch);
        const std::size_t stride = (static_cast<std::size_t>(w) * bpp / 8 + 3) & ~std::size_t(3);
        for (int y = 0; y < h; ++y) {
            const std::uint8_t* row = &b[off + stride * (topDown ? y : h - 1 - y)];
            for (int x = 0; x < w; ++x) {
                for (int k = 0; k < ch; ++k) {
                    img.px(x, y)[k] = row[x * (bpp / 8) + k];
                }
            }
        }
        return img;
    }

    void writeBmp(const std::string& path, const Image& img) {
        const int w = img.w, h = img.h;
        const std::size_t stride = (static_cast<std::size_t>(w) * 3 + 3) & ~std::size_t(3);
        std::vector<std::uint8_t> out(54 + stride * h, 0);
        auto put32 = [&](std::size_t o, std::uint32_t v) {
            for (int i = 0; i < 4; ++i) {
                out[o + i] = static_cast<std::uint8_t>(v >> (8 * i));
            }
        };
        out[0] = 'B';
        out[1] = 'M';
        put32(2, static_cast<std::uint32_t>(out.size()));
        put32(10, 54);
        put32(14, 40);
        put32(18, w);
        put32(22, h);
        out[26] = 1;
        out[28] = 24;
        put32(34, static_cast<std::uint32_t>(stride * h));
        put32(38, 2834);
        put32(42, 2834);
        for (int y = 0; y < h; ++y) {
            std::uint8_t* row = &out[54 + stride * (h - 1 - y)];
            for (int x = 0; x < w; ++x) {
                const std::uint8_t* p = img.px(x, y);
                for (int k = 0; k < 3; ++k) {
                    row[x * 3 + k] = img.c == 1 ? p[0] : p[k];
                }
            }
        }
        std::ofstream f(path, std::ios::binary);
        if (!f) {
            throw std::runtime_error("Cannot write " + path);
        }
        f.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    }
} // namespace hw3
