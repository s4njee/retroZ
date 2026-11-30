// Ports of ZSNES 1.51's GUI background effects other than snow (src/effects/burn.c, smoke.c,
// water.c). Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "config/Settings.h"
#include "gui/Canvas.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace retroz::gui {

// Like ZSNES, each effect advances once per drawn frame and works on the restored backdrop
// (rows 0..223 of the 288-wide buffer, margins included) before anything else is drawn.
// ZSNES used the C library's rand(); retroZ uses its own seeded generator so tests are
// repeatable.
class Effects {
public:
    explicit Effects(std::uint32_t seed = 1) : rng_(seed) {}

    void draw(Canvas& canvas, config::GuiEffect effect);

private:
    static constexpr int kW = 288; // SCRW / BUF_WIDTH
    static constexpr int kH = 224; // SCRH / BUF_HEIGHT

    int rand() { return static_cast<int>(rng_() & 0x7FFFFFFFu); }

    void drawBurn(Canvas& canvas);
    void drawSmoke(Canvas& canvas);
    void smokeBottomLine();
    void drawWater(Canvas& canvas, bool waterA);
    void sineBlob(int x, int y, int radius, int height, int page);

    std::minstd_rand rng_;

    // burn.c
    bool burnStarted_ = false;
    int moreFire_ = 1;
    std::array<std::uint8_t, kW> flames_{};
    std::vector<std::uint8_t> burn_;

    // smoke.c
    bool smokeStarted_ = false;
    std::array<int, 80> hotspots_{};
    std::array<std::uint8_t, kW> smokeLine_{};
    std::vector<std::uint8_t> smoke_;

    // water.c
    std::array<std::vector<int>, 2> height_;
    std::vector<std::uint8_t> waterScreen_;
    int ox_ = 80, oy_ = 60;
    int xang_ = 0, yang_ = 0;
    int page_ = 0;
};

} // namespace retroz::gui
