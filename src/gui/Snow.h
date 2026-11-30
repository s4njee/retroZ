// Port of ZSNES 1.51's GUI snow (DrawSnow / ProcessSnowVelocity in src/gui/gui.asm).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Canvas.h"

#include <array>
#include <cstdint>

namespace retroz::gui {

// ZSNES's snow: 200 flakes with fixed starting positions and velocities from tables in the
// source. Flakes start falling one by one -- the first after 30 seconds in the GUI, then one
// every half second -- and the state persists between GUI visits, as in ZSNES. Some flakes are
// visible (but still) before they start moving; that is ZSNES's behaviour too.
//
// Time advances in ZSNES GUI ticks of 1/36 s. On 25 December a Santa sleigh crosses the sky
// once every flake is falling.
class Snow {
public:
    Snow();

    void draw(Canvas& canvas) const;
    void tick(); // one 1/36 s step

    void setChristmas(bool on) { christmas_ = on; }
    unsigned fallingFlakes() const { return numSnow_; }

private:
    std::array<std::uint16_t, 800> data_{};   // per flake: x, y in 8.8 fixed point
    std::array<std::uint8_t, 800> velDist_{}; // per flake: x speed/flags, y speed
    unsigned numSnow_ = 0;
    unsigned snowTimer_ = 36 * 30;
    int santaPos_ = 272;
    unsigned santaNextTicks_ = 36 * 15;
    bool christmas_ = false;
};

} // namespace retroz::gui
