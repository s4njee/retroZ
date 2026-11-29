#include "video/Viewport.h"

#include <doctest.h>

using retroz::video::computeViewport;
using retroz::video::Rect;
using retroz::video::ScaleMode;

TEST_CASE("aspect fit fills an exactly matching window") {
    CHECK(computeViewport(1024, 768, 256, 224, 4.0 / 3.0, ScaleMode::AspectFit) ==
          Rect{0, 0, 1024, 768});
}

TEST_CASE("aspect fit pillarboxes a wide window") {
    // 4:3 in 1920x1080 -> 1440x1080 centered.
    CHECK(computeViewport(1920, 1080, 256, 224, 4.0 / 3.0, ScaleMode::AspectFit) ==
          Rect{240, 0, 1440, 1080});
}

TEST_CASE("aspect fit letterboxes a tall window") {
    // 4:3 in 800x1000 -> 800x600 centered vertically.
    CHECK(computeViewport(800, 1000, 256, 224, 4.0 / 3.0, ScaleMode::AspectFit) ==
          Rect{0, 200, 800, 600});
}

TEST_CASE("aspect <= 0 falls back to the pixel aspect of the content") {
    // 256x224 = 8:7; in 768x672 that's an exact 3x fit.
    CHECK(computeViewport(768, 672, 256, 224, 0.0, ScaleMode::AspectFit) == Rect{0, 0, 768, 672});
}

TEST_CASE("integer scaling picks the largest whole multiple that fits") {
    // 224 * 4 = 896 fits in 1080; width = 896 * 4/3 = 1195.
    const Rect r = computeViewport(1920, 1080, 256, 224, 4.0 / 3.0, ScaleMode::Integer);
    CHECK(r.height == 896);
    CHECK(r.width == 1195);
    CHECK(r.x == (1920 - 1195) / 2);
    CHECK(r.y == (1080 - 896) / 2);
}

TEST_CASE("integer scaling steps down when the width would not fit") {
    // Height allows 4x (896), but 896 * 4/3 = 1195 > 1000, so use 3x (672 -> 896 wide).
    const Rect r = computeViewport(1000, 1000, 256, 224, 4.0 / 3.0, ScaleMode::Integer);
    CHECK(r.height == 672);
    CHECK(r.width == 896);
}

TEST_CASE("integer scaling falls back to aspect fit below 1x") {
    const Rect r = computeViewport(200, 150, 256, 224, 4.0 / 3.0, ScaleMode::Integer);
    CHECK(r == Rect{0, 0, 200, 150});
}

TEST_CASE("stretch fills the window") {
    CHECK(computeViewport(1920, 1080, 256, 224, 4.0 / 3.0, ScaleMode::Stretch) ==
          Rect{0, 0, 1920, 1080});
}

TEST_CASE("degenerate sizes don't divide by zero") {
    CHECK(computeViewport(0, 0, 256, 224, 4.0 / 3.0, ScaleMode::AspectFit).width == 0);
    CHECK(computeViewport(640, 480, 0, 0, 4.0 / 3.0, ScaleMode::AspectFit) == Rect{0, 0, 640, 480});
}
