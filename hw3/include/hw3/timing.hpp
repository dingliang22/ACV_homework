#pragma once

#include <algorithm>
#include <chrono>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace hw3 {
    // Stage timings (ms) collected while the program runs; printed as a table at the end.
    inline std::vector<std::pair<std::string, double>>& timingRows() {
        static std::vector<std::pair<std::string, double>> rows;
        return rows;
    }

    // Run fn once as warm-up, then `repeats` times; the average (ms) is recorded under `name`.
    inline double timeMs(const std::string& name, int repeats, const std::function<void()>& fn) {
        using Clock = std::chrono::steady_clock;
        fn();
        double total = 0;
        for (int i = 0; i < repeats; ++i) {
            const auto t0 = Clock::now();
            fn();
            total += std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        }
        const double ms = total / repeats;
        auto& rows = timingRows();
        auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return r.first == name; });
        if (it == rows.end()) {
            rows.emplace_back(name, ms);
        } else {
            it->second = ms;
        }
        return ms;
    }

    inline void printTimings(const std::string& backend, int repeats) {
        std::cout << "\nExecution time (ms, mean of " << repeats << " runs) - " << backend << "\n";
        for (const auto& r : timingRows()) {
            std::cout << "  " << std::left << std::setw(34) << r.first << std::right << std::setw(10) << std::fixed << std::setprecision(2) << r.second << "\n";
        }
    }
} // namespace hw3
