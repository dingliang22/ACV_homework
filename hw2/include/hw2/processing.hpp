#pragma once

#include "image.hpp"

#include <array>
#include <string>
#include <vector>

namespace hw2 {
    using Plane = std::vector<double>;

    struct Offset {
        int x, y;
    };

    struct Labels {
        int width = 0, height = 0, count = 0;
        std::vector<int> ids;
    };

    struct Region {
        int label = 0;
        std::size_t area = 0;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        double cx = 0, cy = 0, axisLength = 0, orientation = 0;
    };

    struct Features {
        int width = 0, height = 0;
        Plane brightness, saturation, ridge;
    };

    struct Metrics {
        std::uint64_t tp = 0, fp = 0, fn = 0, tn = 0, sad = 0;
        double precision = 0, recall = 0, iou = 0, dice = 0;
    };

    const char* backendName();
    Plane smooth(const Plane& input, int width, int height);
    Plane averageOffsets(const Plane& input, int width, int height, const std::vector<Offset>& offsets);
    Image morph(const Image& input, bool dilation, int radius);
    Labels label4(const Image& mask);
    std::vector<Region> measure(const Labels& labels);
    Image drawRegions(const Image& image, const std::vector<Region>& regions, std::size_t minimumArea);
    Image threshold(const Features& f, const std::string& method, double value, double saturationMax);

    Features extract(const Image& image, bool withStructure = true);
    Image closeMask(const Image& binary, int radius);
    void retainRegions(Image& mask, Labels& labels, std::size_t minimumArea, const Image& seeds);
    Image thin4(const Image& mask, int& iterations);
    Metrics evaluate(const Image& prediction, const Image& truth);
    Image errorMap(const Image& prediction, const Image& truth);
    Image overlay(const Image& rgb, const Image& mask, bool skeleton = false);
    Image featureImage(const Plane& values, int width, int height, double scale = 1);
} // namespace hw2
