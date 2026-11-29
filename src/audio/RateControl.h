#pragma once

#include <algorithm>

namespace retroz::audio {

// Dynamic rate control: nudges the resampling ratio so the audio queue hovers around its
// target. A fuller-than-target queue plays very slightly faster, an emptier one slightly slower.
// At +-0.5% the pitch change is inaudible, but it absorbs the mismatch between the core's
// refresh rate (e.g. 60.0988 Hz for SNES) and the display's (usually 60 Hz) without
// underruns or growing latency.
struct RateControl {
    double maxDeviation = 0.005;

    // Returns the playback speed ratio (1.0 = nominal).
    double ratio(double queuedSeconds, double targetSeconds) const {
        if (targetSeconds <= 0.0) return 1.0;
        const double error = std::clamp((queuedSeconds - targetSeconds) / targetSeconds, -1.0, 1.0);
        return 1.0 + maxDeviation * error;
    }
};

} // namespace retroz::audio
