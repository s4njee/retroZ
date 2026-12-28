// The high-resolution themes' rasterizer and fonts.
#include "gui/Font.h"
#include "gui/Raster.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <vector>

namespace gui = retroz::gui;
using retroz::video::Frame;

namespace {

Frame surface(unsigned w, unsigned h, gui::Argb fill = 0) {
    Frame f;
    f.width = w;
    f.height = h;
    f.pixels.assign(static_cast<std::size_t>(w) * h, fill);
    return f;
}

unsigned alpha(gui::Argb c) { return c >> 24u; }

} // namespace

TEST_CASE("Raster: whole-pixel rectangles are solid, fractional edges are partial") {
    Frame f = surface(10, 10);
    gui::Raster r(f);
    r.fillRect({2, 2, 3, 3}, 0xFF112233u);
    CHECK(f.at(2, 2) == 0xFF112233u);
    CHECK(f.at(4, 4) == 0xFF112233u);
    CHECK(f.at(5, 4) == 0u);
    CHECK(f.at(1, 2) == 0u);

    r.clear();
    r.fillRect({2.5f, 2, 3, 1}, 0xFFFFFFFFu);
    CHECK(alpha(f.at(2, 2)) == 128u);
    CHECK(alpha(f.at(3, 2)) == 255u);
    CHECK(alpha(f.at(5, 2)) == 128u);
}

TEST_CASE("Raster: blending straight alpha over an opaque surface") {
    Frame f = surface(1, 1, 0xFF000000u);
    gui::Raster r(f);
    r.blendPixel(0, 0, 0x80FFFFFFu);
    CHECK(f.at(0, 0) == 0xFF808080u);

    Frame clear = surface(1, 1, 0);
    gui::Raster rc(clear);
    rc.blendPixel(0, 0, 0x80FF0000u);
    CHECK(clear.at(0, 0) == 0x80FF0000u); // over nothing, the color keeps its own alpha
}

TEST_CASE("Raster: rounded corners and circles are antialiased and symmetric") {
    Frame f = surface(20, 20);
    gui::Raster r(f);
    r.fillRoundRect({0, 0, 20, 20}, 6, 0xFFFFFFFFu);
    CHECK(alpha(f.at(0, 0)) == 0u);     // the corner is cut away
    CHECK(alpha(f.at(10, 10)) == 255u); // the middle is solid
    CHECK(alpha(f.at(10, 0)) == 255u);  // a straight edge on whole pixels
    CHECK(f.at(1, 2) == f.at(18, 2));   // mirrored left to right
    CHECK(f.at(2, 1) == f.at(2, 18));   // and top to bottom
    CHECK(alpha(f.at(1, 2)) > 0u);
    CHECK(alpha(f.at(1, 2)) < 255u);

    r.clear();
    r.strokeRoundRect({0, 0, 20, 20}, 0, 1, 0xFFFFFFFFu);
    CHECK(alpha(f.at(0, 5)) == 255u);
    CHECK(alpha(f.at(1, 5)) == 0u); // a one-pixel border, hollow inside

    r.clear();
    r.fillCircle(10, 10, 5, 0xFFFFFFFFu);
    CHECK(alpha(f.at(10, 10)) == 255u);
    CHECK(alpha(f.at(1, 1)) == 0u);
}

TEST_CASE("Raster: clipping, lines, gradients and shadows") {
    Frame f = surface(10, 10);
    gui::Raster r(f);
    r.setClip(0, 0, 5, 10);
    r.fillRoundRect({6, 2, 3, 5}, 1, 0xFFFFFFFFu);
    CHECK(std::ranges::all_of(f.pixels, [](gui::Argb pixel) { return pixel == 0; }));
    r.hline(0, 9, 3, 0xFFFFFFFFu);
    CHECK(f.at(4, 3) == 0xFFFFFFFFu);
    CHECK(f.at(5, 3) == 0u);
    r.resetClip();

    r.clear();
    r.gradientRect({0, 0, 10, 3}, 0xFF000000u, 0xFFFFFFFFu, false);
    CHECK(f.at(0, 0) == 0xFF000000u);
    CHECK(f.at(9, 0) == 0xFFFFFFFFu);
    CHECK((f.at(4, 0) & 0xFFu) > 0u);

    r.clear();
    r.shadow({3, 3, 4, 4}, 0, 4, 0xFF000000u);
    CHECK(alpha(f.at(5, 5)) == 0u); // inside is left to what casts the shadow
    CHECK(alpha(f.at(2, 5)) > alpha(f.at(1, 5)));
    CHECK(alpha(f.at(1, 5)) > 0u); // the blur fades out past the rectangle
    CHECK(alpha(f.at(0, 5)) < alpha(f.at(1, 5)));
}

TEST_CASE("UTF-8 decoding") {
    CHECK(gui::decodeUtf8("caf\xC3\xA9") == U"café");
    CHECK(gui::decodeUtf8("\xEF\xBD\xB1") == U"ｱ");
    CHECK(gui::decodeUtf8("\xC3") == U"�");
    CHECK(gui::decodeUtf8("\x80x") == U"�x");
    CHECK(gui::encodeUtf8(U"café \U0001F3AE") == "caf\xC3\xA9 \xF0\x9F\x8E\xAE");
}

TEST_CASE("Font: the embedded Plex Sans loads, measures and draws") {
    for (auto face : {gui::FontFace::PlexSansRegular, gui::FontFace::PlexSansMedium,
                      gui::FontFace::PlexSansSemiBold}) {
        CHECK(gui::Font(gui::embeddedFont(face)).ok());
    }
    gui::Font font(gui::embeddedFont(gui::FontFace::PlexSansRegular));
    const auto m = font.metrics(12);
    CHECK(m.ascent > 8.0f);
    CHECK(m.descent > 1.0f);

    const float w = font.measure("Load game", 12);
    CHECK(w > 40.0f);
    CHECK(w < 70.0f);
    CHECK(font.measure("Load game", 24) == doctest::Approx(2 * w).epsilon(0.01));

    // Tabular digits all take the widest digit's width.
    CHECK(font.measure("1111", 12, true) == doctest::Approx(font.measure("0000", 12, true)));

    Frame f = surface(80, 20);
    gui::Raster r(f);
    const float end = font.draw(r, 2, 14, "Load game", 12, 0xFFFFFFFFu);
    CHECK(end == doctest::Approx(2 + w));
    // Unhinted 12 px stems are a little over a pixel wide, so few pixels are fully covered.
    const auto darkest = std::ranges::max(f.pixels, {}, [](gui::Argb c) { return alpha(c); });
    CHECK(alpha(darkest) >= 200u);

    // A character the font lacks is drawn as '?'.
    CHECK(font.measure("\xE3\x81\x82", 12) == doctest::Approx(font.measure("?", 12)));
}

TEST_CASE("Font: fitting shrinks a pixel, then cuts with an ellipsis") {
    gui::Font font(gui::embeddedFont(gui::FontFace::PlexSansRegular));
    const float w = font.measure("Super Metroid", 12);

    auto f = font.fit("Super Metroid", 12, w, 11);
    CHECK(f.text == "Super Metroid");
    CHECK_FALSE(f.shrunk);

    f = font.fit("Super Metroid", 12, font.measure("Super Metroid", 11), 11);
    CHECK(f.shrunk);
    CHECK_FALSE(f.cut);
    CHECK(f.size == 11.0f);

    f = font.fit("Super Metroid", 12, w / 2, 11);
    CHECK(f.cut);
    CHECK(f.width <= w / 2);
    CHECK(f.text.ends_with("\xE2\x80\xA6"));
    CHECK(f.text.starts_with("Supe"));
}

namespace {

// A busy GUI frame at 1080p fullscreen (the 256x224 GUI fitted to 1080 rows): three windows
// with borders and title bars (the front one casting a shadow), a menu bar, controls and sixty
// lines of text.
void busyFrame(gui::Raster& r, const gui::Font& font, float unit) {
    const auto u = [unit](float v) { return v * unit; };
    r.clear();
    r.gradientRect({0, 0, u(256), u(14)}, 0xFF1A1E22u, 0xFF15181Bu, true);
    for (int w = 0; w < 3; ++w) {
        const float x = u(5.0f + 3.0f * static_cast<float>(w));
        const float y = u(20.0f + 3.0f * static_cast<float>(w));
        const gui::RectF frame{x, y, u(240), u(190)};
        if (w == 2) r.shadow(frame, u(3), u(12), 0x80000000u);
        r.fillRoundRect(frame, u(3), 0xFF101214u);
        r.strokeRoundRect(frame, u(3), 1, 0xFF2E3237u);
        r.fillRect({x, y, u(240), u(10)}, 0xFF15181Bu);
        for (int i = 0; i < 6; ++i) {
            const float bx = x + u(8.0f + 38.0f * static_cast<float>(i));
            r.fillRoundRect({bx, y + u(170), u(32), u(12)}, u(1.5f), 0xFF1B1F23u);
            r.strokeRoundRect({bx, y + u(170), u(32), u(12)}, u(1.5f), 1, 0xFF2C3035u);
            r.fillCircle(bx + u(4), y + u(150), u(3), 0xFFF59E0Bu);
        }
    }
    for (int line = 0; line < 60; ++line) {
        const float y = u(30.0f + 2.9f * static_cast<float>(line));
        font.draw(r, u(10.0f + 70.0f * static_cast<float>(line % 3)), y, "Super Metroid (JU).sfc",
                  u(6), 0xFFD6D9DDu);
    }
}

} // namespace

// The chrome is only redrawn when something changes, so a redraw must fit well inside a frame.
// This machine-independent guard is half a 60 Hz frame; a desktop CPU takes about 2.3 ms.
TEST_CASE("a busy high-resolution GUI frame draws within half a frame at 1080p") {
    const unsigned height = 1080;
    const unsigned width = height * 256 / 224; // the GUI's 8:7 fitted to the screen
    Frame f = surface(width, height);
    gui::Raster r(f);
    gui::Font font(gui::embeddedFont(gui::FontFace::PlexSansRegular));
    const float unit = static_cast<float>(width) / 256.0f;
    busyFrame(r, font, unit); // fills the glyph cache

    std::vector<double> ms;
    for (int i = 0; i < 15; ++i) {
        const auto start = std::chrono::steady_clock::now();
        busyFrame(r, font, unit);
        ms.push_back(
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count());
    }
    std::ranges::sort(ms);
    MESSAGE("busy 1080p chrome frame: ", ms[ms.size() / 2], " ms (median)");
#ifdef NDEBUG
    CHECK(ms[ms.size() / 2] < 8.0);
#endif
}
