// Backend built on OpenCV.
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <stdexcept>

#include "hw3/image.hpp"

namespace hw3 {
    const char* backendName() { return "opencv"; }

    Image loadImage(const std::string& path) {
        cv::Mat m = cv::imread(path, cv::IMREAD_COLOR);
        if (m.empty()) {
            throw std::runtime_error("Cannot read " + path);
        }
        Image img(m.cols, m.rows, 3);
        std::copy(m.data, m.data + img.d.size(), img.d.begin());
        return img;
    }

    void saveImage(const std::string& path, const Image& img) {
        cv::Mat m(img.h, img.w, img.c == 1 ? CV_8UC1 : CV_8UC3, const_cast<std::uint8_t*>(img.d.data()));
        if (!cv::imwrite(path, m)) {
            throw std::runtime_error("Cannot write " + path);
        }
    }

    Image remap(const Image& src, const Map& map) {
        cv::Mat s(src.h, src.w, src.c == 1 ? CV_8UC1 : CV_8UC3, const_cast<std::uint8_t*>(src.d.data()));
        cv::Mat mx(map.h, map.w, CV_32FC1, const_cast<float*>(map.x.data()));
        cv::Mat my(map.h, map.w, CV_32FC1, const_cast<float*>(map.y.data()));
        cv::Mat dst;
        cv::remap(s, dst, mx, my, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar::all(0));
        Image out(map.w, map.h, src.c);
        std::copy(dst.data, dst.data + out.d.size(), out.d.begin());
        return out;
    }

    Gradient sobelGradient(const Image& bgr) {
        cv::Mat src(bgr.h, bgr.w, bgr.c == 1 ? CV_8UC1 : CV_8UC3, const_cast<std::uint8_t*>(bgr.d.data()));
        cv::Mat gray, blur, gx, gy;
        if (bgr.c == 1) {
            gray = src;
        } else {
            cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);
        }
        gray.convertTo(gray, CV_32F);
        cv::GaussianBlur(gray, blur, cv::Size(5, 5), 1.0, 1.0, cv::BORDER_REPLICATE);
        cv::Sobel(blur, gx, CV_32F, 1, 0, 3, 1.0, 0.0, cv::BORDER_REPLICATE);
        cv::Sobel(blur, gy, CV_32F, 0, 1, 3, 1.0, 0.0, cv::BORDER_REPLICATE);
        Gradient g;
        g.w = bgr.w;
        g.h = bgr.h;
        g.gx.assign(reinterpret_cast<float*>(gx.data), reinterpret_cast<float*>(gx.data) + static_cast<std::size_t>(g.w) * g.h);
        g.gy.assign(reinterpret_cast<float*>(gy.data), reinterpret_cast<float*>(gy.data) + static_cast<std::size_t>(g.w) * g.h);
        return g;
    }
} // namespace hw3
