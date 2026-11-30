#include "hw2/image.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace hw2 {
    Image::Image(int w, int h, int c) : width(w), height(h), channels(c) {
        if (w <= 0 || h <= 0 || (c != 1 && c != 3) || static_cast<std::uint64_t>(w) * h * c > 1024ULL * 1024 * 1024) {
            throw std::invalid_argument("Invalid or oversized image dimensions");
        }
        pixels.resize(size() * c);
    }

    namespace {
        std::uint32_t readLE(const std::vector<std::uint8_t>& b, std::size_t p, int n) {
            std::uint32_t v = 0;
            for (int i = 0; i < n; ++i) {
                v |= static_cast<std::uint32_t>(b.at(p + i)) << (8 * i);
            }
            return v;
        }

        void writeLE(std::ostream& out, std::uint32_t value, int bytes) {
            for (int i = 0; i < bytes; ++i) {
                out.put(static_cast<char>((value >> (8 * i)) & 255));
            }
        }
    } // namespace

    Image loadImage(const std::filesystem::path& path, bool mask) {
        auto extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension == ".png") return loadPng(path, mask);
        if (extension == ".bmp") return loadBmp(path, mask);
        throw std::runtime_error("Expected PNG or BMP: " + path.string());
    }

    Image loadBmp(const std::filesystem::path& path, bool mask) {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) {
            throw std::runtime_error("Cannot read BMP: " + path.string());
        }
        const auto length = in.tellg();
        if (length < 54 || length > 1024LL * 1024 * 1024) {
            throw std::runtime_error("Invalid BMP size");
        }
        std::vector<std::uint8_t> data(static_cast<std::size_t>(length));
        in.seekg(0);
        in.read(reinterpret_cast<char*>(data.data()), length);
        if (!in || data[0] != 'B' || data[1] != 'M' || readLE(data, 14, 4) < 40 || readLE(data, 26, 2) != 1 ||
            readLE(data, 30, 4) != 0) {
            throw std::runtime_error("Expected an uncompressed Windows BMP");
        }
        const auto offset = readLE(data, 10, 4);
        const int w = static_cast<std::int32_t>(readLE(data, 18, 4));
        const int rawH = static_cast<std::int32_t>(readLE(data, 22, 4));
        const int bits = static_cast<int>(readLE(data, 28, 2));
        if (rawH == std::numeric_limits<int>::min() || (bits != 24 && bits != 32)) {
            throw std::runtime_error("BMP must be uncompressed RGB24 or RGB32");
        }
        const int h = rawH < 0 ? -rawH : rawH;
        Image image(w, h, mask ? 1 : 3);
        const std::size_t stride = (static_cast<std::size_t>(w) * (bits / 8) + 3) & ~std::size_t(3);
        if (offset < 54 || offset > data.size() || stride * h > data.size() - offset) {
            throw std::runtime_error("Truncated BMP pixels");
        }
        for (int y = 0; y < h; ++y) {
            const auto row = offset + (rawH < 0 ? y : h - 1 - y) * stride;
            for (int x = 0; x < w; ++x) {
                const auto src = row + static_cast<std::size_t>(x) * (bits / 8);
                const auto dst = (static_cast<std::size_t>(y) * w + x) * image.channels;
                if (mask) {
                    image.pixels[dst] =
                        (299 * data[src + 2] + 587 * data[src + 1] + 114 * data[src] >= 128000) ? 255 : 0;
                } else {
                    for (int c = 0; c < 3; ++c) {
                        image.pixels[dst + c] = data[src + 2 - c];
                    }
                }
            }
        }
        return image;
    }

    void saveBmp(const Image& image, const std::filesystem::path& path) {
        if (image.empty() || image.pixels.size() != image.size() * image.channels) {
            throw std::invalid_argument("Invalid image buffer");
        }
        if (!path.parent_path().empty()) {
            std::filesystem::create_directories(path.parent_path());
        }
        std::ofstream out(path, std::ios::binary);
        if (!out) {
            throw std::runtime_error("Cannot write " + path.string());
        }
        const std::uint32_t stride = (image.width * 3U + 3) & ~3U;
        out.write("BM", 2);
        writeLE(out, 54 + stride * image.height, 4);
        writeLE(out, 0, 4);
        writeLE(out, 54, 4);
        writeLE(out, 40, 4);
        writeLE(out, image.width, 4);
        writeLE(out, image.height, 4);
        writeLE(out, 1, 2);
        writeLE(out, 24, 2);
        writeLE(out, 0, 4);
        writeLE(out, stride * image.height, 4);
        for (int i = 0; i < 4; ++i) {
            writeLE(out, 0, 4);
        }
        for (int y = image.height - 1; y >= 0; --y) {
            for (int x = 0; x < image.width; ++x) {
                const auto p = (static_cast<std::size_t>(y) * image.width + x) * image.channels;
                for (int c = 2; c >= 0; --c) {
                    out.put(static_cast<char>(image.pixels[p + (image.channels == 1 ? 0 : c)]));
                }
            }
            for (unsigned x = image.width * 3U; x < stride; ++x) {
                out.put(0);
            }
        }
        if (!out) {
            throw std::runtime_error("Failed writing " + path.string());
        }
    }

    Image toRgb(const Image& image) {
        if (image.channels == 3) {
            return image;
        }
        Image rgb(image.width, image.height, 3);
        for (std::size_t i = 0; i < image.size(); ++i) {
            for (int c = 0; c < 3; ++c) {
                rgb.pixels[3 * i + c] = image.pixels[i];
            }
        }
        return rgb;
    }

    void requireMask(const Image& mask) {
        if (mask.empty() || mask.channels != 1 || mask.pixels.size() != mask.size() ||
            std::any_of(mask.pixels.begin(), mask.pixels.end(), [](auto p) { return p != 0 && p != 255; })) {
            throw std::invalid_argument("Expected a nonempty binary mask (0 or 255)");
        }
    }
} // namespace hw2
