#pragma once

#include "hw3/image.hpp"

namespace hw3 {
    // Hand-written decoders / encoders (no third-party library).
    Image decodeJpeg(const std::vector<std::uint8_t>& data); // baseline JPEG, Huffman, any sub-sampling
    Image readBmp(const std::string& path);                  // uncompressed 8/24/32-bit BMP
    void writeBmp(const std::string& path, const Image& img);
    std::vector<std::uint8_t> readFile(const std::string& path);
} // namespace hw3
