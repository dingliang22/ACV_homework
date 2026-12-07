#include "hw3/calib.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace hw3 {
    namespace {
        // Minimal JSON value + recursive-descent parser (enough for stitch.json).
        struct Json {
            double num = 0;
            std::string str;
            std::vector<Json> arr;
            std::map<std::string, Json> obj;
            const Json& at(const std::string& k) const {
                auto it = obj.find(k);
                if (it == obj.end()) {
                    throw std::runtime_error("stitch.json: missing key " + k);
                }
                return it->second;
            }
        };

        struct Parser {
            const std::string& s;
            std::size_t i = 0;
            void ws() {
                while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
                    ++i;
                }
            }
            Json value() {
                ws();
                Json j;
                if (s[i] == '{') {
                    ++i;
                    for (ws(); s[i] != '}'; ws()) {
                        const std::string key = string();
                        ws();
                        ++i; // ':'
                        j.obj[key] = value();
                        ws();
                        if (s[i] == ',') {
                            ++i;
                        }
                    }
                    ++i;
                } else if (s[i] == '[') {
                    ++i;
                    for (ws(); s[i] != ']'; ws()) {
                        j.arr.push_back(value());
                        ws();
                        if (s[i] == ',') {
                            ++i;
                        }
                    }
                    ++i;
                } else if (s[i] == '"') {
                    j.str = string();
                } else {
                    char* end = nullptr;
                    j.num = std::strtod(s.c_str() + i, &end);
                    if (end == s.c_str() + i) { // true / false / null
                        while (i < s.size() && std::isalpha(static_cast<unsigned char>(s[i]))) {
                            ++i;
                        }
                    } else {
                        i = static_cast<std::size_t>(end - s.c_str());
                    }
                }
                return j;
            }
            std::string string() {
                std::string r;
                ++i;
                while (s[i] != '"') {
                    r += s[i++];
                }
                ++i;
                return r;
            }
        };
    } // namespace

    std::vector<Camera> loadCameras(const std::string& path) {
        std::ifstream f(path);
        if (!f) {
            throw std::runtime_error("Cannot open " + path);
        }
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string text = ss.str();
        Parser p{text};
        const Json root = p.value();
        std::vector<Camera> cams(root.at("camParams").arr.size());
        for (const Json& j : root.at("camParams").arr) {
            const int id = static_cast<int>(j.at("camId").num);
            Camera& c = cams.at(id);
            c.name = j.at("camInfo").str;
            const auto& K = j.at("oriIntrinsics").arr;
            c.fx = K[0].num;
            c.cx = K[2].num;
            c.fy = K[4].num;
            c.cy = K[5].num;
            for (int i = 0; i < 4; ++i) {
                c.k[i] = j.at("Distortion").arr[i].num;
            }
            const auto& E = j.at("Extrinsics").arr; // 3x4 [R|t] row by row
            for (int r = 0; r < 3; ++r) {
                for (int q = 0; q < 3; ++q) {
                    c.R[r * 3 + q] = E[r * 4 + q].num;
                }
                c.t[r] = E[r * 4 + 3].num;
            }
            for (int q = 0; q < 3; ++q) { // C = -R^T t
                c.C[q] = -(c.R[0 * 3 + q] * c.t[0] + c.R[1 * 3 + q] * c.t[1] + c.R[2 * 3 + q] * c.t[2]);
            }
            c.visStart = j.at("VisualStart").num;
            c.visEnd = j.at("VisualEnd").num;
        }
        return cams;
    }

    TopView loadTopView(const std::string& path) {
        std::ifstream f(path);
        if (!f) {
            throw std::runtime_error("Cannot open " + path);
        }
        TopView tv;
        std::string line;
        while (std::getline(f, line)) {
            line = line.substr(0, line.find('#'));
            const auto colon = line.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            const std::string key = line.substr(0, colon);
            const double v = std::atof(line.c_str() + colon + 1);
            if (key == "BevCam.fx") {
                tv.ppm = v;
            } else if (key == "BevCam.cx") {
                tv.cx = v;
            } else if (key == "BevCam.cy") {
                tv.cy = v;
            } else if (key == "BevCam.ImgWidth") {
                tv.w = static_cast<int>(v);
            } else if (key == "BevCam.ImgHeight") {
                tv.h = static_cast<int>(v);
            }
        }
        return tv;
    }
} // namespace hw3
