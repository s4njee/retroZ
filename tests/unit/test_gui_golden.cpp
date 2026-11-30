// Golden-image tests: each scene is rendered offscreen and compared pixel for pixel with a PNG
// in tests/golden/. Set RETROZ_UPDATE_GOLDEN=1 to (re)write the PNGs after an intended change,
// then review them. On a mismatch the actual image is written next to the build for
// inspection.
//
// These images are retroZ's own renders of its ZSNES port: they catch regressions. Matching
// them against screenshots of real ZSNES 1.51 is a separate step (docs/zsnes-reference/).
#include "GuiTestHost.h"
#include "TestUtil.h"
#include "gui/Gui.h"
#include "gui/Window.h"
#include "util/Png.h"
#include "zsnes/ZsnesData.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
namespace gui = retroz::gui;
using gui::GuiKey;
using gui::WindowId;
using retroz::video::Frame;

namespace {

using retroz::test::GuiHarness;

// A stand-in for a paused game: soft diagonal bands of color, so the greyscale conversion
// shows up across the whole ramp.
Frame fakeGame() {
    Frame f;
    f.width = 256;
    f.height = 224;
    for (unsigned y = 0; y < 224; ++y) {
        for (unsigned x = 0; x < 256; ++x) {
            const unsigned r = (x * 255u) / 255u;
            const unsigned g = (y * 255u) / 223u;
            const unsigned b = ((x + y) * 2u) % 256u;
            f.pixels.push_back(0xFF000000u | r << 16 | g << 8 | b);
        }
    }
    return f;
}

Frame toFrame(const gui::Canvas& canvas, const gui::GuiColors& colors = {}) {
    const auto palette = gui::toXrgb8888(gui::buildPalette565(colors));
    Frame f;
    f.width = gui::kGuiWidth;
    f.height = gui::kGuiHeight;
    for (int y = 0; y < gui::kGuiHeight; ++y) {
        for (int x = 0; x < gui::kGuiWidth; ++x) {
            f.pixels.push_back(palette[canvas.at(x, y + gui::kFirstVisibleRow)]);
        }
    }
    return f;
}

void checkGolden(const std::string& name, const Frame& actual) {
    const fs::path golden = fs::path(RETROZ_GOLDEN_DIR) / (name + ".png");
    const char* update = SDL_getenv("RETROZ_UPDATE_GOLDEN"); // MSVC deprecates std::getenv
    if (update && std::string(update) == "1") {
        REQUIRE(retroz::png::write(golden, actual).empty());
        MESSAGE("updated " << golden.string());
        return;
    }
    std::string error;
    const auto expected = retroz::png::read(golden, &error);
    REQUIRE_MESSAGE(expected, "missing golden " << golden.string() << ": " << error
                                                << " (run with RETROZ_UPDATE_GOLDEN=1)");
    REQUIRE(expected->width == actual.width);
    REQUIRE(expected->height == actual.height);
    std::size_t diffs = 0;
    std::size_t first = 0;
    for (std::size_t i = 0; i < actual.pixels.size(); ++i) {
        if (actual.pixels[i] != expected->pixels[i]) {
            if (diffs == 0) first = i;
            ++diffs;
        }
    }
    if (diffs != 0) {
        const fs::path out = fs::path(RETROZ_GOLDEN_OUT) / (name + ".png");
        retroz::png::write(out, actual);
        FAIL_CHECK(name << ": " << diffs << " pixels differ, first at (" << first % actual.width
                        << ", " << first / actual.width << "); actual written to " << out.string());
    }
}

void render(gui::Gui& g, const std::string& name) {
    g.render();
    checkGolden(name, g.frame());
}

} // namespace

TEST_CASE("golden: GUI without a game") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.mouseMoved(150, 120);
    render(g, "gui_no_game");
}

TEST_CASE("golden: GUI over a paused game, each menu") {
    GuiHarness h;
    auto& g = h.g;
    const Frame game = fakeGame();
    g.open(&game, true);
    g.mouseMoved(240, 200);
    g.key(GuiKey::Down);
    render(g, "gui_menu_game");
    g.key(GuiKey::Character, 'r');
    render(g, "gui_menu_recent");
    g.key(GuiKey::Character, 'c');
    g.key(GuiKey::Character, 's');
    render(g, "gui_menu_config");
    g.key(GuiKey::Character, 'h');
    render(g, "gui_menu_cheat");
    g.key(GuiKey::Character, 'n');
    render(g, "gui_menu_netplay");
    g.key(GuiKey::Character, 'm');
    g.key(GuiKey::Up);
    render(g, "gui_menu_misc");
}

TEST_CASE("golden: menu bar in the Windows layout with a pressed button") {
    GuiHarness h(gui::WindowButtons::Windows);
    auto& g = h.g;
    g.open(nullptr, false);
    g.key(GuiKey::Character, 'x');
    g.mouseMoved(237, 11);
    g.mouseButton(true);
    render(g, "gui_bar_windows");
}

TEST_CASE("golden: reset dialog, front and behind another window") {
    GuiHarness h;
    auto& g = h.g;
    const Frame game = fakeGame();
    g.open(&game, true);
    g.openWindow(WindowId::Reset);
    g.mouseMoved(60, 120);
    render(g, "gui_reset");

    const auto geo = gui::defaultWindowGeometry(WindowId::Reset);
    g.mouseMoved(geo.x + 30, geo.y + 35);
    g.mouseButton(true); // YES held down
    render(g, "gui_reset_pressed");
    g.mouseMoved(geo.x + 80, geo.y + 20); // off the button: it pops back up
    g.mouseButton(false);

    // GUI OPTIONS in front, dragged down by its title bar so the dialog's top shows.
    g.openWindow(WindowId::GuiOptions);
    g.mouseMoved(100, 25);
    g.mouseButton(true);
    g.mouseMoved(100, 25 + 62);
    g.mouseButton(false);
    render(g, "gui_reset_behind");
}

TEST_CASE("golden: snow after a minute") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.key(GuiKey::Character, 'x');
    g.mouseMoved(128, 112);
    g.advanceTicks(36 * 60);
    render(g, "gui_snow");
}

TEST_CASE("golden: message line") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.showMessage("CONFIGURATION FILES SAVED.");
    g.mouseMoved(128, 112);
    render(g, "gui_message");
}

TEST_CASE("golden: custom GUI colors") {
    retroz::config::Settings settings;
    auto& colors = settings.gui.colors;
    colors.backgroundR = 0;
    colors.backgroundG = 20;
    colors.backgroundB = 5;
    colors.windowR = 25;
    colors.windowG = 5;
    colors.windowB = 5;
    colors.titleR = 31;
    colors.titleG = 20;
    colors.titleB = 0;
    GuiHarness h(gui::WindowButtons::Sdl, settings);
    auto& g = h.g;
    const Frame game = fakeGame();
    g.open(&game, true);
    g.openWindow(WindowId::Reset);
    g.mouseMoved(20, 200);
    render(g, "gui_custom_colors");
}

namespace {

// Every widget M3's windows are built from, in a window at the given depth.
gui::Canvas widgetSheet(int depth) {
    gui::Canvas c;
    c.fill(1);
    const gui::WindowStyle style = gui::drawWindowFrame(c, 5, 20, 245, 190, depth, "WIDGETS");
    gui::WindowPainter p(c, style);

    static constexpr std::array<std::string_view, 3> kTabs{"BASIC", "MORE", "KEYS"};
    p.tabs(kTabs, 1);

    p.textYellow(8, 28, "YELLOW HEADING");
    p.text(8, 38, "PLAIN TEXT 0123456789");
    p.textUnderlined(8, 48, "UNDERLINED SHORTCUT", 0);
    p.textGreen(140, 38, "GREEN VALUE");

    p.button(8, 58, 50, 69, "BUTTON", false, p.buttonTextBase());
    p.button(60, 58, 102, 69, "PRESSED", true, p.buttonTextBase());

    p.checkbox(8, 74, false, "CHECK OFF");
    p.checkbox(100, 74, true, "CHECK ON", 6);
    p.radio(8, 90, false, "RADIO OFF");
    p.radio(100, 90, true, "RADIO ON", 0);

    p.slider(12, 100, 112, 40, "40%");

    p.sunkenBox(8, 124, 120, 134);
    p.fieldText(10, 128, "C:\\ROMS\\SNES\\SUPER METROID.SFC", 18, true);
    p.sunkenBox(140, 124, 230, 134, 167, false);

    p.keyField(8, 142, "UP");
    p.keyField(40, 142, "ENT");
    p.keyFieldPlain(80, 143, "RSH");

    p.sunkenBox(8, 158, 210, 196);
    for (int i = 0; i < 4; ++i) {
        p.textGreen(10, 160 + i * 9, std::to_string(i + 1) + ". A LIST ROW");
    }
    p.scrollBar(220, 156, 3, 20, 4, 42);
    return c;
}

} // namespace

TEST_CASE("golden: widgets in the front window") {
    checkGolden("widgets_front", toFrame(widgetSheet(0)));
}

TEST_CASE("golden: widgets in a back window") {
    checkGolden("widgets_back", toFrame(widgetSheet(1)));
}

TEST_CASE("golden: the whole font") {
    gui::Canvas c;
    c.fill(150);
    std::string line;
    int y = 4;
    for (int ch = 0x20; ch < 0x7F; ++ch) {
        line.push_back(static_cast<char>(ch));
        if (line.size() == 32 || ch == 0x7E) {
            c.menuText(4, y, line, 63);
            c.windowText(4, y + 8, line, 220);
            y += 18;
            line.clear();
        }
    }
    // The halfwidth katakana and symbol glyphs ZSNES maps from bytes 0xA1..0xDF and 0xF7..0xFF.
    for (int ch = 0xA1; ch <= 0xFF; ++ch) {
        if (gui::zsnes_data::kAsciiToFont[static_cast<std::size_t>(ch)] == 0) continue;
        line.push_back(static_cast<char>(ch));
        if (line.size() == 32) {
            c.windowText(4, y, line, 220);
            y += 9;
            line.clear();
        }
    }
    c.windowText(4, y, line, 220);
    checkGolden("font", toFrame(c));
}

// --- M3 windows -------------------------------------------------------------------------------

namespace {

// Renders `id` over the paused fake game with the pointer parked in a corner.
void windowScene(GuiHarness& h, WindowId id, const std::string& name) {
    const Frame game = fakeGame();
    h.g.open(&game, true);
    h.g.openWindow(id);
    h.g.mouseMoved(250, 215);
    render(h.g, name);
}

// A ROM folder with a mix of games, other files, hidden files and folders.
void makeRomFolder(const fs::path& dir) {
    for (const char* name :
         {"Super Mario World (U) [!].smc", "zelda3.sfc", "F-Zero (U).zip", "ActRaiser.SFC",
          "Chrono Trigger (U) [!].smc", "readme.txt", ".hidden.sfc", "Donkey Kong Country.sfc",
          "Earthbound.smc", "Final Fantasy III (U) (V1.1).sfc", "Kirby Super Star.sfc",
          "Mega Man X.smc", "Secret of Mana.smc", "Star Fox.sfc", "Super Metroid.sfc",
          "Yoshi's Island.sfc", "Pilotwings.sfc", "Contra III.smc"}) {
        std::ofstream(dir / name) << "x";
    }
    for (const char* sub : {"Hacks", "Translations", ".git", "PD"}) {
        fs::create_directories(dir / sub);
    }
}

} // namespace

TEST_CASE("golden: LOAD GAME window") {
    retroz::test::TempDir dir;
    makeRomFolder(dir.path());
    retroz::config::Settings settings;
    settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    GuiHarness h(gui::WindowButtons::Sdl, settings);
    const Frame game = fakeGame();
    h.g.open(&game, true);
    h.g.openWindow(WindowId::Load);
    for (char c : std::string("sup")) h.g.key(GuiKey::Character, c);
    h.g.mouseMoved(250, 215);
    h.g.render();
    // The folder's path (text at row 138 of the window) differs between machines; blank it.
    Frame frame = h.g.frame();
    const auto [wx, wy] = h.g.windowPosition(WindowId::Load);
    for (int y = wy + 136; y <= wy + 143; ++y) {
        for (int x = wx + 1; x < wx + 243; ++x) {
            const auto row = static_cast<std::size_t>(y - gui::kFirstVisibleRow);
            frame.pixels[row * 256 + static_cast<std::size_t>(x)] = 0xFF000000u;
        }
    }
    checkGolden("window_load", frame);
}

TEST_CASE("golden: CONFIG and MISC windows") {
    {
        GuiHarness h;
        windowScene(h, WindowId::Input, "window_input");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::Options, "window_options");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::Video, "window_video_modes");
        const auto [wx, wy] = h.g.windowPosition(WindowId::Video);
        h.g.mouseMoved(wx + 60, wy + 15); // the FILTERS tab
        h.g.mouseButton(true);
        h.g.mouseButton(false);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_video_filters");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::Sound, "window_sound");
    }
    {
        GuiHarness h;
        h.settings.paths.saves = "/home/player/.local/share/retroZ/retroZ/saves";
        h.settings.paths.screenshots = "/home/player/Pictures/retroZ";
        h.settings.paths.states = "/home/player/.local/share/retroZ/retroZ/saves";
        h.settings.paths.bios = "/home/player/bios";
        h.settings.paths.cores = "/usr/lib/libretro";
        windowScene(h, WindowId::Paths, "window_paths");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::Saves, "window_saves");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::Speed, "window_speed");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::GameKeys, "window_misc_keys");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::GuiOptions, "window_gui_options");
    }
    {
        GuiHarness h;
        h.g.setGameInfo({"Snes9x", "1.63 fae2fea0", "NON-COMMERCIAL", "SNES"});
        const Frame game = fakeGame();
        h.g.open(&game, true);
        h.g.openWindow(WindowId::About);
        h.g.mouseMoved(250, 215);
        h.g.render();
        // The second line names the OS ("LINUX VERSION", "WIN VERSION", ...); blank it.
        Frame frame = h.g.frame();
        const auto [wx, wy] = h.g.windowPosition(WindowId::About);
        for (int y = wy + 24; y <= wy + 31; ++y) {
            for (int x = wx + 1; x < wx + 88; ++x) {
                const auto row = static_cast<std::size_t>(y - gui::kFirstVisibleRow);
                frame.pixels[row * 256 + static_cast<std::size_t>(x)] = 0xFF000000u;
            }
        }
        checkGolden("window_about", frame);
    }
}

TEST_CASE("golden: CORE OPTIONS window") {
    const retro_variable vars[] = {
        {"snes9x_region", "Console Region; auto|ntsc|pal"},
        {"snes9x_aspect", "Preferred Aspect Ratio; 4:3|uncorrected|auto|ntsc|pal"},
        {"snes9x_overclock", "SuperFX Overclocking; 100%|150%|200%"},
        {"snes9x_audio_interpolation", "Audio Interpolation; gaussian|cubic|sinc|none|linear"},
        {nullptr, nullptr},
    };
    retroz::CoreOptions options;
    options.setFromVariables(vars);
    GuiHarness h;
    h.host.options = &options;
    h.host.core = "Snes9x";
    windowScene(h, WindowId::CoreOptions, "window_core_options");
}

TEST_CASE("golden: key prompt over the INPUT window") {
    GuiHarness h;
    const Frame game = fakeGame();
    h.g.open(&game, true);
    h.g.openWindow(WindowId::Input);
    const auto [wx, wy] = h.g.windowPosition(WindowId::Input);
    h.g.mouseMoved(wx + 50, wy + 104); // the UP box
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    REQUIRE(h.g.waitingForBinding());
    render(h.g, "prompt_key");
}

TEST_CASE("golden: background effects") {
    for (const auto& [effect, name] :
         {std::pair{retroz::config::GuiEffect::Burn, "effect_burn"},
          std::pair{retroz::config::GuiEffect::Smoke, "effect_smoke"},
          std::pair{retroz::config::GuiEffect::WaterA, "effect_water_a"},
          std::pair{retroz::config::GuiEffect::WaterB, "effect_water_b"}}) {
        GuiHarness h;
        h.settings.gui.effect = effect;
        const Frame game = fakeGame();
        h.g.open(&game, true);
        h.g.key(GuiKey::Character, 'x');
        h.g.mouseMoved(250, 215);
        // Fire only starts after a random "match" (1 in 150 frames), so give it longer.
        const int frames = effect == retroz::config::GuiEffect::Burn ? 900 : 120;
        for (int i = 0; i < frames; ++i) h.g.render();
        render(h.g, name);
    }
}
