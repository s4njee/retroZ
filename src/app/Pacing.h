#pragma once

#include <cmath>

namespace retroz {

// Whether to pace emulation by the display's VSync: only when the display refreshes within 1%
// of the core's frame rate (e.g. a 60 Hz display for a 60.0988 Hz SNES). Dynamic audio rate
// control absorbs the small difference. Otherwise a timer paces frames and VSync is off.
inline bool shouldSyncToVsync(double displayHz, double coreFps) {
    if (displayHz <= 0.0 || coreFps <= 0.0) return false;
    return std::abs(displayHz - coreFps) / coreFps <= 0.01;
}

} // namespace retroz
