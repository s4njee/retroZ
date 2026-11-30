// ZSNES 1.51's speed control (vcache.asm cachevideo): fast forward runs FFRatio+2 frames per
// drawn frame, slow down shows each frame SDRatio+2 times, and EMU SPEED (0..58, 29 = normal)
// does either. Fast forward beats slow down, which beats EMU SPEED.
#pragma once

#include "config/Settings.h"

#include <algorithm>

namespace retroz {

struct SpeedPlan {
    int framesPerDraw = 1; // frames emulated for each frame shown
    int drawsPerFrame = 1; // frames shown for each frame emulated (slow motion)

    bool normal() const { return framesPerDraw == 1 && drawsPerFrame == 1; }
    double factor() const { return static_cast<double>(framesPerDraw) / drawsPerFrame; }
};

inline SpeedPlan speedPlan(const config::Settings::Speed& s, bool fastForward, bool slowDown) {
    SpeedPlan plan;
    if (fastForward) {
        plan.framesPerDraw = std::clamp(s.ffRatio, 0, 28) + 2; // .fastfor: 2x-30x
    } else if (slowDown) {
        plan.drawsPerFrame = std::clamp(s.sdRatio, 0, 28) + 2; // .slowdwn: /2-/30
    } else if (s.emuSpeed >= 30) {
        plan.framesPerDraw = std::min(s.emuSpeed, 58) - 28; // skip 1-29 frames: 2x-30x
    } else {
        plan.drawsPerFrame = 30 - std::max(s.emuSpeed, 0); // SloMo 29-0: /30-1x
    }
    return plan;
}

// How many frames to emulate for each frame shown: framesPerDraw at a time, or one frame
// every drawsPerFrame frames.
class FrameStepper {
public:
    int next(const SpeedPlan& plan) {
        if (plan.drawsPerFrame <= 1) {
            shown_ = 0;
            return plan.framesPerDraw;
        }
        if (shown_ == 0) {
            shown_ = plan.drawsPerFrame - 1;
            return 1;
        }
        --shown_;
        return 0;
    }
    void reset() { shown_ = 0; }

private:
    int shown_ = 0;
};

} // namespace retroz
