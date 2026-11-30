#include "gui/Background.h"
#include "gui/Palette.h"

#include <doctest.h>

namespace gui = retroz::gui;

// Expected values are worked out by hand from GUISetPal16 in ZSNES 1.51's gui.asm, with the
// default GUI colors (background 15/10/31, title 0/10/31, window 8/8/25).

TEST_CASE("background ramp is grey tinted by the background color") {
    const auto pal = gui::buildPalette565({});
    CHECK(pal[0] == 0x0000);
    CHECK(pal[1] == 0x4170);  // (1+15)/2, 1+10, (1+31)/2
    CHECK(pal[31] == 0xBD3F); // (31+15)/2, 31+10, (31+31)/2
}

TEST_CASE("grey scale 32..63 keeps ZSNES's overflow quirk") {
    const auto pal = gui::buildPalette565({});
    // 2*32 = 64 doesn't fit the 6-bit fields: red's top bit is lost and the low red and
    // green bits get set.
    CHECK(pal[32] == 0x0820);
    CHECK(pal[63] == 0xFFFF);
}

TEST_CASE("title gradient and window colors") {
    const auto pal = gui::buildPalette565({});
    CHECK(pal[64] == 0x025F);  // 0, 10+8, 31+32
    CHECK(pal[71] == 0x0171);  // seven steps darker
    CHECK(pal[152] == 0x4219); // 2 * window color
    CHECK(pal[150] == 0x2115); // the front window's body
    CHECK(pal[148] == 0x0011);
}

TEST_CASE("orange pointer scale, shadows and accents") {
    const auto pal = gui::buildPalette565({});
    CHECK(pal[128] == 0xF840);
    CHECK(pal[147] == 0xFD0A);
    CHECK(pal[96] == 0x28EB);
    CHECK(pal[189] == 0x0000);
    CHECK(pal[220] == 0xBDFF);
    CHECK(pal[228] == 0xB5B9);
}

TEST_CASE("user colors change the derived ramps") {
    gui::GuiColors colors;
    colors.windowR = 0;
    colors.windowG = 20;
    colors.windowB = 0;
    const auto green = gui::buildPalette565(colors);
    CHECK(green[152] == (40u << 5));                   // 2 * (0, 20, 0)
    CHECK(green[1] == gui::buildPalette565({}).at(1)); // the background ramp is unaffected
}

TEST_CASE("RGB565 expands by bit replication") {
    CHECK(gui::rgb565ToXrgb8888(0x0000) == 0xFF000000u);
    CHECK(gui::rgb565ToXrgb8888(0xFFFF) == 0xFFFFFFFFu);
    CHECK(gui::rgb565ToXrgb8888(0xF800) == 0xFFFF0000u);
    CHECK(gui::rgb565ToXrgb8888(0x4170) == 0xFF422C84u);
}

TEST_CASE("the paused game becomes the 31-step background ramp") {
    CHECK(gui::backgroundIndex(0xFF000000u) == 1);
    // White sums to 93, halved to 46, which ZSNES's table maps to 30: the last entry (31) is
    // never reached.
    CHECK(gui::backgroundIndex(0xFFFFFFFFu) == 30);
    // r5 = 31, g5 = 0, b5 = 0: (31 + 0 + 0) / 2 = 15 -> table entry 15
    CHECK(gui::backgroundIndex(0xFFFF0000u) == 10);
}
