#include "hw2/image.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace hw2 {
namespace {
using Bytes = std::vector<std::uint8_t>;

void check(bool valid) {
    if (!valid) throw std::runtime_error("Invalid or unsupported PNG data");
}

std::uint32_t big(const Bytes& data, std::size_t p) {
    return (std::uint32_t(data.at(p)) << 24) | (std::uint32_t(data.at(p + 1)) << 16) |
           (std::uint32_t(data.at(p + 2)) << 8) | data.at(p + 3);
}

std::uint32_t crc(const Bytes& data, std::size_t begin, std::size_t end) {
    std::uint32_t value = 0xffffffff;
    for (auto i = begin; i < end; ++i) {
        value ^= data[i];
        for (int b = 0; b < 8; ++b) value = (value >> 1) ^ (0xedb88320U & (0U - (value & 1)));
    }
    return ~value;
}

struct Bits {
    const Bytes& data;
    std::size_t position = 16;
    unsigned read(int count) {
        check(position + count <= (data.size() - 4) * 8);
        unsigned value = 0;
        for (int i = 0; i < count; ++i, ++position)
            value |= unsigned((data[position / 8] >> (position % 8)) & 1) << i;
        return value;
    }
};

struct Huffman {
    std::array<int, 16> counts{};
    std::vector<int> symbols;
    explicit Huffman(const std::vector<int>& lengths) {
        for (int n : lengths) { check(n >= 0 && n <= 15); ++counts[n]; }
        int left = 1;
        for (int n = 1; n <= 15; ++n) { left = left * 2 - counts[n]; check(left >= 0); }
        for (int n = 1; n <= 15; ++n)
            for (std::size_t i = 0; i < lengths.size(); ++i)
                if (lengths[i] == n) symbols.push_back(static_cast<int>(i));
    }
    int decode(Bits& bits) const {
        int code = 0, first = 0, index = 0;
        for (int n = 1; n <= 15; ++n) {
            code = (code << 1) | bits.read(1);
            if (code >= first && code - first < counts[n]) return symbols.at(index + code - first);
            index += counts[n];
            first = (first + counts[n]) << 1;
        }
        throw std::runtime_error("Invalid PNG Huffman code");
    }
};

Bytes inflate(const Bytes& input, std::size_t expected) {
    check(input.size() >= 6 && (input[0] & 15) == 8 && (input[0] >> 4) <= 7 &&
          ((unsigned(input[0]) << 8) + input[1]) % 31 == 0 && !(input[1] & 32));
    Bits bits{input};
    Bytes out;
    out.reserve(expected);
    auto append = [&](int value) { check(out.size() < expected); out.push_back(value); };
    bool last;
    do {
        last = bits.read(1);
        const int type = bits.read(2);
        if (type == 0) {
            bits.position = (bits.position + 7) & ~std::size_t(7);
            const unsigned length = bits.read(16), inverse = bits.read(16);
            check((length ^ inverse) == 65535);
            for (unsigned i = 0; i < length; ++i) append(bits.read(8));
            continue;
        }
        check(type != 3);
        std::vector<int> literal(288), distance(32, 5);
        if (type == 1) {
            for (int i = 0; i < 288; ++i) literal[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        } else {
            const int nl = bits.read(5) + 257, nd = bits.read(5) + 1, nc = bits.read(4) + 4;
            check(nl <= 286);
            constexpr int order[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            std::vector<int> lengths(19);
            for (int i = 0; i < nc; ++i) lengths[order[i]] = bits.read(3);
            Huffman codes(lengths);
            lengths.clear();
            while (int(lengths.size()) < nl + nd) {
                const int symbol = codes.decode(bits);
                if (symbol < 16) lengths.push_back(symbol);
                else {
                    check(symbol != 16 || !lengths.empty());
                    const int value = symbol == 16 ? lengths.back() : 0;
                    const int count = symbol == 16 ? bits.read(2) + 3 : symbol == 17 ? bits.read(3) + 3 : bits.read(7) + 11;
                    check(int(lengths.size()) + count <= nl + nd);
                    lengths.insert(lengths.end(), count, value);
                }
            }
            literal.assign(lengths.begin(), lengths.begin() + nl);
            distance.assign(lengths.begin() + nl, lengths.end());
        }
        check(literal[256] != 0);
        const Huffman lit(literal), dist(distance);
        constexpr int lengthBase[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
        constexpr int lengthExtra[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
        constexpr int distBase[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
        for (;;) {
            const int symbol = lit.decode(bits);
            if (symbol == 256) break;
            if (symbol < 256) { append(symbol); continue; }
            check(symbol <= 285);
            const int n = symbol - 257;
            const int length = lengthBase[n] + bits.read(lengthExtra[n]);
            const int d = dist.decode(bits);
            check(d < 30);
            const unsigned offset = distBase[d] + bits.read(d < 4 ? 0 : d / 2 - 1);
            check(offset <= out.size());
            for (int i = 0; i < length; ++i) append(out[out.size() - offset]);
        }
    } while (!last);
    check(out.size() == expected && (bits.position + 7) / 8 == input.size() - 4);
    std::uint32_t a = 1, b = 0;
    for (auto v : out) { a = (a + v) % 65521; b = (b + a) % 65521; }
    check((b << 16 | a) == big(input, input.size() - 4));
    return out;
}
}

Image loadPng(const std::filesystem::path& path, bool mask) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("Cannot read PNG: " + path.string());
    const auto size = in.tellg();
    check(size >= 33 && size <= 256 * 1024 * 1024);
    Bytes data(static_cast<std::size_t>(size));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), size);
    const Bytes signature{137,80,78,71,13,10,26,10};
    check(bool(in) && std::equal(signature.begin(), signature.end(), data.begin()));
    Bytes compressed, palette;
    int width = 0, height = 0, depth = 0, type = -1;
    bool ended = false;
    for (std::size_t p = 8; p + 12 <= data.size();) {
        const auto length = big(data, p);
        check(length <= data.size() - p - 12);
        const std::string chunk(data.begin() + p + 4, data.begin() + p + 8);
        check(crc(data, p + 4, p + 8 + length) == big(data, p + 8 + length));
        if (p == 8) check(chunk == "IHDR");
        const auto q = p + 8;
        if (chunk == "IHDR") {
            check(p == 8 && length == 13 && big(data, q) <= 32768 && big(data, q + 4) <= 32768);
            width = big(data, q); height = big(data, q + 4); depth = data[q + 8]; type = data[q + 9];
            check(width > 0 && height > 0 && data[q + 10] == 0 && data[q + 11] == 0);
            if (data[q + 12] != 0) throw std::runtime_error("Please save PNG without interlacing: " + path.string());
            check((type == 0 && (depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16)) ||
                  (type == 3 && (depth == 1 || depth == 2 || depth == 4 || depth == 8)) ||
                  ((type == 2 || type == 4 || type == 6) && (depth == 8 || depth == 16)));
        } else if (chunk == "PLTE") {
            check(length > 0 && length <= 768 && length % 3 == 0);
            palette.assign(data.begin() + q, data.begin() + q + length);
        } else if (chunk == "IDAT") compressed.insert(compressed.end(), data.begin() + q, data.begin() + q + length);
        else if (chunk == "IEND") { check(length == 0); ended = true; break; }
        else check((data[p + 4] & 32) != 0);
        p += length + 12;
    }
    check(ended && !compressed.empty() && (type != 3 || !palette.empty()));
    const int channels = type == 2 ? 3 : type == 4 ? 2 : type == 6 ? 4 : 1;
    const std::size_t stride = (std::size_t(width) * channels * depth + 7) / 8;
    check((stride + 1) * height <= 256 * 1024 * 1024);
    const auto raw = inflate(compressed, (stride + 1) * height);
    const int bytesPerPixel = std::max(1, channels * depth / 8);
    Bytes previous(stride), row(stride);
    Image image(width, height, mask ? 1 : 3);
    for (int y = 0; y < height; ++y) {
        const auto start = std::size_t(y) * (stride + 1);
        const int filter = raw[start];
        check(filter <= 4);
        for (std::size_t x = 0; x < stride; ++x) {
            const int a = x >= unsigned(bytesPerPixel) ? row[x - bytesPerPixel] : 0;
            const int b = previous[x], c = x >= unsigned(bytesPerPixel) ? previous[x - bytesPerPixel] : 0;
            const int pa = std::abs(b - c), pb = std::abs(a - c), pc = std::abs(a + b - 2 * c);
            const int predictor = filter == 0 ? 0 : filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 :
                                  pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            row[x] = raw[start + x + 1] + predictor;
        }
        for (int x = 0; x < width; ++x) {
            auto sample = [&](int c) -> int {
                const auto bit = (std::size_t(x) * channels + c) * depth;
                return depth >= 8 ? row[bit / 8] : (row[bit / 8] >> (8 - depth - bit % 8)) & ((1 << depth) - 1);
            };
            int r, g, b;
            if (type == 3) {
                const auto index = std::size_t(sample(0)) * 3;
                check(index + 2 < palette.size());
                r = palette[index]; g = palette[index + 1]; b = palette[index + 2];
            } else if (type == 2 || type == 6) { r = sample(0); g = sample(1); b = sample(2); }
            else { r = sample(0); if (depth < 8) r = r * 255 / ((1 << depth) - 1); g = b = r; }
            // Screenshots are opaque; ignore alpha just as the RGB32 BMP reader does.
            const auto dst = (std::size_t(y) * width + x) * image.channels;
            if (mask) image.pixels[dst] = 299 * r + 587 * g + 114 * b >= 128000 ? 255 : 0;
            else { image.pixels[dst] = r; image.pixels[dst + 1] = g; image.pixels[dst + 2] = b; }
        }
        previous.swap(row);
    }
    return image;
}
} // namespace hw2
