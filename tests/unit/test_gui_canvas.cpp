#include "gui/Background.h"
#include "gui/Canvas.h"
#include "gui/Snow.h"

#include <doctest.h>

#include <array>

namespace gui = retroz::gui;

TEST_CASE("canvas addressing follows ZSNES's vidbuffer") {
    CHECK(gui::Canvas::offset(0, 0) == 16);
    CHECK(gui::Canvas::offset(10, 2) == 2 * 288 + 10 + 16);
}

TEST_CASE("out-of-buffer writes are dropped") {
    gui::Canvas c;
    c.set(-1, 5);
    c.set(288L * 256, 5);
    c.box(-100, -100, -90, -90, 7); // entirely before the buffer
    CHECK(c.get(-1) == 0);
    CHECK(c.get(0) == 0);
}

TEST_CASE("hline clips to the visible area") {
    gui::Canvas c;
    c.hline(-5, 3, 10, 9);
    CHECK(c.at(0, 10) == 9);
    CHECK(c.at(3, 10) == 9);
    CHECK(c.at(4, 10) == 0);
    c.hline(250, 400, 11, 8);
    CHECK(c.at(255, 11) == 8);
    CHECK(c.get(gui::Canvas::offset(256, 11)) == 0);
    c.hline(0, 10, 224, 7); // below the GUI
    CHECK(c.at(0, 224) == 0);
}

TEST_CASE("menu text has ZSNES's diagonal gradient") {
    gui::Canvas c;
    c.menuText(0, 0, "I", 63); // 'I' is 11111000 on its top row
    // color - row - column + 1, with row counting down from 5 and column from 6.
    CHECK(c.at(0, 0) == 63 - 5 - 6 + 1);
    CHECK(c.at(4, 0) == 63 - 5 - 2 + 1);
    CHECK(c.at(2, 4) == 63 - 1 - 4 + 1); // bottom row, third column
}

TEST_CASE("window text is flat and skips glyphs far off screen") {
    gui::Canvas c;
    c.windowText(0, 5, "I", 200);
    CHECK(c.at(0, 5) == 200);
    CHECK(c.at(4, 5) == 200);
    gui::Canvas d;
    d.windowText(-20, 5, "I", 200);
    for (std::uint8_t v : d.pixels()) CHECK(v == 0);
}

TEST_CASE("lowercase letters use the uppercase glyphs") {
    gui::Canvas upper;
    gui::Canvas lower;
    upper.windowText(0, 1, "ZSNES", 200);
    lower.windowText(0, 1, "zsnes", 200);
    CHECK(std::equal(upper.pixels().begin(), upper.pixels().end(), lower.pixels().begin()));
}

TEST_CASE("toGuiText keeps ASCII, maps halfwidth katakana and replaces the rest") {
    CHECK(gui::toGuiText("Super Mario World (U).sfc") == "Super Mario World (U).sfc");
    CHECK(gui::toGuiText("\xEF\xBD\xB1") == "\xB1"); // U+FF71 HALFWIDTH KATAKANA A
    CHECK(gui::toGuiText("caf\xC3\xA9") == "caf?");
    CHECK(gui::toGuiText("\xF0\x9F\x8E\xAE!") == "?!"); // emoji
    CHECK(gui::toGuiText("\xC3") == "?");               // truncated sequence
    CHECK(gui::toGuiText("\x80x") == "?x");             // stray continuation byte
}

TEST_CASE("icons treat 0 as transparent and shift colors in back windows") {
    std::array<std::uint8_t, 100> icon{};
    icon[0] = 180; // <= 189: +1 in back windows
    icon[1] = 200; // > 189: - colorAdd - 1
    gui::Canvas front;
    front.fill(5);
    front.icon(0, 1, icon, 0);
    CHECK(front.at(0, 1) == 180);
    CHECK(front.at(1, 1) == 199);
    CHECK(front.at(2, 1) == 5);
    gui::Canvas back;
    back.icon(0, 1, icon, 4);
    CHECK(back.at(0, 1) == 181);
    CHECK(back.at(1, 1) == 195);
}

TEST_CASE("shadow darkens the background and turns window colors into shadow colors") {
    gui::Canvas c;
    c.fill(10);
    c.set(gui::Canvas::offset(20, 20), 150); // a window pixel
    c.shadow(23, 23, 23, 23);                // looks at (20, 20)
    CHECK(c.at(20, 20) == 170);
    CHECK(c.at(23, 23) == 10);
    c.shadow(40, 40, 40, 40); // background 3 pixels up-left: darken this pixel
    CHECK(c.at(40, 40) == 106);
}

TEST_CASE("background without a game is ZSNES's index 1") {
    gui::Canvas c;
    gui::buildBackground(c, nullptr);
    CHECK(c.at(0, 1) == 1);
    CHECK(c.at(255, 224) == 1);
}

TEST_CASE("background samples the game onto rows 1..224") {
    retroz::video::Frame f;
    f.width = 512; // hi-res: every other pixel is sampled
    f.height = 224;
    f.pixels.assign(512 * 224, 0xFF000000u);
    f.pixels[0] = 0xFFFFFFFFu;
    f.pixels[1] = 0xFF000000u;
    gui::Canvas c;
    gui::buildBackground(c, &f);
    CHECK(c.at(0, 1) == 30); // white
    CHECK(c.at(0, 0) == 1);
    CHECK(c.at(1, 1) == 1);
}

TEST_CASE("snow starts after 30 seconds, then one flake every half second") {
    gui::Snow snow;
    for (int i = 0; i < 36 * 30 - 1; ++i) snow.tick();
    CHECK(snow.fallingFlakes() == 0);
    snow.tick();
    CHECK(snow.fallingFlakes() == 1);
    for (int i = 0; i < 18; ++i) snow.tick();
    CHECK(snow.fallingFlakes() == 2);
    for (int i = 0; i < 18 * 300; ++i) snow.tick();
    CHECK(snow.fallingFlakes() == 200);
}

TEST_CASE("snow is drawn in the snow colors only") {
    gui::Snow snow;
    for (int i = 0; i < 36 * 40; ++i) snow.tick();
    gui::Canvas c;
    snow.draw(c);
    int flakes = 0;
    for (std::uint8_t v : c.pixels()) {
        if (v == 0) continue;
        CHECK(v >= 228);
        CHECK(v <= 231);
        ++flakes;
    }
    CHECK(flakes > 0);
}
