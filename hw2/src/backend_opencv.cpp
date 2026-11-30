#include "hw2/processing.hpp"

#include <algorithm>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <stdexcept>

namespace hw2 {
    const char* backendName() {
        return "opencv";
    }

    Plane smooth(const Plane& input, int w, int h) {
        Plane out(input.size());
        cv::Mat src(h, w, CV_64F, const_cast<double*>(input.data())), dst(h, w, CV_64F, out.data());
        double coefficients[] = {.25, .5, .25};
        cv::Mat kernel(1, 3, CV_64F, coefficients);
        cv::sepFilter2D(src, dst, -1, kernel, kernel, cv::Point(-1, -1), 0, cv::BORDER_REPLICATE);
        return out;
    }

    Plane averageOffsets(const Plane& input, int w, int h, const std::vector<Offset>& offsets) {
        int radius = 0;
        for (auto o : offsets) {
            radius = std::max({radius, std::abs(o.x), std::abs(o.y)});
        }
        cv::Mat src(h, w, CV_64F, const_cast<double*>(input.data())), padded;
        cv::copyMakeBorder(src, padded, radius, radius, radius, radius, cv::BORDER_REPLICATE);
        Plane out(input.size(), 0);
        cv::Mat dst(h, w, CV_64F, out.data());
        for (auto o : offsets) {
            cv::add(dst, padded(cv::Rect(radius + o.x, radius + o.y, w, h)), dst);
        }
        dst /= static_cast<double>(offsets.size());
        return out;
    }

    Image morph(const Image& input, bool dilation, int radius) {
        requireMask(input);
        if (radius < 0 || radius > 100) {
            throw std::invalid_argument("Invalid morphology radius");
        }
        Image out(input.width, input.height);
        cv::Mat src(input.height, input.width, CV_8U, const_cast<std::uint8_t*>(input.pixels.data()));
        cv::Mat dst(out.height, out.width, CV_8U, out.pixels.data());
        const auto kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(radius * 2 + 1, radius * 2 + 1));
        if (dilation) {
            cv::dilate(src, dst, kernel, cv::Point(-1, -1), 1, cv::BORDER_CONSTANT, cv::Scalar(0));
        } else {
            cv::erode(src, dst, kernel, cv::Point(-1, -1), 1, cv::BORDER_CONSTANT, cv::Scalar(0));
        }
        return out;
    }

    Labels label4(const Image& mask) {
        requireMask(mask);
        Labels result{mask.width, mask.height, 0, std::vector<int>(mask.size())};
        cv::Mat src(mask.height, mask.width, CV_8U, const_cast<std::uint8_t*>(mask.pixels.data()));
        cv::Mat dst(mask.height, mask.width, CV_32S, result.ids.data());
        result.count = cv::connectedComponents(src, dst, 4, CV_32S, cv::CCL_WU) - 1;
        return result;
    }

    Image threshold(const Features& f, const std::string& method, double value, double saturationMax) {
        Image out(f.width, f.height);
        cv::Mat brightness(f.height, f.width, CV_64F, const_cast<double*>(f.brightness.data()));
        cv::Mat sat(f.height, f.width, CV_64F, const_cast<double*>(f.saturation.data()));
        cv::Mat ridge(f.height, f.width, CV_64F, const_cast<double*>(f.ridge.data()));
        cv::Mat dst(out.height, out.width, CV_8U, out.pixels.data());
        if (method == "color") {
            cv::Mat score = brightness.mul(1 - sat);
            cv::compare(score, value, dst, cv::CMP_GE);
        } else if (method == "structure" || method == "combined") {
            cv::compare(ridge, value, dst, cv::CMP_GE);
            if (method == "combined") {
                cv::Mat allowed;
                cv::compare(sat, saturationMax, allowed, cv::CMP_LE);
                cv::bitwise_and(dst, allowed, dst);
            }
        } else {
            throw std::invalid_argument("Unknown method: " + method);
        }
        return out;
    }
} // namespace hw2
