#pragma once
/**
 * @file Stopwatch.h
 * @brief Wall-clock stopwatch based on a monotonic clock.
 *
 * Replaces the mix of clock(), gettimeofday() and clock_gettime() used by the original codes.
 * std::chrono::steady_clock is monotonic on every platform, so measured times never jump
 * backwards when the system clock is adjusted.
 */

#include <chrono>

namespace util {

class Stopwatch {
public:
    /// Starts measuring at construction time.
    Stopwatch() : start_(Clock::now()) {}

    /// Restarts the measurement from now.
    void restart() { start_ = Clock::now(); }

    /// @return Seconds elapsed since construction or the last restart().
    [[nodiscard]] double seconds() const {
        return std::chrono::duration<double>(Clock::now() - start_).count();
    }

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_;
};

}  // namespace util
