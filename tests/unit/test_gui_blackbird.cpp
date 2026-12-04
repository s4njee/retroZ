// The Blackbird theme (docs/themes-plan.md, E11.4): its label case, its colors' contrast, its
// options in GUI OPTIONS, and golden images of it at the design scale (2 device pixels a GUI
// unit) and at 1080p fullscreen's fractional scale.
#include "Golden.h"
#include "GuiTestHost.h"
#include "gui/DisplayList.h"
#include "gui/LabelCase.h"
#include "gui/Themes.h"
#include "gui/themes/BlackbirdTheme.h"
#include "gui/themes/BlackbirdTokens.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

namespace gui = retroz::gui;
namespace bb = retroz::gui::blackbird;
using gui::GuiKey;
using gui::WindowId;
using retroz::config::GuiTheme;
using retroz::config::ThemeAccent;
using retroz::config::ThemeMode;
using retroz::test::GuiHarness;
using retroz::video::Frame;

namespace {

// --- Colors -------------------------------------------------------------------------------------

double channel(gui::Argb c, unsigned shift) {
    const double s = static_cast<double>((c >> shift) & 0xFFu) / 255.0;
    return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
}

double luminance(gui::Argb c) {
    return 0.2126 * channel(c, 16) + 0.7152 * channel(c, 8) + 0.0722 * channel(c, 0);
}

// `over` with its alpha, composited on an opaque `under`.
gui::Argb over(gui::Argb top, gui::Argb under) {
    const unsigned a = top >> 24u;
    gui::Argb out = 0xFF000000u;
    for (unsigned shift : {16u, 8u, 0u}) {
        const unsigned t = (top >> shift) & 0xFFu;
        const unsigned u = (under >> shift) & 0xFFu;
        out |= ((t * a + u * (255 - a) + 127) / 255) << shift;
    }
    return out;
}

double contrast(gui::Argb a, gui::Argb b) {
    const double la = luminance(a);
    const double lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// --- Rendering ----------------------------------------------------------------------------------

// A stand-in for a paused game, as in the ZSNES goldens.
Frame fakeGame() {
    Frame f;
    f.width = 256;
    f.height = 224;
    for (unsigned y = 0; y < 224; ++y) {
        for (unsigned x = 0; x < 256; ++x) {
            const unsigned r = (x * 255u) / 255u;
            const unsigned g = (y * 255u) / 223u;
            const unsigned b = ((x + y) * 2u) % 256u;
            f.pixels.push_back(0xFF000000u | r << 16u | g << 8u | b);
        }
    }
    return f;
}

// What the player sees: the 256x224 backdrop scaled up, with the chrome over it.
Frame composite(const gui::Gui& g) {
    const Frame& back = g.frame();
    const Frame& chrome = g.chrome();
    Frame out;
    out.width = chrome.width;
    out.height = chrome.height;
    out.pixels.resize(chrome.pixels.size());
    for (unsigned y = 0; y < chrome.height; ++y) {
        for (unsigned x = 0; x < chrome.width; ++x) {
            const unsigned bx = x * back.width / chrome.width;
            const unsigned by = y * back.height / chrome.height;
            const std::size_t i = static_cast<std::size_t>(y) * chrome.width + x;
            out.pixels[i] = over(chrome.pixels[i], back.pixels[by * back.width + bx]);
        }
    }
    return out;
}

struct Blackbird {
    GuiHarness h;
    explicit Blackbird(ThemeMode mode = ThemeMode::Dark, ThemeAccent accent = ThemeAccent::Amber) {
        h.settings.gui.theme = GuiTheme::Blackbird;
        h.settings.gui.blackbirdMode = mode;
        h.settings.gui.blackbirdAccent = accent;
        h.g.themeChanged();
        h.g.setChromeSize(512, 448);
    }
    Frame render() {
        h.g.render();
        return composite(h.g);
    }
};

std::vector<std::string> recordedTexts(gui::Gui& g) {
    gui::DisplayList list;
    g.setTheme(std::make_unique<gui::RecordingTheme>(list));
    g.render();
    std::vector<std::string> texts;
    for (const auto& op : list.ops) {
        if (const auto* t = std::get_if<gui::ops::Text>(&op)) texts.push_back(t->text);
        if (const auto* c = std::get_if<gui::ops::Check>(&op)) texts.push_back(c->label);
    }
    return texts;
}

bool contains(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

} // namespace

// --- Label case ---------------------------------------------------------------------------------

TEST_CASE("labels become sentence case, keeping acronyms, names and shortcut positions") {
    CHECK(gui::sentenceCase("SAVE STATE") == "Save state");
    CHECK(gui::sentenceCase("GUI OPTS") == "GUI opts");
    CHECK(gui::sentenceCase("SWAP L/R MBUTTONS") == "Swap L/R mbuttons");
    CHECK(gui::sentenceCase("CTRL GUI W/GPAD1") == "Ctrl GUI W/GPAD1");
    CHECK(gui::sentenceCase("RUN  [ESC]") == "Run  [Esc]");
    CHECK(gui::sentenceCase("LOAD ROM") == "Load ROM");
    CHECK(gui::sentenceCase("ABOUT RETROZ") == "About retroZ");
    CHECK(gui::sentenceCase("RETROZ ROCKS") == "retroZ rocks");
    CHECK(gui::sentenceCase("CHEAT SEARCH ISN'T AVAILABLE. TRY AGAIN.") ==
          "Cheat search isn't available. Try again.");
    CHECK(gui::sentenceCase("VERSION 2.5 IS OUT") == "Version 2.5 is out");
    CHECK(gui::sentenceCase("(ESC TO SKIP)") == "(Esc to skip)");
    CHECK(gui::sentenceCase("OR BUTTON TO USE", true) == "or button to use");
    // Words that already have lower case are someone's own spelling.
    CHECK(gui::sentenceCase("for D-Pad Up") == "For D-Pad Up");
    CHECK(gui::sentenceCase("for D-Pad Up", true) == "for D-Pad Up");
    // Only ASCII letters change, so every character keeps its index.
    const std::string label = "FREEZE DATA: ON";
    CHECK(gui::sentenceCase(label).size() == label.size());
    CHECK(gui::sentenceCase("WIN32") == "Win32");
    CHECK(gui::sentenceCase("FORCE HIROM") == "Force HiROM");
    CHECK(gui::isAcronym("BIOS"));
    CHECK_FALSE(gui::isAcronym("BIOSES"));
}

// --- Tokens -------------------------------------------------------------------------------------

TEST_CASE("Blackbird's text reads at 4.5:1 or better on every surface it's drawn on") {
    for (const bool dark : {true, false}) {
        CAPTURE(dark);
        const bb::Colors& c = dark ? bb::kDark : bb::kLight;
        // Where text appears: windows, title bars, wells, controls, menus and toasts. Floating
        // surfaces are composited over the window they float on.
        const std::vector<std::pair<std::string, gui::Argb>> surfaces{
            {"bg-app", c.bgApp},
            {"bg-chrome", c.bgChrome},
            {"bg-panel", c.bgPanel},
            {"bg-control", c.bgControl},
            {"bg-control-active", c.bgControlActive},
            {"bg-popover", over(c.bgPopover, c.bgApp)},
            {"bg-toast", over(c.bgToast, c.bgApp)},
        };
        const std::vector<std::pair<std::string, gui::Argb>> inks{
            {"text-primary", c.textPrimary},
            {"text-body", c.textBody},
            {"text-secondary", c.textSecondary},
            {"text-muted", c.textMuted},
            {"text-dim", c.textDim},
        };
        for (const auto& [surfaceName, surface] : surfaces) {
            for (const auto& [inkName, ink] : inks) {
                CAPTURE(surfaceName);
                CAPTURE(inkName);
                CHECK(contrast(ink, surface) >= 4.5);
            }
        }
        // The error ink, and every accent's ink and the marks on its fill. The ink reads as text
        // on a window's body; elsewhere it's the focus ring, which needs 3:1 (WCAG's non-text
        // contrast).
        CHECK(contrast(c.statusError, c.bgApp) >= 4.5);
        for (const bb::Accent& a : dark ? bb::kDarkAccents : bb::kLightAccents) {
            CAPTURE(a.accent);
            CHECK(contrast(a.onAccent, a.accent) >= 4.5);
            CHECK(contrast(a.accentInk, c.bgApp) >= 4.5);
            for (const auto& [surfaceName, surface] : surfaces) {
                CAPTURE(surfaceName);
                CHECK(contrast(a.accentInk, surface) >= 3.0);
            }
            // A selected row's text on its tint.
            CHECK(contrast(c.textBody, over(a.accentTintStrong, c.bgPanel)) >= 4.5);
        }
    }
}

// --- Choosing Blackbird's options ---------------------------------------------------------------

TEST_CASE("GUI OPTIONS: Blackbird's MODE and ACCENT replace the color sliders") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::GuiOptions);
    auto texts = recordedTexts(h.g);
    CHECK(contains(texts, "COLOR:"));
    CHECK_FALSE(contains(texts, "MODE:"));

    h.settings.gui.theme = GuiTheme::Blackbird;
    texts = recordedTexts(h.g);
    CHECK_FALSE(contains(texts, "COLOR:"));
    CHECK(contains(texts, "MODE:"));
    CHECK(contains(texts, "ACCENT:"));
    for (const char* choice : {"DARK", "LIGHT", "SYSTEM", "AMBER", "RED", "BLUE", "GREEN"}) {
        CHECK(contains(texts, choice));
    }

    // Choosing applies at once, and the sliders' rows don't change ZSNES's colors.
    h.g.themeChanged();
    const auto colors = h.settings.gui.colors;
    const auto [wx, wy] = h.g.windowPosition(WindowId::GuiOptions);
    const auto click = [&](int x, int y) {
        h.g.mouseMoved(wx + x, wy + y);
        h.g.mouseButton(true);
        h.g.mouseButton(false);
    };
    click(102, 112); // LIGHT
    CHECK(h.settings.gui.blackbirdMode == ThemeMode::Light);
    click(144, 126); // BLUE
    CHECK(h.settings.gui.blackbirdAccent == ThemeAccent::Blue);
    click(60, 136); // where ZSNES's G slider is
    CHECK(h.settings.gui.colors == colors);
    CHECK(h.g.highResolution());
}

TEST_CASE("Blackbird's system mode follows the OS's appearance") {
    CHECK(gui::blackbirdDark(ThemeMode::Dark, false));
    CHECK_FALSE(gui::blackbirdDark(ThemeMode::Light, true));
    CHECK(gui::blackbirdDark(ThemeMode::System, true));
    CHECK_FALSE(gui::blackbirdDark(ThemeMode::System, false));

    Blackbird b(ThemeMode::System);
    b.h.g.open(nullptr, false);
    const Frame darkFrame = b.render();
    b.h.host.dark = false;
    b.h.g.systemAppearanceChanged();
    const Frame lightFrame = b.render();
    CHECK(darkFrame.pixels != lightFrame.pixels);
    // Without a game the backdrop is bg-canvas.
    CHECK(b.h.g.frame().pixels[0] == bb::kLight.bgCanvas);
    // A fixed mode ignores the OS.
    b.h.settings.gui.blackbirdMode = ThemeMode::Dark;
    b.h.g.themeChanged();
    b.h.host.dark = true;
    b.h.g.systemAppearanceChanged();
    CHECK(b.h.g.frame().pixels[0] == bb::kLight.bgCanvas); // not redrawn yet
    b.render();
    CHECK(b.h.g.frame().pixels[0] == bb::kDark.bgCanvas);
}

TEST_CASE("Blackbird draws every window, in both modes and at a fractional scale") {
    for (const ThemeMode mode : {ThemeMode::Dark, ThemeMode::Light}) {
        Blackbird b(mode);
        const Frame game = fakeGame();
        b.h.g.open(&game, true);
        b.h.g.setChromeSize(1234, 1080);
        for (int i = 1; i < static_cast<int>(gui::kWindowCount); ++i) {
            const auto id = static_cast<WindowId>(i);
            CAPTURE(i);
            b.h.g.openWindow(id);
            if (!b.h.g.isOpen(id)) continue;
            b.h.g.render();
            CHECK(b.h.g.takeChromeChanged());
            // The window's body is opaque bg-app somewhere in it.
            const auto [wx, wy] = b.h.g.windowPosition(id);
            const float unit = 1234.0f / 256.0f;
            const auto px = static_cast<unsigned>(std::lround((static_cast<float>(wx) + 3) * unit));
            const auto py =
                static_cast<unsigned>(std::lround((static_cast<float>(wy) + 12) * unit));
            const Frame& chrome = b.h.g.chrome();
            CHECK((chrome.pixels[static_cast<std::size_t>(py) * chrome.width + px] >> 24u) ==
                  0xFFu);
            b.h.g.closeWindow(id);
        }
    }
}

// The chrome is only redrawn when something changes; the same guard as the raster's busy frame.
TEST_CASE("Blackbird redraws a busy GUI within half a frame at 1080p") {
    Blackbird b;
    const Frame game = fakeGame();
    b.h.g.open(&game, true);
    b.h.g.setChromeSize(1234, 1080);
    b.h.g.openWindow(WindowId::Video);
    b.h.g.openWindow(WindowId::GuiOptions); // in front, with its shadow over VIDEO
    b.h.g.showMessage("CONFIGURATION FILES SAVED.");
    b.h.g.render(); // fills the glyph cache
    std::vector<double> ms;
    for (int i = 0; i < 15; ++i) {
        b.h.g.setChromeSize(1234, 1080 - (i % 2)); // a resize forces a full redraw
        const auto start = std::chrono::steady_clock::now();
        b.h.g.render();
        ms.push_back(
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count());
    }
    std::ranges::sort(ms);
    MESSAGE("Blackbird 1080p redraw: ", ms[ms.size() / 2], " ms (median)");
#ifdef NDEBUG
    CHECK(ms[ms.size() / 2] < 8.0);
#endif
}

// --- Golden images ------------------------------------------------------------------------------

TEST_CASE("golden: Blackbird GUI OPTIONS, dark and light") {
    for (const ThemeMode mode : {ThemeMode::Dark, ThemeMode::Light}) {
        Blackbird b(mode);
        b.h.g.open(nullptr, false);
        b.h.g.openWindow(WindowId::GuiOptions);
        retroz::test::checkGolden(mode == ThemeMode::Dark ? "themes/blackbird_dark_gui_options"
                                                          : "themes/blackbird_light_gui_options",
                                  b.render());
    }
}

TEST_CASE("golden: Blackbird menu over a paused game, with a disabled item") {
    Blackbird b;
    const Frame game = fakeGame();
    b.h.g.open(&game, true);
    b.h.g.key(GuiKey::Down); // GAME
    b.h.g.key(GuiKey::Down);
    retroz::test::checkGolden("themes/blackbird_dark_menu_game", b.render());

    Blackbird light(ThemeMode::Light, ThemeAccent::Green);
    light.h.g.open(nullptr, false); // no game: GAME's game items are disabled
    light.h.g.key(GuiKey::Down);
    retroz::test::checkGolden("themes/blackbird_light_menu_game", light.render());
}

TEST_CASE("golden: Blackbird VIDEO and INPUT, with tabs, lists and a key prompt") {
    Blackbird b;
    const Frame game = fakeGame();
    b.h.g.open(&game, true);
    b.h.g.openWindow(WindowId::Video);
    retroz::test::checkGolden("themes/blackbird_dark_video", b.render());
    b.h.g.closeWindow(WindowId::Video);

    b.h.g.openWindow(WindowId::Input);
    const auto [wx, wy] = b.h.g.windowPosition(WindowId::Input);
    b.h.g.mouseMoved(wx + 50, wy + 104); // the UP box
    b.h.g.mouseButton(true);
    b.h.g.mouseButton(false);
    REQUIRE(b.h.g.waitingForBinding());
    retroz::test::checkGolden("themes/blackbird_dark_prompt", b.render());
}

TEST_CASE("golden: Blackbird RESET with its keyboard choice, and a message") {
    Blackbird b(ThemeMode::Light);
    const Frame game = fakeGame();
    b.h.g.open(&game, true);
    b.h.g.openWindow(WindowId::Reset);
    b.h.g.showMessage("CONFIGURATION FILES SAVED.");
    retroz::test::checkGolden("themes/blackbird_light_reset_message", b.render());
}

TEST_CASE("golden: Blackbird at 1080p fullscreen's fractional scale") {
    Blackbird b;
    b.h.g.open(nullptr, false);
    b.h.g.openWindow(WindowId::GuiOptions);
    b.h.g.setChromeSize(1234, 1080); // 4.82 device pixels a unit
    retroz::test::checkGolden("themes/blackbird_dark_gui_options_1080p", b.render());
}
