// Golden-image tests: each scene is rendered offscreen and compared pixel for pixel with a PNG
// in tests/golden/. Set RETROZ_UPDATE_GOLDEN=1 to (re)write the PNGs after an intended change,
// then review them. On a mismatch the actual image is written next to the build for
// inspection.
//
// These images are retroZ's own renders of its ZSNES port: they catch regressions. Matching
// them against screenshots of real ZSNES 1.51 is a separate step (docs/zsnes-reference/).
#include "CoreOptionsFixture.h"
#include "Golden.h"
#include "GuiTestHost.h"
#include "TestUtil.h"
#include "gui/Gui.h"
#include "gui/Osd.h"
#include "gui/Window.h"
#include "util/File.h"
#include "util/Png.h"
#include "zsnes/ZsnesData.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>
#include <libretro.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <tuple>

namespace fs = std::filesystem;
namespace gui = retroz::gui;
using gui::GuiKey;
using gui::WindowId;
using retroz::video::Frame;

namespace {

using retroz::test::GuiHarness;

// A stand-in for a paused game: soft diagonal bands of color, so the greyscale conversion
// shows up across the whole ramp.
Frame fakeGame(unsigned width = 256, unsigned height = 224) {
    Frame f;
    f.width = width;
    f.height = height;
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            const unsigned r = (x * 255u) / (width - 1);
            const unsigned g = (y * 255u) / (height - 1);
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

using retroz::test::checkGolden;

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

TEST_CASE("golden: GUI over centered handheld frames") {
    const auto check = [](unsigned width, unsigned height, const std::string& name) {
        GuiHarness h;
        const auto game = fakeGame(width, height);
        h.g.open(&game, true, retroz::video::ScaleMode::Integer);
        h.g.mouseMoved(150, 120);
        render(h.g, name);
    };
    check(160, 144, "gui_paused_gb");
    check(240, 160, "gui_paused_gba");
}

TEST_CASE("golden: GBA input bindings and core label") {
    GuiHarness h;
    const auto game = fakeGame(240, 160);
    h.g.setGameInfo({"mGBA", "", "", "Game Boy Advance", retroz::systems::SystemId::GBA});
    h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_A}] = "A / Fire";
    h.g.open(&game, true, retroz::video::ScaleMode::Integer);
    h.g.openWindow(WindowId::Input);
    const auto [x, y] = h.g.windowPosition(WindowId::Input);
    h.g.mouseMoved(x + 89, y + 104);
    render(h.g, "window_input_gba");
}

TEST_CASE("golden: Sega input bindings") {
    using enum retroz::systems::SystemId;
    for (const auto& [system, name, image, width, height] :
         {std::tuple{Genesis, "Genesis / Mega Drive", "window_input_genesis", 320u, 224u},
          std::tuple{MasterSystem, "Master System", "window_input_sms", 256u, 192u},
          std::tuple{GameGear, "Game Gear", "window_input_gg", 160u, 144u}}) {
        GuiHarness h;
        const auto game = fakeGame(width, height);
        h.g.setGameInfo({"Genesis Plus GX", "", "NON-COMMERCIAL", name, system});
        h.g.open(&game, true, retroz::video::ScaleMode::Integer);
        h.g.openWindow(WindowId::Input);
        h.g.mouseMoved(240, 200);
        render(h.g, image);
    }
}

TEST_CASE("golden: classic handheld and Atari input bindings") {
    using enum retroz::systems::SystemId;
    struct Fixture {
        retroz::systems::SystemId system;
        const char* image;
        unsigned button;
        const char* label;
    };
    for (const Fixture fixture :
         {Fixture{NGP, "window_input_ngp", RETRO_DEVICE_ID_JOYPAD_START, "Option"},
          Fixture{WonderSwan, "window_input_wonderswan", RETRO_DEVICE_ID_JOYPAD_SELECT,
                  "Rotate screen + active D-Pad"},
          Fixture{VirtualBoy, "window_input_virtualboy", RETRO_DEVICE_ID_JOYPAD_R2,
                  "Right D-Pad Left"},
          Fixture{Atari2600, "window_input_atari2600", RETRO_DEVICE_ID_JOYPAD_B, "Fire"},
          Fixture{Atari7800, "window_input_atari7800", RETRO_DEVICE_ID_JOYPAD_X, "Console Reset"},
          Fixture{Lynx, "window_input_lynx", RETRO_DEVICE_ID_JOYPAD_L, "Option 1"}}) {
        GuiHarness h;
        const auto& system = *retroz::systems::forId(fixture.system);
        const auto game = fakeGame(160, 102);
        h.g.setGameInfo(
            {std::string(system.cores.front()), "", "", std::string(system.name), fixture.system});
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_UP}] = "Up";
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_A}] = "A";
        h.host.inputLabels[{0, fixture.button}] = fixture.label;
        h.g.open(&game, true);
        h.g.openWindow(WindowId::Input);
        render(h.g, fixture.image);
    }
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
    gui::ZsnesPainter p(c, style);

    static constexpr std::array<std::string_view, 3> kTabs{"BASIC", "MORE", "KEYS"};
    p.tabs(kTabs, 1);

    p.textYellow(8, 28, "YELLOW HEADING");
    p.text(8, 38, "PLAIN TEXT 0123456789");
    p.textUnderlined(8, 48, "UNDERLINED SHORTCUT", 0);
    p.textGreen(140, 38, "GREEN VALUE");

    p.button(8, 58, 50, 69, "BUTTON", false, gui::ButtonTone::Dialog);
    p.button(60, 58, 102, 69, "PRESSED", true, gui::ButtonTone::Dialog);

    p.checkbox(8, 74, false, "CHECK OFF");
    p.checkbox(100, 74, true, "CHECK ON", 6);
    p.radio(8, 90, false, "RADIO OFF");
    p.radio(100, 90, true, "RADIO ON", 0);

    p.slider(12, 100, 112, 40, "40%");

    p.sunkenBox(8, 124, 120, 134);
    p.fieldText(10, 128, "C:\\ROMS\\SNES\\SUPER METROID.SFC", 18, true);
    p.sunkenBox(140, 124, 230, 134, false);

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
        h.g.mouseMoved(wx + 100, wy + 15); // the 3D tab, without a 3D core
        h.g.mouseButton(true);
        h.g.mouseButton(false);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_video_3d_none");
    }
    {
        // The 3D tab with a core's internal resolution, at 2x.
        retroz::test::V2Options v2;
        v2.defs[1].key = "ppsspp_internal_resolution"; // no list of settings for this core
        v2.defs[2].key = "another_option";
        retroz::CoreOptions options;
        options.setFromV2(v2.v2());
        options.set("ppsspp_internal_resolution", "2");
        GuiHarness h;
        h.host.options = &options;
        h.host.core = "PPSSPP";
        windowScene(h, WindowId::Video, "window_video_modes");
        const auto [wx, wy] = h.g.windowPosition(WindowId::Video);
        h.g.mouseMoved(wx + 100, wy + 15);
        h.g.mouseButton(true);
        h.g.mouseButton(false);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_video_3d");
    }
    {
        // The same tab with Dolphin's settings, one of which waits for APPLY.
        retroz::CoreOptions options;
        retroz::test::setDolphinVideoOptions(options);
        options.set("dolphin_efb_scale", "4");
        options.set("dolphin_anti_aliasing", "2");
        options.set("dolphin_shader_compilation_mode", "2");
        GuiHarness h;
        h.host.options = &options;
        h.host.core = "dolphin-emu";
        windowScene(h, WindowId::Video, "window_video_modes");
        const auto [wx, wy] = h.g.windowPosition(WindowId::Video);
        h.g.mouseMoved(wx + 100, wy + 15);
        h.g.mouseButton(true);
        h.g.mouseButton(false);
        h.g.mouseMoved(250, 215);
        for (int i = 0; i < 3; ++i) h.g.key(GuiKey::Down);
        render(h.g, "window_video_3d_settings");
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
        // The About text is checked by the recording theme. Mask the build version and OS here.
        Frame frame = h.g.frame();
        const auto [wx, wy] = h.g.windowPosition(WindowId::About);
        const auto maskText = [&](int top, int bottom, int width) {
            for (int y = wy + top; y <= wy + bottom; ++y) {
                for (int x = wx + 1; x < wx + width; ++x) {
                    const auto row = static_cast<std::size_t>(y - gui::kFirstVisibleRow);
                    frame.pixels[row * frame.width + static_cast<std::size_t>(x)] = 0xFF000000u;
                }
            }
        };
        maskText(15, 21, 175);
        maskText(24, 31, 88);
        checkGolden("window_about", frame);
    }
}

TEST_CASE("golden: movie controls and dumping") {
    GuiHarness h;
    windowScene(h, WindowId::Movie, "window_movie_controls");
    h.g.key(GuiKey::Tab);
    render(h.g, "window_movie_dumping");
}

TEST_CASE("golden: VIDEO shader parameters") {
    GuiHarness h;
    h.settings.video.shaderPreset = "crt-royale.slangp";
    h.host.shaderParams = {
        {"MASK", "Mask Strength", 2, 0, 4, 0.5, 2, 2},
        {"SCANLINE", "Scanline Strength", 0.5, 0, 1, 0.25, 0.75, 0.5},
    };
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Video);
    h.g.key(GuiKey::Tab);
    h.g.key(GuiKey::Tab);
    h.g.key(GuiKey::Tab);
    h.g.render();
    retroz::test::checkGolden("window_video_shader", h.g.frame());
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

TEST_CASE("golden: CORE OPTIONS with option categories") {
    retroz::test::V2Options v2;
    retroz::CoreOptions options;
    options.setFromV2(v2.v2());
    GuiHarness h;
    h.host.options = &options;
    h.host.core = "Dolphin";
    windowScene(h, WindowId::CoreOptions, "window_core_options_categories");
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

TEST_CASE("golden: in-game messages, FPS and clock") {
    const Frame game = fakeGame();
    gui::Osd osd;
    gui::Osd::Options options;
    Frame overlay;

    osd.show("STATE 0 SAVED.");
    REQUIRE(osd.render(overlay, options));
    checkGolden("osd_message", gui::osd::composite(game, overlay));

    options.transparent = true;
    options.showFps = true;
    options.fps = 59;
    options.fpsTarget = 60;
    options.showClock = true;
    options.hour = 21;
    options.minute = 7;
    options.second = 45;
    options.twelveHour = true;
    osd.render(overlay, options);
    checkGolden("osd_transparent_fps_clock", gui::osd::composite(game, overlay));

    options = {};
    options.smallText = true;
    osd.render(overlay, options);
    checkGolden("osd_small", gui::osd::composite(game, overlay));

    osd.showInfo({"SUPER GAME                TYPE: SNES", "CORE: SNES9X 1.62.3",
                  "VIDEO: NTSC          CRC32: 1234ABCD", ""});
    osd.render(overlay, {});
    checkGolden("osd_rom_info", gui::osd::composite(game, overlay));
}

TEST_CASE("golden: savestate slot picker") {
    const Frame game = fakeGame();
    Frame thumb;
    thumb.width = 64;
    thumb.height = 56;
    for (unsigned y = 0; y < 56; ++y) {
        for (unsigned x = 0; x < 64; ++x) thumb.pixels.push_back(game.at(x * 4, y * 4));
    }
    gui::SlotPickerView view;
    view.slot = 13;
    view.exists = {false, true, false, true, true, false, false, false, false, false};
    view.newest = 4;
    view.thumbnail = &thumb;
    Frame overlay;
    gui::renderSlotPicker(overlay, view);
    checkGolden("osd_slot_picker", gui::osd::composite(game, overlay));
    view.cursorWhite = false;
    view.thumbnail = nullptr;
    gui::renderSlotPicker(overlay, view);
    checkGolden("osd_slot_picker_red", gui::osd::composite(game, overlay));
}

TEST_CASE("golden: STATE SELECT and STATE CONFIRM") {
    {
        GuiHarness h;
        h.host.slot = 27;
        windowScene(h, WindowId::ChooseSave, "window_state_select");
    }
    {
        GuiHarness h;
        const Frame game = fakeGame();
        h.g.open(&game, true);
        h.g.key(GuiKey::Character, 'o');
        h.g.key(GuiKey::Enter);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_state_confirm");
    }
}

TEST_CASE("golden: CHEAT and CHEAT SEARCH") {
    {
        GuiHarness h;
        h.host.cheatList.resize(3);
        h.host.cheatList[0] = {"99 LIVES", "C2A6-D4DD", true};
        h.host.cheatList[1] = {"WALK THROUGH WALLS", "7E0DBF63", false};
        h.host.cheatList[2].description = "MONEY";
        h.host.cheatList[2].ram = true;
        h.host.cheatList[2].address = 0x7E0DC0;
        h.host.cheatList[2].value = 0x270F;
        h.host.cheatList[2].bytes = 2;
        h.g.setGameInfo({"Snes9x", "", "", "Super Nintendo", retroz::systems::SystemId::SNES});
        windowScene(h, WindowId::Cheat, "window_cheat");
    }
    {
        // retroZ: an N64 list, a long code selected (shown in full below the list), RAM
        // cheats with 8-digit addresses.
        GuiHarness h;
        h.host.cheatList.resize(3);
        h.host.cheatList[0] = {"INFINITE HEALTH", "8033B21E 0064+8033B21F 0064", true};
        h.host.cheatList[1] = {"MOON JUMP", "D00C7BF5 0020+81369C70 4200", false};
        h.host.cheatList[2].description = "COINS";
        h.host.cheatList[2].ram = true;
        h.host.cheatList[2].address = 0x8033B218;
        h.host.cheatList[2].value = 0x63;
        h.host.ram.assign(64, 0);
        h.host.ramSystem = retroz::systems::SystemId::N64;
        h.host.ramAddress = 0x80000000;
        h.g.setGameInfo(
            {"Mupen64Plus-Next", "", "", "Nintendo 64", retroz::systems::SystemId::N64});
        const Frame game = fakeGame();
        h.g.open(&game, true);
        h.g.openWindow(WindowId::Cheat);
        const auto [wx, wy] = h.g.windowPosition(WindowId::Cheat);
        h.g.mouseMoved(wx + 50, wy + 24); // the first cheat: the list takes the keyboard
        h.g.mouseButton(true);
        h.g.mouseButton(false);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_cheat_n64");
    }
    {
        GuiHarness h;
        windowScene(h, WindowId::CheatSearch, "window_cheat_search");
        h.host.ram.assign(64, 3);
        h.g.key(GuiKey::Character, 'c'); // comparative
        h.g.key(GuiKey::Enter);
        h.g.open(nullptr, true);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_cheat_search_compare");
        h.host.ram[10] = 9;
        h.g.key(GuiKey::Enter); // NEW VALUE IS > OLD VALUE
        h.g.open(nullptr, true);
        h.g.key(GuiKey::Character, 'v');
        h.g.mouseMoved(250, 215);
        render(h.g, "window_cheat_search_view");
    }
    {
        // retroZ: GBA addresses (8 digits) in the results, and CodeBreaker code equivalents.
        GuiHarness h;
        h.host.ram.assign(64, 3);
        h.host.ramSystem = retroz::systems::SystemId::GBA;
        h.host.ramAddress = 0x02000000;
        windowScene(h, WindowId::CheatSearch, "window_cheat_search");
        h.g.key(GuiKey::Character, '2'); // 2 bytes
        h.g.key(GuiKey::Character, 'c'); // comparative
        h.g.key(GuiKey::Enter);
        h.g.open(nullptr, true);
        h.host.ram[10] = 9;
        h.g.key(GuiKey::Enter); // NEW VALUE IS > OLD VALUE
        h.g.open(nullptr, true);
        h.g.key(GuiKey::Character, 'v');
        h.g.mouseMoved(250, 215);
        render(h.g, "window_cheat_search_view_gba");
        h.g.key(GuiKey::Enter); // ADD
        for (const char c : std::string_view("999")) h.g.key(GuiKey::Character, c);
        render(h.g, "window_cheat_search_add_gba");
    }
}

TEST_CASE("golden: BIOS") {
    retroz::test::TempDir dir;
    // A bad dump of the US BIOS; everything else missing.
    REQUIRE(retroz::file::writeAtomic(dir / "SCPH5501.BIN", retroz::test::bytes("x")).empty());
    GuiHarness h;
    h.settings.paths.bios = "/home/player/.local/share/retroZ/retroZ/system";
    windowScene(h, WindowId::Bios, "window_bios_missing");
    h.settings.paths.bios = dir.path().string();
    h.g.screen(WindowId::Bios).opened(h.g);
    // The folder differs between machines; only the status column matters here.
    h.settings.paths.bios = "/tmp/bios";
    render(h.g, "window_bios_bad");
    h.g.key(GuiKey::End);
    render(h.g, "window_bios_sega");
}

TEST_CASE("golden: DISC") {
    GuiHarness h;
    h.host.discs = {"Final Fantasy VII (Disc 1)", "Final Fantasy VII (Disc 2)",
                    "Final Fantasy VII (Disc 3)"};
    h.host.disc = 1;
    windowScene(h, WindowId::Disc, "window_disc");
}

TEST_CASE("golden: DISC SYSTEM") {
    GuiHarness h;
    h.g.askDiscSystem("/games/A homebrew disc with a long name.iso",
                      retroz::systems::identifyFile("missing.iso", "iso").choices);
    windowScene(h, WindowId::DiscSystem, "window_disc_system");
}

TEST_CASE("golden: the GUI over a 640x480 3D frame keeps its 256x224 size and fills the backdrop") {
    GuiHarness h;
    const Frame game = fakeGame(640, 480);
    h.g.open(&game, true); // PSX and N64 backdrops fill the GUI, as SNES ones do
    h.g.mouseMoved(250, 215);
    render(h.g, "gui_paused_n64");
}

TEST_CASE("golden: GameCube input on the MORE KEYS page, and the DEVICES window") {
    {
        GuiHarness h;
        const auto game = fakeGame(640, 528);
        h.g.setGameInfo(
            {"dolphin-emu", "", "", "Nintendo GameCube", retroz::systems::SystemId::GameCube});
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_L2}] = "L";
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_R2}] = "R";
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_L3}] = "L-Analog";
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_R3}] = "R-Analog";
        h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_R}] = "Z";
        h.host.analogLabels[{0, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_X}] =
            "C Buttons X";
        h.host.analogLabels[{0, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y}] =
            "C Buttons Y";
        h.g.open(&game, true, retroz::video::ScaleMode::Integer);
        h.g.openWindow(WindowId::Input);
        const auto [x, y] = h.g.windowPosition(WindowId::Input);
        h.g.mouseMoved(x + 129, y + 144); // RIGHT STICK UP: the core's axis name
        render(h.g, "window_input_more");
    }
    const std::vector<retroz::emu::ControllerType> wii{
        {"WiiMote (upright)", RETRO_DEVICE_JOYPAD},
        {"WiiMote (sideways)", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 1)},
        {"WiiMote + Nunchuk", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2)},
        {"WiiMote + Classic Controller", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 3)},
        {"WiiMote + Classic Controller Pro", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 4)},
        {"WiiMote + MotionPlus", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 6)},
        {"WiiMote + MotionPlus (sideways)", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 7)},
        {"WiiMote + MotionPlus + Nunchuk", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 8)},
        {"WiiMote + MotionPlus + Classic Controller",
         RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 9)},
        {"WiiMote + MotionPlus + Classic Controller Pro",
         RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 10)},
        {"Real WiiMote", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_NONE, 5)},
        {"GameCube Controller", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 5)},
    };
    {
        GuiHarness h;
        h.host.devices = {wii, wii, wii, wii};
        h.host.portDevices[0] = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2);
        windowScene(h, WindowId::AddOns, "window_devices");
    }
    {
        GuiHarness h;
        h.g.open(nullptr, false);
        h.g.openWindow(WindowId::AddOns);
        h.g.mouseMoved(250, 215);
        render(h.g, "window_devices_no_game");
    }
}

TEST_CASE("golden: core downloads window without a signed catalog") {
    GuiHarness h;
    h.settings.paths.cores = "/nonexistent-retroz-cores-for-golden";
    windowScene(h, WindowId::Cores, "window_cores");
}
