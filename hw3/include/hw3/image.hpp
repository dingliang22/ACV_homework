#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace hw3 {
    // 8-bit image, interleaved, 3 channels are stored B,G,R (same as OpenCV).
    struct Image {
        int w = 0, h = 0, c = 3;
        std::vector<std::uint8_t> d;
        Image() = default;
        Image(int w_, int h_, int c_ = 3, std::uint8_t v = 0) : w(w_), h(h_), c(c_), d(static_cast<std::size_t>(w_) * h_ * c_, v) {}
        bool empty() const { return d.empty(); }
        std::uint8_t* px(int x, int y) { return &d[(static_cast<std::size_t>(y) * w + x) * c]; }
        const std::uint8_t* px(int x, int y) const { return &d[(static_cast<std::size_t>(y) * w + x) * c]; }
    };

    // Inverse-warping lookup table: for each output pixel, the source position (x = column, y = row).
    // A negative value marks "no source" (output stays black).
    struct Map {
        int w = 0, h = 0;
        std::vector<float> x, y;
        Map(int w_, int h_) : w(w_), h(h_), x(static_cast<std::size_t>(w_) * h_, -1.f), y(static_cast<std::size_t>(w_) * h_, -1.f) {}
        bool valid(int px, int py) const { return x[static_cast<std::size_t>(py) * w + px] >= 0.f; }
    };

    // Image gradients of the gray, Gaussian-smoothed image (Sobel 3x3), used by edge detection.
    struct Gradient {
        int w = 0, h = 0;
        std::vector<float> gx, gy;
    };

    // ---- implemented by the backend (backend_manual.cpp / backend_opencv.cpp) ----
    const char* backendName();
    Image loadImage(const std::string& path);                // jpg / bmp / png...
    void saveImage(const std::string& path, const Image& img); // always BMP-compatible
    Image remap(const Image& src, const Map& map);            // bilinear inverse warping
    Gradient sobelGradient(const Image& bgr);                 // gray -> Gaussian 5x5 -> Sobel
} // namespace hw3
