#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

namespace retroz {

// Whether to pace emulation by the display's VSync: only when the display refreshes within 1%
// of the core's frame rate (e.g. a 60 Hz display for a 60.0988 Hz SNES). Dynamic audio rate
// control absorbs the small difference. Otherwise a timer paces frames and VSync is off.
inline bool shouldSyncToVsync(double displayHz, double coreFps) {
    if (displayHz <= 0.0 || coreFps <= 0.0) return false;
    return std::abs(displayHz - coreFps) / coreFps <= 0.01;
}

// Notices VSync that waits less than the display's refresh rate asks. With two displays, SDL on
// macOS can keep waiting for the one the window came from: a game on a 60 Hz display then runs at
// the other's 165 Hz.
class SwapWatch {
public:
    void reset() { start_ = 0; }

    // Call after each swap. True when a quarter of a second of swaps came too fast.
    bool tooFast(std::uint64_t now, double expectedHz) {
        if (start_ == 0) {
            start_ = now;
            swaps_ = 0;
            return false;
        }
        ++swaps_;
        if (now - start_ < 250'000'000) return false;
        const double hz = static_cast<double>(swaps_) * 1e9 / static_cast<double>(now - start_);
        start_ = now;
        swaps_ = 0;
        return hz > expectedHz * 1.15;
    }

private:
    std::uint64_t start_ = 0;
    unsigned swaps_ = 0;
};

struct PresentTiming {
    std::uint64_t swaps = 0;
    std::uint64_t estimatedMisses = 0;
    std::uint64_t repeatedFrames = 0;
    std::uint64_t maxIntervalNs = 0;
    std::uint64_t durationNs = 0;
};

// Samples swap-completion times. A long interval can estimate a missed refresh; the OS and
// driver own the actual scanout. Intentional repeats from pause or speed controls are excluded
// by the caller. Repeats requested by the core are tracked separately.
class PresentMeter {
public:
    void reset() {
        start_ = last_ = 0;
        timing_ = {};
    }

    std::optional<PresentTiming> sample(std::uint64_t now, double expectedHz, bool newFrame) {
        if (last_ == 0) {
            start_ = last_ = now;
            return std::nullopt;
        }
        const auto interval = now - last_;
        last_ = now;
        ++timing_.swaps;
        if (!newFrame) ++timing_.repeatedFrames;
        if (interval > timing_.maxIntervalNs) timing_.maxIntervalNs = interval;
        const auto refreshes = std::llround(static_cast<double>(interval) * expectedHz / 1e9);
        if (refreshes > 1) timing_.estimatedMisses += static_cast<std::uint64_t>(refreshes - 1);
        if (now - start_ < 60'000'000'000) return std::nullopt;

        timing_.durationNs = now - start_;
        const auto result = timing_;
        timing_ = {};
        start_ = now;
        return result;
    }

private:
    std::uint64_t start_ = 0;
    std::uint64_t last_ = 0;
    PresentTiming timing_;
};

} // namespace retroz
