#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace hw2 {
    struct Image {
        int width = 0, height = 0, channels = 0;
        std::vector<std::uint8_t> pixels;
        Image() = default;
        Image(int w, int h, int c = 1);

        std::size_t size() const { return static_cast<std::size_t>(width) * height; }

        bool empty() const { return pixels.empty(); }
    };

    Image loadPng(const std::filesystem::path& path, bool mask = false);
    Image loadImage(const std::filesystem::path& path, bool mask = false);
    Image loadBmp(const std::filesystem::path& path, bool mask = false);
    void saveBmp(const Image& image, const std::filesystem::path& path);
    Image toRgb(const Image& image);
    void requireMask(const Image& mask);
} // namespace hw2
