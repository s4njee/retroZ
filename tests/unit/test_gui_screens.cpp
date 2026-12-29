// Behaviour of the M3 windows: what clicks and keys do, checked against ZSNES's handlers.
#include "CoreOptionsFixture.h"
#include "GuiTestHost.h"
#include "TestUtil.h"
#include "gui/DisplayList.h"
#include "gui/screens/CheatScreens.h"
#include "gui/screens/ConfigScreens.h"
#include "gui/screens/DevicesScreen.h"
#include "gui/screens/InputScreen.h"
#include "gui/screens/LoadScreen.h"
#include "platform/Platform.h"

#include <SDL3/SDL_scancode.h>
#include <doctest.h>
#include <libretro.h>

#include <chrono>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
namespace gui = retroz::gui;
using gui::GuiKey;
using gui::MenuId;
using gui::WindowId;
using retroz::config::Control;
using retroz::input::Binding;
using retroz::test::GuiHarness;

namespace {

// Clicks at window-relative (x, y) of `id`.
void clickIn(gui::Gui& g, WindowId id, int x, int y) {
    const auto [wx, wy] = g.windowPosition(id);
    g.mouseMoved(wx + x, wy + y);
    g.mouseButton(true);
    g.mouseButton(false);
}

void type(gui::Gui& g, std::string_view text) {
    for (char c : text) g.key(GuiKey::Character, c);
}

gui::LoadScreen& loadScreen(gui::Gui& g) {
    return static_cast<gui::LoadScreen&>(g.screen(WindowId::Load));
}

template <class Ready>
bool waitForBrowser(gui::Gui& g, Ready ready) {
    using namespace std::chrono_literals;
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!ready() && std::chrono::steady_clock::now() < deadline) {
        g.advanceTicks(1);
        g.render();
        std::this_thread::sleep_for(1ms);
    }
    return ready();
}

struct RomFolder {
    retroz::test::TempDir dir;
    RomFolder() {
        for (const char* name : {"ActRaiser.sfc", "Contra III.smc", "Super Mario World.smc",
                                 "Super Metroid.sfc", "Zelda.sfc", "readme.txt"}) {
            std::ofstream(dir / name) << "x";
        }
        fs::create_directory(dir / "Hacks");
    }
    std::string utf8() const { return retroz::platform::pathToUtf8(dir.path()); }
};

} // namespace

TEST_CASE("GAME > LOAD opens the Load window on the remembered folder") {
    RomFolder roms;
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.key(GuiKey::Enter); // GAME menu, LOAD row
    REQUIRE(h.g.isOpen(WindowId::Load));
    const auto& list = loadScreen(h.g).listing();
    CHECK(list.names.size() == 5); // readme.txt isn't a game
    CHECK(list.dirs.size() == 2);  // ".." and Hacks
    CHECK(list.dirs[1].label == "Hacks");
}

TEST_CASE("Background Classic browser retries unavailable folders and opens the typed file") {
    retroz::test::TempDir dir;
    const auto missing = dir / "Missing";
    GuiHarness h;
    h.host.asyncBrowsing = true;
    h.settings.load.dir = retroz::platform::pathToUtf8(missing);
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    REQUIRE(waitForBrowser(h.g, [&] { return loadScreen(h.g).listing().unavailable; }));
    CHECK(loadScreen(h.g).listing().dir == missing);

    fs::create_directory(missing);
    std::ofstream(missing / "Game.nes") << "game";
    h.g.key(GuiKey::Enter);
    REQUIRE(waitForBrowser(h.g, [&] { return loadScreen(h.g).listing().names.size() == 1; }));
    CHECK_FALSE(loadScreen(h.g).listing().unavailable);
    type(h.g, "missing.nes");
    h.g.key(GuiKey::Enter);
    REQUIRE(waitForBrowser(h.g, [&] { return h.host.loads.size() == 1; }));
    CHECK(h.host.loads.front() == missing / "missing.nes");
}

TEST_CASE("Closing a background Classic listing discards it before reopening another folder") {
    RomFolder roms;
    retroz::test::TempDir replacement;
    std::ofstream(replacement / "Replacement.nes") << "game";
    GuiHarness h;
    h.host.asyncBrowsing = true;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    h.g.key(GuiKey::Escape);
    CHECK_FALSE(h.g.isOpen(WindowId::Load));

    h.settings.load.dir = retroz::platform::pathToUtf8(replacement.path());
    h.g.openWindow(WindowId::Load);
    REQUIRE(
        waitForBrowser(h.g, [&] { return loadScreen(h.g).listing().dir == replacement.path(); }));
    CHECK(loadScreen(h.g).listing().names == std::vector<std::string>{"Replacement.nes"});
}

TEST_CASE("Load window: typing jumps, Enter loads and remembers the game") {
    RomFolder roms;
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    type(h.g, "super me");
    CHECK(loadScreen(h.g).fileCursor() == 3);
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 1);
    CHECK(h.host.loads[0] == roms.dir / "Super Metroid.sfc");
    CHECK_FALSE(h.g.isOpen(WindowId::Load)); // GUILoadData closes the window
    CHECK(h.settings.recent.games[0].file == "Super Metroid.sfc");
    CHECK(h.settings.recent.games[0].dir == roms.utf8());
}

TEST_CASE("Load window lists archives") {
    RomFolder roms;
    for (const char* name : {"Game.zip", "Game.7Z", "Game.rar"})
        std::ofstream(roms.dir / name) << "x";
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    CHECK(loadScreen(h.g).listing().names.size() == 7); // not the .rar
}

TEST_CASE("Load window lists handheld ROMs and recognizable files with ambiguous names") {
    RomFolder roms;
    std::ofstream(roms.dir / "NES.bin", std::ios::binary) << "NES\x1A";
    std::ofstream(roms.dir / "unknown.bin") << "bad header";
    // Only generic dump extensions are sniffed, so other files are never read while listing.
    std::ofstream(roms.dir / "notes.txt", std::ios::binary) << "NES\x1A";
    for (const char* name : {"game.gb", "game.cgb", "game.gba", "game.nes"}) {
        std::ofstream(roms.dir / name) << "test";
    }
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    CHECK(loadScreen(h.g).listing().names.size() == 10);
    type(h.g, "nes");
    h.host.loadResult = false;
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 1);
    CHECK(h.host.loads.front().filename() == "NES.bin");
    CHECK(h.g.isOpen(WindowId::Load));
    CHECK(h.settings.recent.games[0].empty());
}

TEST_CASE("Load window lists Switch files and remembers them only after a successful launch") {
    retroz::test::TempDir dir;
    for (const auto* name : {"Card.XCI", "Package.nsp", "Homebrew.NrO", "Not a game.nsz"}) {
        std::ofstream(dir / name) << "x";
    }
    GuiHarness h;
    h.settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    REQUIRE(loadScreen(h.g).listing().names.size() == 3);
    type(h.g, "home");
    h.host.loadResult = false;
    h.g.key(GuiKey::Enter);
    CHECK(h.g.isOpen(WindowId::Load));
    CHECK(h.settings.recent.games[0].empty());
    h.host.loadResult = true;
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 2);
    CHECK(h.host.loads[1] == dir / "Homebrew.NrO");
    CHECK(h.settings.recent.games[0].file == "Homebrew.NrO");
    CHECK_FALSE(h.g.isOpen(WindowId::Load));

    h.g.mouseMoved(8, 8); // recent-games arrow, also available when no menu is open
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    h.g.key(GuiKey::Character, '1');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 3);
    CHECK(h.host.loads.back() == dir / "Homebrew.NrO");
}

TEST_CASE("Load window forwards a typed Switch path, even when the file is missing") {
    retroz::test::TempDir dir;
    std::ofstream(dir / "homebrew.nro") << "x";
    GuiHarness h;
    h.settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    h.host.loadResult = false;
    type(h.g, "missing.nro");
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 1);
    CHECK(h.host.loads[0] == dir / "missing.nro");
    CHECK(h.g.isOpen(WindowId::Load));
    CHECK(h.settings.recent.games[0].empty());
    h.host.loadResult = true;
    type(h.g, "homebrew.nro");
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 2);
    CHECK(h.host.loads[1] == dir / "homebrew.nro");
    CHECK(h.settings.recent.games[0].file == "homebrew.nro");
    CHECK_FALSE(h.g.isOpen(WindowId::Load));
}

TEST_CASE("CHIP CFG stays in the menu and is inactive for a known non-SNES game") {
    GuiHarness h;
    h.g.setGameInfo({"mGBA", "", "", "Game Boy Advance", retroz::systems::SystemId::GBA});
    h.g.open(nullptr, true);
    type(h.g, "cf");
    h.g.key(GuiKey::Enter);
    CHECK(h.g.message().empty());

    h.g.setGameInfo({"Snes9x", "", "", "Super Nintendo", retroz::systems::SystemId::SNES});
    h.g.open(nullptr, true);
    type(h.g, "cf");
    h.g.key(GuiKey::Enter);
    CHECK(h.g.message().find("CHIP CFG") != std::string_view::npos);
}

TEST_CASE("Load window: arrows, Home/End and switching to the folder list") {
    RomFolder roms;
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    auto& load = loadScreen(h.g);
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Down);
    CHECK(load.fileCursor() == 2);
    h.g.key(GuiKey::End);
    CHECK(load.fileCursor() == 4);
    h.g.key(GuiKey::Home);
    CHECK(load.fileCursor() == 0);
    h.g.key(GuiKey::Right);
    CHECK(load.dirPaneActive());
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Enter); // into Hacks
    CHECK(h.settings.load.dir == retroz::platform::pathToUtf8(roms.dir / "Hacks"));
    CHECK(load.listing().names.empty());
    CHECK(h.host.loads.empty());
}

TEST_CASE("Load window: a double click loads; a typed folder path changes folder") {
    RomFolder roms;
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    clickIn(h.g, WindowId::Load, 20, 27 + 7 * 1 + 2); // second file
    CHECK(loadScreen(h.g).fileCursor() == 1);
    CHECK(h.host.loads.empty());
    clickIn(h.g, WindowId::Load, 20, 27 + 7 * 1 + 2);
    REQUIRE(h.host.loads.size() == 1);
    CHECK(h.host.loads[0].filename() == "Contra III.smc");

    h.g.openWindow(WindowId::Load);
    type(h.g, "Hacks");
    h.g.key(GuiKey::Enter);
    CHECK(h.settings.load.dir == retroz::platform::pathToUtf8(fs::canonical(roms.dir / "Hacks")));
}

TEST_CASE("Load window: SHOW ALL EXTENSIONS and the LOAD button") {
    RomFolder roms;
    GuiHarness h;
    h.settings.load.dir = roms.utf8();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    clickIn(h.g, WindowId::Load, 12, 191); // the check box at (10,187)
    CHECK(h.settings.load.showAllExtensions);
    CHECK(loadScreen(h.g).listing().names.size() == 6);

    const auto [wx, wy] = h.g.windowPosition(WindowId::Load);
    h.g.mouseMoved(wx + 200, wy + 170);
    h.g.mouseButton(true);
    CHECK(h.g.pressedButton() == 1);
    h.g.mouseButton(false);
    CHECK(h.host.loads.size() == 1);
}

TEST_CASE("Load window: a held scroll arrow repeats on ZSNES's timer") {
    retroz::test::TempDir dir;
    for (int i = 0; i < 40; ++i)
        std::ofstream(dir / ("game" + std::to_string(100 + i) + ".sfc")) << "x";
    GuiHarness h;
    h.settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    auto& load = loadScreen(h.g);
    const auto [wx, wy] = h.g.windowPosition(WindowId::Load);
    h.g.mouseMoved(wx + 149, wy + 130); // the down arrow
    h.g.mouseButton(true);
    CHECK(load.fileView() == 1); // the first step is immediate
    h.g.render();
    CHECK(load.fileView() == 1); // then the timer holds it
    for (int i = 0; i < 20; ++i) {
        h.g.advanceTicks(1);
        h.g.render();
    }
    CHECK(load.fileView() > 3); // and it repeats, faster as it goes
    h.g.mouseButton(false);
}

TEST_CASE("recent games: choosing one loads it and moves it to the top; FREEZE keeps order") {
    retroz::test::TempDir dir;
    std::ofstream(dir / "a.sfc") << "x";
    std::ofstream(dir / "b.sfc") << "x";
    GuiHarness h;
    const std::string d = retroz::platform::pathToUtf8(dir.path());
    h.settings.recent.games[0] = {"A", d, "a.sfc"};
    h.settings.recent.games[1] = {"B", d, "b.sfc"};
    h.g.open(nullptr, false);
    h.g.key(GuiKey::Character, 'r');
    h.g.key(GuiKey::Character, '2');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.loads.size() == 1);
    CHECK(h.host.loads[0] == dir / "b.sfc");
    CHECK(h.settings.recent.games[0].name == "B");
    CHECK(h.g.menuBar().menu(MenuId::Recent).items[0].text.starts_with("1.B"));

    h.g.key(GuiKey::Character, 'r');
    h.g.key(GuiKey::Character, 'f');
    h.g.key(GuiKey::Enter); // FREEZE DATA
    CHECK(h.settings.recent.freeze);
    CHECK(h.g.menuBar().menu(MenuId::Recent).items[11].text.starts_with("FREEZE DATA: ON"));
    h.g.key(GuiKey::Character, 'l');
    h.g.key(GuiKey::Enter); // CLEAR ALL DATA does nothing while frozen
    CHECK_FALSE(h.settings.recent.games[0].empty());
}

TEST_CASE("MISC > SAVE CFG asks the host to save and says so") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.key(GuiKey::Character, 'm');
    h.g.key(GuiKey::Character, 's');
    h.g.key(GuiKey::Enter);
    CHECK(h.host.configSaves == 1);
    CHECK(h.g.message() == "CONFIGURATION FILES SAVED.");
}

TEST_CASE("INPUT: clicking a key box asks for a key; Esc clears it") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Input);
    clickIn(h.g, WindowId::Input, 50, 104); // UP
    REQUIRE(h.g.waitingForBinding());
    h.g.key(GuiKey::Enter); // ignored while the prompt is up
    CHECK(h.g.waitingForBinding());
    h.g.bindingPressed(Binding::key(26)); // W
    CHECK_FALSE(h.g.waitingForBinding());
    CHECK(h.settings.input.players[0][Control::Up] == Binding::key(26));
    CHECK(h.host.settingsChanges > 0);

    clickIn(h.g, WindowId::Input, 50, 104);
    h.g.bindingPressed(std::nullopt);
    CHECK(h.settings.input.players[0][Control::Up].empty());
}

TEST_CASE("INPUT: SET KEYS asks for all twelve buttons in order; Esc skips one") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Input);
    const auto [wx, wy] = h.g.windowPosition(WindowId::Input);
    h.g.mouseMoved(wx + 140, wy + 55);
    h.g.mouseButton(true);
    h.g.mouseButton(false); // SET KEYS
    for (int i = 0; i < 12; ++i) {
        REQUIRE(h.g.waitingForBinding());
        if (i == 4) {
            h.g.bindingPressed(std::nullopt); // skip START
        } else {
            h.g.bindingPressed(Binding::button(0, i));
        }
    }
    CHECK_FALSE(h.g.waitingForBinding());
    const auto& p1 = h.settings.input.players[0];
    CHECK(p1[Control::Up] == Binding::button(0, 0));
    CHECK(p1[Control::Start] == Binding::key(40)); // kept
    CHECK(p1[Control::R] == Binding::button(0, 11));
}

namespace {

// A GameCube game whose core (Dolphin) names its buttons and C-stick.
void gameCubeLabels(retroz::test::FakeHost& host) {
    host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_L2}] = "L";
    host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_R2}] = "R";
    host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_L3}] = "L-Analog";
    host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_R3}] = "R-Analog";
    host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_R}] = "Z";
    host.analogLabels[{0, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_X}] =
        "C Buttons X";
    host.analogLabels[{0, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y}] =
        "C Buttons Y";
}

} // namespace

TEST_CASE("INPUT: MORE KEYS binds L2, R2, L3, R3 and the right stick") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Input);
    auto& input = static_cast<gui::InputScreen&>(h.g.screen(WindowId::Input));
    CHECK_FALSE(input.moreKeys());           // ZSNES's page without a game
    clickIn(h.g, WindowId::Input, 107, 164); // MORE KEYS
    CHECK(input.moreKeys());
    clickIn(h.g, WindowId::Input, 130, 104); // L2, where TURBO X was
    REQUIRE(h.g.waitingForBinding());
    h.g.bindingPressed(Binding::key(SDL_SCANCODE_E));
    CHECK(h.settings.input.players[0][Control::L2] == Binding::key(SDL_SCANCODE_E));
    CHECK(h.settings.input.players[0][Control::TurboX].empty());
    clickIn(h.g, WindowId::Input, 170, 154); // RIGHT STICK RIGHT, where UR was
    REQUIRE(h.g.waitingForBinding());
    h.g.bindingPressed(Binding::button(0, 7));
    CHECK(h.settings.input.players[0][Control::RightStickRight] == Binding::button(0, 7));
    h.g.key(GuiKey::Character, 'm');
    CHECK_FALSE(input.moreKeys());
}

TEST_CASE("INPUT: a GameCube game opens on MORE KEYS; SET KEYS asks for what it uses") {
    GuiHarness h;
    h.g.setGameInfo(
        {"dolphin-emu", "", "", "Nintendo GameCube", retroz::systems::SystemId::GameCube});
    gameCubeLabels(h.host);
    h.g.open(nullptr, true);
    h.g.openWindow(WindowId::Input);
    auto& input = static_cast<gui::InputScreen&>(h.g.screen(WindowId::Input));
    CHECK(input.moreKeys());
    clickIn(h.g, WindowId::Input, 140, 55); // SET KEYS
    // The twelve, then L2, R2, L3, R3 and the four right-stick directions.
    for (int i = 0; i < 20; ++i) {
        REQUIRE(h.g.waitingForBinding());
        h.g.bindingPressed(Binding::button(0, i));
    }
    CHECK_FALSE(h.g.waitingForBinding());
    const auto& p1 = h.settings.input.players[0];
    CHECK(p1[Control::R] == Binding::button(0, 11));
    CHECK(p1[Control::L2] == Binding::button(0, 12));
    CHECK(p1[Control::R3] == Binding::button(0, 15));
    CHECK(p1[Control::RightStickUp] == Binding::button(0, 16));
    CHECK(p1[Control::RightStickRight] == Binding::button(0, 19));
}

TEST_CASE("INPUT: a core that names none of MORE KEYS hides them") {
    GuiHarness h;
    h.g.setGameInfo({"Snes9x", "", "", "Super Nintendo", retroz::systems::SystemId::SNES});
    h.host.inputLabels[{0, RETRO_DEVICE_ID_JOYPAD_A}] = "A";
    h.g.open(nullptr, true);
    h.g.openWindow(WindowId::Input);
    auto& input = static_cast<gui::InputScreen&>(h.g.screen(WindowId::Input));
    CHECK_FALSE(input.moreKeys());
    h.g.key(GuiKey::Character, 'm');
    clickIn(h.g, WindowId::Input, 130, 104); // L2's box, hidden
    CHECK_FALSE(h.g.waitingForBinding());
}

TEST_CASE("DEVICES: without a game, or a core listing none, there's nothing to choose") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.key(GuiKey::Character, 'c');
    h.g.key(GuiKey::Character, 'd');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.isOpen(WindowId::AddOns));
    clickIn(h.g, WindowId::AddOns, 10, 40);
    h.g.key(GuiKey::Down);
    CHECK(h.host.settingsChanges == 0);
}

TEST_CASE("DEVICES: a port's radio buttons choose its device, saved in the input settings") {
    GuiHarness h;
    h.host.devices = {
        {{"WiiMote (upright)", RETRO_DEVICE_JOYPAD},
         {"WiiMote + Nunchuk", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2)},
         {"Real WiiMote", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_NONE, 5)},
         {"GameCube Controller", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 5)}},
        {{"WiiMote (upright)", RETRO_DEVICE_JOYPAD}},
    };
    h.g.open(nullptr, true);
    h.g.openWindow(WindowId::AddOns);
    auto& devices = static_cast<gui::DevicesScreen&>(h.g.screen(WindowId::AddOns));
    clickIn(h.g, WindowId::AddOns, 60, 49); // the second row's name
    CHECK(h.settings.input.players[0].coreDevice == RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2));
    CHECK(h.host.settingsChanges == 1);
    // Real WiiMote isn't offered: the third row is the GameCube controller, then None.
    clickIn(h.g, WindowId::AddOns, 9, 59);
    CHECK(h.settings.input.players[0].coreDevice == RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 5));
    clickIn(h.g, WindowId::AddOns, 9, 69);
    CHECK(h.settings.input.players[0].coreDevice == RETRO_DEVICE_NONE);
    clickIn(h.g, WindowId::AddOns, 9, 79); // below the list
    CHECK(h.host.settingsChanges == 3);

    // Up and Down move from the device the port has.
    h.host.portDevices[0] = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2);
    h.g.key(GuiKey::Down);
    CHECK(h.settings.input.players[0].coreDevice == RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 5));
    h.host.portDevices[0] = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 5); // as App applies it
    h.g.key(GuiKey::Up);
    CHECK(h.settings.input.players[0].coreDevice == RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2));

    // Tabs pick the port; there are as many as the core has.
    clickIn(h.g, WindowId::AddOns, 30, 15);
    CHECK(devices.port() == 1);
    clickIn(h.g, WindowId::AddOns, 9, 49); // None
    CHECK(h.settings.input.players[1].coreDevice == RETRO_DEVICE_NONE);
    h.g.key(GuiKey::Tab);
    CHECK(devices.port() == 0);
    clickIn(h.g, WindowId::AddOns, 52, 15); // no third tab
    CHECK(devices.port() == 0);
}

TEST_CASE("INPUT: tabs pick the player; SET applies the highlighted device") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Input);
    auto& input = static_cast<gui::InputScreen&>(h.g.screen(WindowId::Input));
    clickIn(h.g, WindowId::Input, 30, 15); // tab #2
    CHECK(input.player() == 1);
    clickIn(h.g, WindowId::Input, 20, 38); // NONE
    CHECK(input.deviceCursor() == 0);
    const auto [wx, wy] = h.g.windowPosition(WindowId::Input);
    h.g.mouseMoved(wx + 130, wy + 40);
    h.g.mouseButton(true);
    h.g.mouseButton(false); // SET
    CHECK(h.settings.input.players[1].device == 0);
    h.g.key(GuiKey::Character, 't');
    CHECK_FALSE(h.settings.input.turbo30hz);
}

TEST_CASE("GUI OPTIONS: sliders recolor the GUI and track the pointer") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::GuiOptions);
    const auto [wx, wy] = h.g.windowPosition(WindowId::GuiOptions);
    h.g.mouseMoved(wx + 25 + 4 * 40 / 2, wy + 124); // R slider at 20
    h.g.mouseButton(true);
    CHECK(h.settings.gui.colors.backgroundR == 20);
    h.g.mouseMoved(wx + 25 + 4 * 30, wy + 60); // drag: the pointer sticks to the row
    h.g.render();
    CHECK(h.settings.gui.colors.backgroundR == 30);
    CHECK(h.g.mouseY() == wy + 124);
    h.g.mouseButton(false);

    clickIn(h.g, WindowId::GuiOptions, 90, 110); // TITLE
    h.g.key(GuiKey::Character, 'k');
    CHECK(h.settings.gui.effect == retroz::config::GuiEffect::Smoke);
    h.g.key(GuiKey::Character, 's');
    CHECK_FALSE(h.settings.gui.mouseShadow);
}

TEST_CASE("SAVE OPTIONS: +/- buttons step on press and stop at ZSNES's limits") {
    GuiHarness h;
    h.settings.saves.rewindStates = 98;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Saves);
    const auto [wx, wy] = h.g.windowPosition(WindowId::Saves);
    for (int i = 0; i < 3; ++i) {
        h.g.mouseMoved(wx + 176, wy + 20);
        h.g.mouseButton(true);
        h.g.mouseButton(false);
    }
    CHECK(h.settings.saves.rewindStates == 99);
    clickIn(h.g, WindowId::Saves, 30, 133); // ST0's box
    REQUIRE(h.g.waitingForBinding());
    h.g.bindingPressed(Binding::key(39));
    CHECK(h.settings.hotkeys[static_cast<std::size_t>(retroz::config::Hotkey::Slot0)] ==
          Binding::key(39));
}

TEST_CASE("SPEED OPTIONS: the emulation speed slider and AUTO FRAME RATE") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Speed);
    clickIn(h.g, WindowId::Speed, 7 + 2 * 40, 175);
    CHECK(h.settings.speed.emuSpeed == 40);
    h.g.key(GuiKey::Character, 'a');
    CHECK(h.settings.speed.frameskip == 1);
}

TEST_CASE("SETUP PATHS: click a box, type, Enter") {
    GuiHarness h;
    h.settings.paths.saves = "/sav";
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Paths);
    clickIn(h.g, WindowId::Paths, 100, 20);
    h.g.key(GuiKey::Backspace);
    type(h.g, "es");
    h.g.key(GuiKey::Enter);
    CHECK(h.settings.paths.saves == "/saes");
    type(h.g, "x"); // not editing any more
    CHECK(h.settings.paths.saves == "/saes");
}

TEST_CASE("VIDEO CONFIG: SET switches to the highlighted mode") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Video);
    clickIn(h.g, WindowId::Video, 20, 27 + 8 * 6 + 3); // FULLSCREEN DR F
    const auto [wx, wy] = h.g.windowPosition(WindowId::Video);
    h.g.mouseMoved(wx + 140, wy + 35);
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    CHECK(h.settings.video.mode == 5);
    CHECK(h.settings.video.previousFullscreen == 5);
}

TEST_CASE("video controls select filters, strengths and the native 6x preset") {
    using retroz::video::Filter;
    using retroz::video::Scanlines;
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Video);
    clickIn(h.g, WindowId::Video, 20, 27 + 8 * 5 + 3);
    h.g.key(GuiKey::Enter);
    CHECK(h.settings.video.mode == 7);
    CHECK(h.settings.video.previousWindowed == 7);

    h.g.key(GuiKey::Tab);
    clickIn(h.g, WindowId::Video, 130, 59);
    CHECK(h.settings.video.effects.filter == Filter::Hq2x);
    clickIn(h.g, WindowId::Video, 190, 70);
    CHECK(h.settings.video.effects.filter == Filter::Hq4x);
    clickIn(h.g, WindowId::Video, 120, 89);
    CHECK(h.settings.video.effects.scanlines == Scanlines::Half);
    CHECK(h.settings.video.effects.filter == Filter::None);
    clickIn(h.g, WindowId::Video, 20, 39);
    CHECK(h.settings.video.bilinear);
    CHECK(h.settings.video.effects.scanlines == Scanlines::Half);
    clickIn(h.g, WindowId::Video, 130, 39);
    CHECK(h.settings.video.effects.filter == Filter::Ntsc);
    CHECK(h.settings.video.effects.scanlines == Scanlines::None);
    CHECK_FALSE(h.settings.video.bilinear);
    clickIn(h.g, WindowId::Video, 130, 179);
    CHECK(h.settings.video.integerScale);
}

TEST_CASE("VIDEO's SHADER tab browses presets and edits their parameters") {
    retroz::test::TempDir folder;
    fs::create_directory(folder / "Presets");
    std::ofstream(folder / "Presets" / "CRT.SLANGP") << "shaders = 1";
    std::ofstream(folder / "Presets" / "ignore.txt") << "not a preset";

    GuiHarness h;
    h.host.shaderDir = folder.path();
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Video);
    clickIn(h.g, WindowId::Video, 131, 16);
    h.g.key(GuiKey::Enter); // LOAD PRESET
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Enter); // Presets directory
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Down); // ignore.txt isn't selectable
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.shaderLoads.size() == 1);
    CHECK(h.host.shaderLoads[0] == folder / "Presets" / "CRT.SLANGP");

    h.host.shaderParams.push_back({"MASK", "Mask strength", 2, 0, 4, 0.5, 2, 2});
    h.g.key(GuiKey::Right);
    CHECK(h.host.shaderParams[0].value == 2.5f);
    clickIn(h.g, WindowId::Video, 143, 173);
    CHECK(h.host.shaderParams[0].value == 4.0f);
    clickIn(h.g, WindowId::Video, 175, 172);
    CHECK(h.host.shaderParams[0].value == 2.0f);
    clickIn(h.g, WindowId::Video, 160, 190);
    CHECK(h.host.shaderSaves == 1);
    clickIn(h.g, WindowId::Video, 190, 35);
    REQUIRE(h.host.shaderLoads.size() == 2);
    CHECK(h.host.shaderLoads.back().empty());

    h.g.key(GuiKey::Enter);
    h.g.key(GuiKey::Escape);
    CHECK(h.g.isOpen(WindowId::Video)); // back from file list, not out of VIDEO
    h.settings.video.shaderPreset = "test.slangp";
    clickIn(h.g, WindowId::Video, 60, 16);
    clickIn(h.g, WindowId::Video, 130, 39); // NTSC and external presets are exclusive
    CHECK(h.settings.video.shaderPreset.empty());
}

TEST_CASE("CORE OPTIONS: arrows step a value through the host") {
    const retro_variable vars[] = {
        {"x_region", "Region; auto|ntsc|pal"}, {"x_speed", "Speed; 1|2"}, {nullptr, nullptr}};
    retroz::CoreOptions options;
    options.setFromVariables(vars);
    GuiHarness h;
    h.host.options = &options;
    h.host.core = "X";
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::CoreOptions);
    h.g.key(GuiKey::Right);
    CHECK(std::string(options.get("x_region")) == "ntsc");
    h.g.key(GuiKey::Left);
    h.g.key(GuiKey::Left);
    CHECK(std::string(options.get("x_region")) == "pal");
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Enter);
    CHECK(std::string(options.get("x_speed")) == "2");
    CHECK(h.host.coreOptionChanges.size() == 4);
}

TEST_CASE("CORE OPTIONS: categories are headings the cursor skips; restarts are announced") {
    retroz::test::V2Options v2;
    retroz::CoreOptions options;
    options.setFromV2(v2.v2());
    REQUIRE(options.categories().size() == 2);
    GuiHarness h;
    h.host.options = &options;
    h.host.core = "Dolphin";
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::CoreOptions);

    // Uncategorized first, then each category under its heading.
    gui::DisplayList list;
    h.g.setTheme(std::make_unique<gui::RecordingTheme>(list));
    h.g.render();
    std::vector<std::pair<std::string, gui::Ink>> texts;
    for (const auto& op : list.ops) {
        if (const auto* t = std::get_if<gui::ops::Text>(&op); t && t->y >= 30 && t->y < 166) {
            texts.emplace_back(t->text, t->ink);
        }
    }
    const std::vector<std::string> expected{
        "CPU Core",        "JIT64",    "Graphics", "Internal Resolution", "1x Native",
        "Widescreen Hack", "disabled", "Wii",      "Sensor Bar Position", "bottom"};
    REQUIRE(texts.size() == expected.size());
    for (std::size_t i = 0; i < texts.size(); ++i) CHECK(texts[i].first == expected[i]);
    CHECK(texts[2].second == gui::Ink::Heading);
    CHECK(texts[7].second == gui::Ink::Heading);
    h.g.themeChanged();

    // Changing an option whose help asks for a restart says how to apply it.
    h.g.key(GuiKey::Right);
    CHECK(std::string(options.get("dolphin_cpu_core")) == "Interpreter");
    CHECK(h.g.message() == "LOAD THE GAME AGAIN FOR THIS TO TAKE EFFECT.");
    // Down skips the "Graphics" heading.
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Right);
    CHECK(std::string(options.get("dolphin_efb_scale")) == "2");
    // ...and the "Wii" one.
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Right);
    CHECK(std::string(options.get("dolphin_sensor_bar")) == "top");
    // Up comes back over it.
    h.g.key(GuiKey::Up);
    h.g.key(GuiKey::Right);
    CHECK(std::string(options.get("dolphin_widescreen_hack")) == "enabled");
}

TEST_CASE("VIDEO's 3D tab sets the loaded core's internal resolution") {
    // PPSSPP, which has no list of settings of its own (systems::videoOptions).
    const retro_variable vars[] = {{"ppsspp_internal_resolution", "Resolution; 1|2|3"},
                                   {nullptr, nullptr}};
    retroz::CoreOptions options;
    options.setFromVariables(vars);
    GuiHarness h;
    h.host.options = &options;
    h.host.core = "PPSSPP";
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Video);
    // Tab cycles MODES, FILTERS and 3D.
    h.g.key(GuiKey::Tab);
    h.g.key(GuiKey::Tab);
    // Down and Up step the value, and stop at the ends.
    h.g.key(GuiKey::Down);
    CHECK(std::string(options.get("ppsspp_internal_resolution")) == "2");
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Down);
    CHECK(std::string(options.get("ppsspp_internal_resolution")) == "3");
    h.g.key(GuiKey::Up);
    CHECK(std::string(options.get("ppsspp_internal_resolution")) == "2");
    // A click on a row picks it (the first choice is at row 42).
    clickIn(h.g, WindowId::Video, 30, 42 + 2);
    CHECK(std::string(options.get("ppsspp_internal_resolution")) == "1");
    // It goes through the host, like CORE OPTIONS, so it's remembered for the core.
    CHECK(h.host.coreOptionChanges.size() == 4);
    CHECK(h.host.coreOptionChanges.back() ==
          std::pair<std::string, std::string>{"ppsspp_internal_resolution", "1"});

    // A core without one of the known options: nothing to set.
    retroz::CoreOptions none;
    h.host.options = &none;
    h.g.key(GuiKey::Down);
    CHECK(h.host.coreOptionChanges.size() == 4);
}

TEST_CASE("VIDEO's 3D tab lists Dolphin's video settings") {
    retroz::CoreOptions options;
    retroz::test::setDolphinVideoOptions(options);
    GuiHarness h;
    h.host.options = &options;
    h.host.core = "dolphin-emu";
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Video);
    h.g.key(GuiKey::Tab);
    h.g.key(GuiKey::Tab);
    const auto value = [&](const char* key) { return std::string(options.get(key)); };
    // APPLY does nothing while nothing waits for it.
    h.g.key(GuiKey::Enter);
    CHECK(h.host.reloads == 0);

    // The first row is the preset. The next one after DEFAULT is FAST, then BALANCED.
    h.g.key(GuiKey::Right);
    CHECK(value("dolphin_efb_scale") == "2");
    h.g.key(GuiKey::Right);
    CHECK(value("dolphin_efb_scale") == "4");
    CHECK(value("dolphin_max_anisotropy") == "4");
    CHECK(value("dolphin_shader_compilation_mode") == "2");
    h.g.key(GuiKey::Left);
    h.g.key(GuiKey::Left);
    CHECK(value("dolphin_efb_scale") == "1");
    CHECK(value("dolphin_max_anisotropy") == "0");

    CHECK(value("retroz_renderer") == "vulkan"); // the default, in every preset

    // With Vulkan the resolution waits for APPLY, until it is back at what the game has.
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Right);
    CHECK(value("dolphin_efb_scale") == "2");
    h.g.key(GuiKey::Enter);
    CHECK(h.host.reloads == 1);
    h.g.key(GuiKey::Left);
    h.g.key(GuiKey::Enter);
    CHECK(h.host.reloads == 1);
    // So does the renderer.
    h.g.key(GuiKey::Up);
    h.g.key(GuiKey::Left); // wraps
    CHECK(value("retroz_renderer") == "opengl");
    h.g.key(GuiKey::Enter);
    CHECK(h.host.reloads == 2);
    // The APPLY button does the same.
    clickIn(h.g, WindowId::Video, 200, 190);
    CHECK(h.host.reloads == 3);
    // Back at what the game was loaded with, nothing waits.
    h.g.key(GuiKey::Right);
    CHECK(value("retroz_renderer") == "vulkan");
    h.g.key(GuiKey::Enter);
    CHECK(h.host.reloads == 3);

    // The cursor stops at both ends, and the list scrolls to it.
    h.g.key(GuiKey::End);
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Right);
    CHECK(value("dolphin_vertex_rounding") == "enabled");
}

TEST_CASE("ABOUT: the buttons open the project's pages") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::About);
    const auto [wx, wy] = h.g.windowPosition(WindowId::About);
    h.g.mouseMoved(wx + 120, wy + 25);
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    REQUIRE(h.host.urls.size() == 1);
    CHECK(h.host.urls[0].find("github.com") != std::string::npos);
}

TEST_CASE("windows keep their place when SAVE GUI WIN POS is on") {
    GuiHarness h;
    h.settings.gui.saveWindowPositions = true;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::About);
    const auto [wx, wy] = h.g.windowPosition(WindowId::About);
    h.g.mouseMoved(wx + 50, wy + 5);
    h.g.mouseButton(true);
    h.g.mouseMoved(wx + 60, wy + 25);
    h.g.mouseButton(false);
    h.g.key(GuiKey::Escape);
    h.g.openWindow(WindowId::About);
    CHECK(h.g.windowPosition(WindowId::About) == std::pair{wx + 10, wy + 20});
    CHECK(h.settings.gui.windowX[static_cast<std::size_t>(WindowId::About)] == wx + 10);

    h.settings.gui.saveWindowPositions = false;
    h.g.key(GuiKey::Escape);
    h.g.openWindow(WindowId::About);
    CHECK(h.g.windowPosition(WindowId::About) == std::pair{wx, wy});
}

TEST_CASE("GAME > SAVE STATE and OPEN STATE ask first, as ZSNES's STATE CONFIRM") {
    GuiHarness h;
    const retroz::video::Frame game{256, 224, std::vector<std::uint32_t>(256u * 224u, 0xFF000000u)};
    h.g.open(&game, true);
    h.g.key(GuiKey::Character, 's');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.windows() == std::vector{WindowId::StateConfirm});
    CHECK_FALSE(h.g.stateConfirmLoads());
    h.g.key(GuiKey::Enter); // NO is preselected
    CHECK(h.host.stateSaves == 0);
    CHECK(h.g.windows().empty());

    h.g.key(GuiKey::Character, 'o');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.windows() == std::vector{WindowId::StateConfirm});
    CHECK(h.g.stateConfirmLoads());
    h.g.key(GuiKey::Character, 'y');
    CHECK(h.host.stateLoads == 1);
    CHECK(h.g.openMenu() == MenuId::None); // YES doesn't reopen the menu

    h.g.open(&game, true);
    h.g.key(GuiKey::Character, 's');
    h.g.key(GuiKey::Enter);
    clickIn(h.g, WindowId::StateConfirm, 30, 35); // YES fires on release
    CHECK(h.host.stateSaves == 1);
    CHECK(h.g.windows().empty());
}

TEST_CASE("GAME > PICK STATE: radio buttons, slot level and keys") {
    GuiHarness h;
    const retroz::video::Frame game{256, 224, std::vector<std::uint32_t>(256u * 224u, 0xFF000000u)};
    h.g.open(&game, true);
    h.g.key(GuiKey::Character, 'p');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.windows() == std::vector{WindowId::ChooseSave});

    clickIn(h.g, WindowId::ChooseSave, 74, 47); // the radio button for 8
    CHECK(h.host.slot == 8);
    clickIn(h.g, WindowId::ChooseSave, 97, 62); // + slot level
    CHECK(h.host.slot == 18);
    h.g.key(GuiKey::Right); // 8 -> 9
    CHECK(h.host.slot == 19);
    h.g.key(GuiKey::Right); // wraps within the row: 9 -> 5
    CHECK(h.host.slot == 15);
    h.g.key(GuiKey::Up); // the other row
    CHECK(h.host.slot == 10);
    h.g.key(GuiKey::Character, '3');
    CHECK(h.host.slot == 13);
    h.g.key(GuiKey::PageDown);
    CHECK(h.host.slot == 3);
    h.g.key(GuiKey::PageDown); // stays on level 0
    CHECK(h.host.slot == 3);
    for (int i = 0; i < 12; ++i) {
        clickIn(h.g, WindowId::ChooseSave, 108, 62); // - stops at 0
    }
    CHECK(h.host.slot == 3);
    h.g.key(GuiKey::Enter);
    CHECK(h.g.windows().empty());
    CHECK(h.g.openMenu() == MenuId::Game);
}

TEST_CASE("CHEAT > ADD CODE: type a code and description, Enter adds it; the list toggles it") {
    GuiHarness h;
    const retroz::video::Frame game{256, 224, std::vector<std::uint32_t>(256u * 224u, 0xFF000000u)};
    h.g.open(&game, true);
    h.g.mouseMoved(110, 5); // CHEAT
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    h.g.key(GuiKey::Character, 'a');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.windows() == std::vector{WindowId::Cheat});
    auto& cheat = static_cast<gui::CheatScreen&>(h.g.screen(WindowId::Cheat));
    CHECK(cheat.focus() == 1); // ADD CODE starts in the code box
    type(h.g, "c2a6-d4dd");
    h.g.key(GuiKey::Enter);
    CHECK(cheat.focus() == 2);
    type(h.g, "Lives");
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.cheatList.size() == 1);
    CHECK(h.host.cheatList[0].code == "C2A6-D4DD");
    CHECK(h.host.cheatList[0].description == "Lives");
    CHECK(h.host.cheatChanges == 1);

    clickIn(h.g, WindowId::Cheat, 50, 30); // the list takes the keyboard
    CHECK(cheat.focus() == 0);
    h.g.key(GuiKey::Character, 't');
    CHECK_FALSE(h.host.cheatList[0].enabled);
    h.g.key(GuiKey::Character, 's');
    CHECK(h.host.cheatSaves == 1);
    h.g.key(GuiKey::Character, 'a');
    CHECK(h.settings.cheats.autoLoad);
    clickIn(h.g, WindowId::Cheat, 20, 118); // REMOVE
    CHECK(h.host.cheatList.empty());

    // retroZ: codes are checked for the running system; a bad one isn't added.
    h.g.setGameInfo({"Mupen64Plus-Next", "", "", "Nintendo 64", retroz::systems::SystemId::N64});
    clickIn(h.g, WindowId::Cheat, 100, 133); // the code box
    REQUIRE(cheat.focus() == 1);
    type(h.g, "C2A6-D4DD");
    h.g.key(GuiKey::Enter);
    h.g.key(GuiKey::Enter);
    CHECK(h.host.cheatList.empty());
    CHECK(h.g.message() == "INVALID CODE.");
    CHECK(cheat.focus() == 1);
    for (int i = 0; i < 9; ++i) h.g.key(GuiKey::Backspace);
    type(h.g, "8033b21e 0064+8033B21F 0064"); // longer than ZSNES's 14 characters
    h.g.key(GuiKey::Enter);
    h.g.key(GuiKey::Enter); // no description: the code's type
    REQUIRE(h.host.cheatList.size() == 1);
    CHECK(h.host.cheatList[0].code == "8033B21E 0064+8033B21F 0064");
    CHECK(h.host.cheatList[0].description == "GAMESHARK");
}

TEST_CASE("CHEAT > SEARCH: exact search, view and add a RAM cheat") {
    GuiHarness h;
    h.host.ram = {5, 7, 5, 1, 5, 0, 0, 0};
    const retroz::video::Frame game{256, 224, std::vector<std::uint32_t>(256u * 224u, 0xFF000000u)};
    h.g.open(&game, true);
    h.g.openWindow(WindowId::CheatSearch);
    auto& search = static_cast<gui::CheatSearchScreen&>(h.g.screen(WindowId::CheatSearch));
    h.g.key(GuiKey::Enter); // START: 1 byte, decimal, exact
    REQUIRE(search.mode() == 1);
    type(h.g, "5");
    h.g.key(GuiKey::Enter);
    CHECK(h.host.search.count() == 3);
    CHECK(h.host.search.waiting()); // "NOW RETURN TO YOUR GAME"

    h.host.ram = {5, 7, 6, 1, 5, 0, 0, 0};
    h.g.open(&game, true); // back from the game
    CHECK_FALSE(h.host.search.waiting());
    type(h.g, "5");
    h.g.key(GuiKey::Enter);
    CHECK(h.host.search.results(0, 10) == std::vector<std::uint32_t>{0, 4});

    h.g.open(&game, true);
    h.g.key(GuiKey::Character, 'v');
    REQUIRE(search.mode() == 2);
    h.g.key(GuiKey::Down);
    h.g.key(GuiKey::Enter); // ADD for the second result
    REQUIRE(search.mode() == 3);
    type(h.g, "99");
    h.g.key(GuiKey::Tab);
    type(h.g, "Max");
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.cheatList.size() == 1);
    CHECK(h.host.cheatList[0].ram);
    CHECK(h.host.cheatList[0].address == 0x7E0004);
    CHECK(h.host.cheatList[0].value == 99);
    CHECK(h.host.cheatList[0].description == "Max");
    CHECK(search.mode() == 2);
}

TEST_CASE("CONFIG > BIOS opens the BIOS window after CORE OPTS") {
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.mouseMoved(70, 5); // CONFIG
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    h.g.key(GuiKey::Character, 'b');
    h.g.key(GuiKey::Enter);
    CHECK(h.g.windows() == std::vector{WindowId::Bios});
}

TEST_CASE("DISC SYSTEM loads a disc as the system the player picks") {
    using retroz::systems::SystemId;
    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    const std::filesystem::path disc = "/games/Disc.chd";
    const auto choices = retroz::systems::identifyFile("missing.chd", "chd").choices;
    REQUIRE(choices.size() == 7);

    // The keyboard. A game that doesn't load leaves the Load window open.
    h.host.loadResult = false;
    h.g.askDiscSystem(disc, choices);
    REQUIRE(h.g.isOpen(WindowId::DiscSystem));
    h.g.key(GuiKey::Up);
    for (std::size_t i = 0; i < choices.size(); ++i) h.g.key(GuiKey::Down); // stays on the last
    h.g.key(GuiKey::Enter);
    REQUIRE(h.host.discLoads.size() == 1);
    CHECK(h.host.discLoads[0] == std::pair{disc, SystemId::PCECD});
    CHECK(h.g.windows() == std::vector{WindowId::Load});
    CHECK(h.settings.recent.games[0].empty());

    // A double click, from the top of the list again.
    h.host.loadResult = true;
    h.g.askDiscSystem(disc, choices);
    clickIn(h.g, WindowId::DiscSystem, 20, 60); // the second row
    CHECK(h.host.discLoads.size() == 1);
    clickIn(h.g, WindowId::DiscSystem, 20, 53); // the first: not a double click
    CHECK(h.host.discLoads.size() == 1);
    clickIn(h.g, WindowId::DiscSystem, 20, 53);
    REQUIRE(h.host.discLoads.size() == 2);
    CHECK(h.host.discLoads[1].second == SystemId::PSX);
    CHECK(h.g.windows().empty());
    CHECK(h.settings.recent.games[0].file == "Disc.chd");

    // The LOAD button; and Esc loads nothing.
    h.g.askDiscSystem(disc, choices);
    clickIn(h.g, WindowId::DiscSystem, 170, 110);
    CHECK(h.host.discLoads.size() == 3);
    h.g.askDiscSystem(disc, choices);
    h.g.key(GuiKey::Escape);
    CHECK_FALSE(h.g.isOpen(WindowId::DiscSystem));
    CHECK(h.host.discLoads.size() == 3);
}

TEST_CASE("GAME > DISC is there for games with discs: pick a disc, open the tray") {
    GuiHarness h;
    const retroz::video::Frame game{256, 224, std::vector<std::uint32_t>(256u * 224u, 0xFF000000u)};
    h.g.open(&game, true);
    CHECK(h.g.menuBar().menu(MenuId::Game).items[7].state == gui::ItemState::Disabled);
    h.host.discs = {"Disc One", "Disc Two"};
    h.g.open(&game, true);
    REQUIRE(h.g.menuBar().menu(MenuId::Game).items[7].state == gui::ItemState::Normal);
    h.g.key(GuiKey::Character, 'd');
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.windows() == std::vector{WindowId::Disc});
    clickIn(h.g, WindowId::Disc, 14, 39); // the second disc's radio button
    CHECK(h.host.disc == 1);
    clickIn(h.g, WindowId::Disc, 150, 93); // OPEN TRAY
    CHECK(h.host.tray);
    h.g.key(GuiKey::Character, 'c');
    CHECK_FALSE(h.host.tray);
    // QUIT moved down a row and still answers to Q.
    h.g.closeWindow(WindowId::Disc);
    h.g.open(&game, true);
    h.g.key(GuiKey::Character, 'q');
    h.g.key(GuiKey::Enter);
    CHECK(h.host.quits == 1);
}

TEST_CASE("LOAD GAME can select a second Sufami cartridge and a Super Game Boy game") {
    retroz::test::TempDir dir;
    std::ofstream(dir / "Pocket.gb") << "probe";
    std::ofstream(dir / "Turbo.st") << "probe";
    GuiHarness h;
    h.host.canLink = true;
    h.settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    clickIn(h.g, WindowId::Load, 138, 158);
    CHECK(h.host.superGameBoy(dir / "Pocket.gb"));
    CHECK(h.host.loads.empty());
    h.g.key(GuiKey::Down);
    clickIn(h.g, WindowId::Load, 195, 159);
    REQUIRE(h.host.linked.size() == 1);
    CHECK(h.host.linked.front() == dir / "Turbo.st");
    CHECK_FALSE(h.g.isOpen(WindowId::Load));
}

TEST_CASE("NETPLAY menu opens direct Internet controls for hosting and joining") {
    GuiHarness h;
    h.host.supportsNetplay = true;
    h.g.open(nullptr, true);
    h.g.mouseMoved(162, 8);
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    h.g.key(GuiKey::Enter);
    REQUIRE(h.g.isOpen(WindowId::NetPlay));
    clickIn(h.g, WindowId::NetPlay, 118, 49);
    clickIn(h.g, WindowId::NetPlay, 25, 68);
    CHECK(h.host.playingNetplay);
    CHECK(h.host.hostedNetplay);
    CHECK(h.host.netplayDelay == 3);
    h.g.openWindow(WindowId::Cheat);
    CHECK_FALSE(h.g.isOpen(WindowId::Cheat));
    clickIn(h.g, WindowId::NetPlay, 35, 68);
    REQUIRE_FALSE(h.host.playingNetplay);
    clickIn(h.g, WindowId::NetPlay, 17, 30);
    for (int i = 0; i < 9; ++i) h.g.key(GuiKey::Backspace);
    type(h.g, "example.local:46920");
    h.g.key(GuiKey::Enter);
    clickIn(h.g, WindowId::NetPlay, 75, 68);
    CHECK(h.host.playingNetplay);
    CHECK_FALSE(h.host.hostedNetplay);
    CHECK(h.host.netplayAddress == "example.local:46920");
}
