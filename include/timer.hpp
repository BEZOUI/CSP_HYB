#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  timer.hpp — High-resolution timing utility
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include <chrono>

namespace hyb {

class Timer {
public:
    using Clock = std::chrono::high_resolution_clock;
    using TimePoint = Clock::time_point;

    Timer() : start_(Clock::now()) {}

    void reset() { start_ = Clock::now(); }

    double elapsed_seconds() const {
        auto now = Clock::now();
        return std::chrono::duration<double>(now - start_).count();
    }

    double elapsed_ms() const {
        return elapsed_seconds() * 1000.0;
    }

private:
    TimePoint start_;
};

} // namespace hyb
