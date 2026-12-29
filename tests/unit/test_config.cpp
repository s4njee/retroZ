#include "TestUtil.h"
#include "config/Ini.h"
#include "config/Settings.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>

#include <fstream>
#include <string>

using retroz::config::ConfigFile;
using retroz::config::Ini;
using retroz::config::Settings;
using retroz::input::Binding;

TEST_CASE("portable settings resolve paths after the install moves") {
    namespace fs = std::filesystem;
    namespace platform = retroz::platform;
    const retroz::test::TempDir temp;
    const auto original = temp / "original";
    const auto moved = temp / "moved";
    const auto cfg = fs::path("data/retroz.cfg");
    const auto external = platform::pathToUtf8(temp / "outside" / "roms");
    Settings before;
    before.paths.saves = platform::pathToUtf8(original / "data/saves");
    before.paths.states = platform::pathToUtf8(original / "data/states");
    before.paths.bios = "data/system";
    before.paths.cores = external;
    before.video.shaderPreset = platform::pathToUtf8(original / "data/shaders/test.slangp");
    before.load.dir = platform::pathToUtf8(original / "games");
    before.recent.games[0] = {"Game", before.load.dir, "game.nes"};
    before.recent.games[1] = {"External game", external, "other.nes"};
    before.library.folders = {platform::pathToUtf8(original / "games"), external};
    before.discSystems.emplace(platform::pathToUtf8(original / "games/title.cue"), "psx");
    REQUIRE(ConfigFile(original / cfg, original).save(before).empty());
    CHECK(platform::portableStoredPath(original / "games", original) == fs::path("games"));
    CHECK(platform::portableStoredPath(temp / "original-other/title.cue", original).is_absolute());
    fs::rename(original, moved);

    Settings after;
    ConfigFile(moved / cfg, moved).load(after);
    CHECK(platform::pathFromUtf8(after.paths.saves) == moved / "data/saves");
    CHECK(platform::pathFromUtf8(after.paths.states) == moved / "data/states");
    CHECK(platform::pathFromUtf8(after.paths.bios) == moved / "data/system");
    CHECK(after.paths.cores == external);
    CHECK(platform::pathFromUtf8(after.video.shaderPreset) == moved / "data/shaders/test.slangp");
    CHECK(platform::pathFromUtf8(after.load.dir) == moved / "games");
    CHECK(after.recent.games[0].dir == after.load.dir);
    CHECK(after.recent.games[0].file == "game.nes");
    CHECK(after.recent.games[1] == before.recent.games[1]);
    REQUIRE(after.library.folders.size() == 2);
    CHECK(platform::pathFromUtf8(after.library.folders.front()) == moved / "games");
    CHECK(after.library.folders.back() == external);
    const auto discKey = platform::pathToUtf8((moved / "games/title.cue").lexically_normal());
    CHECK(after.discSystems.at(discKey) == "psx");
}

TEST_CASE("Ini parses sections, keys and comments, case-insensitively") {
    std::vector<std::string> warnings;
    const Ini ini = Ini::parse("\xEF\xBB\xBF; comment\n"
                               "top = 1\n"
                               "[GUI]\n"
                               "  Snow =  1  \n"
                               "# another comment\n"
                               "path = C:\\Games\\SNES = fun\n"
                               "garbage line\n"
                               "[broken\n",
                               &warnings);
    CHECK(ini.get("", "top") == "1");
    CHECK(ini.get("gui", "snow") == "1");
    CHECK(ini.get("Gui", "SNOW") == "1");
    CHECK(ini.get("gui", "path") == "C:\\Games\\SNES = fun"); // only the first '=' splits
    CHECK_FALSE(ini.get("gui", "missing"));
    REQUIRE(warnings.size() == 2);
    CHECK(warnings[0].starts_with("line 7"));
    CHECK(warnings[1].starts_with("line 8"));
}

TEST_CASE("Ini round-trips through serialize, keeping order") {
    Ini ini;
    ini.set("b", "x", "1");
    ini.set("a", "y", "two words");
    ini.set("b", "z", "");
    ini.set("b", "x", "3"); // replaces in place
    const std::string text = ini.serialize("header line");
    CHECK(text == "; header line\n\n[b]\nx = 3\nz = \n\n[a]\ny = two words\n");
    const Ini back = Ini::parse(text);
    CHECK(back.get("b", "x") == "3");
    CHECK(back.get("b", "z") == "");
    CHECK(back.get("a", "y") == "two words");
}

TEST_CASE("Ini::merge lets later layers win") {
    Ini global = Ini::parse("[gui]\nsnow = 1\neffect = 1\n");
    global.merge(Ini::parse("[gui]\nsnow = 0\n[load]\ndir = /roms\n"));
    CHECK(global.get("gui", "snow") == "0");
    CHECK(global.get("gui", "effect") == "1");
    CHECK(global.get("load", "dir") == "/roms");
}

TEST_CASE("default settings are ZSNES 1.51's") {
    const Settings s;
    CHECK(s.gui.colors.backgroundR == 15);
    CHECK(s.gui.colors.backgroundB == 31);
    CHECK(s.gui.colors.windowB == 25);
    CHECK(s.gui.effect == retroz::config::GuiEffect::Snow);
    CHECK(s.gui.mouseShadow);
    CHECK(s.gui.escToMenu);
    CHECK(s.gui.filteredGui);
    CHECK_FALSE(s.gui.saveWindowPositions);
    CHECK(s.input.turbo30hz);
    CHECK_FALSE(s.input.allowOpposite);
    CHECK(s.speed.emuSpeed == 29);
    CHECK(s.speed.maxSkip == 9);
    CHECK(s.speed.ffRatio == 8);
    CHECK(s.saves.rewindStates == 8);
    CHECK(s.saves.rewindFrames == 15);
    CHECK(s.hotkeys[static_cast<std::size_t>(retroz::config::Hotkey::SaveState)] ==
          Binding::key(59)); // F2
}

TEST_CASE("settings survive a round trip through INI") {
    Settings s;
    s.gui.colors.titleG = 42;
    s.gui.effect = retroz::config::GuiEffect::Smoke;
    s.gui.windowX[3] = -12;
    s.load.dir = "/mnt/roms/snes";
    s.recent.games[0] = {"Super Mario World", "/mnt/roms", "smw.sfc"};
    s.recent.freeze = true;
    s.input.players[1].device = 0;
    s.input.players[0][retroz::config::Control::TurboA] = Binding::button(1, 3);
    s.input.players[0][retroz::config::Control::Up] = Binding::axis(0, 1, true);
    s.input.players[0][retroz::config::Control::RightStickLeft] = Binding::button(0, 2);
    s.input.players[2].coreDevice = 0x205; // Dolphin's Wii Remote + Nunchuk
    s.sound.volume = 37;
    s.video.mode = 5;
    s.coreOptions["snes9x"]["snes9x_region"] = "pal";
    s.discSystems["/games/A disc; #1 = caf\xC3\xA9.chd"] = "psp";
    s.discSystems["/games/B.iso"] = "gamecube";

    Settings back;
    const auto warnings = retroz::config::apply(retroz::config::toIni(s), back);
    CHECK(warnings.empty());
    CHECK(back.gui.colors.titleG == 42);
    CHECK(back.gui.effect == retroz::config::GuiEffect::Smoke);
    CHECK(back.gui.windowX[3] == -12);
    CHECK(back.load.dir == "/mnt/roms/snes");
    CHECK(back.recent.games[0] == s.recent.games[0]);
    CHECK(back.recent.freeze);
    CHECK(back.input.players[1].device == 0);
    CHECK(back.input.players[2].coreDevice == 0x205);
    CHECK(retroz::config::toIni(s).serialize().find("right_stick_left = ") != std::string::npos);
    CHECK(back.input.players == s.input.players);
    CHECK(back.sound.volume == 37);
    CHECK(back.video.mode == 5);
    CHECK(back.coreOptions["snes9x"]["snes9x_region"] == "pal");
    CHECK(back.discSystems == s.discSystems);
}

TEST_CASE("a bad value keeps the default for that key only, with a warning") {
    Settings s;
    const auto warnings = retroz::config::apply(Ini::parse("[gui]\n"
                                                           "background_r = 99\n"
                                                           "background_g = abc\n"
                                                           "title_r = 5\n"
                                                           "[sound]\nvolume = -1\n"
                                                           "[player1]\nup = keyboard 5\n"),
                                                s);
    CHECK(warnings.size() == 4);
    CHECK(s.gui.colors.backgroundR == 15);
    CHECK(s.gui.colors.backgroundG == 10);
    CHECK(s.gui.colors.titleR == 5);
    CHECK(s.sound.volume == 100);
    CHECK(s.input.players[0][retroz::config::Control::Up] == Binding::key(82));
}

TEST_CASE("ConfigFile saves and loads, and overlays later files") {
    retroz::test::TempDir dir;
    const ConfigFile file(dir / "retroz.cfg");
    Settings s;
    s.gui.mouseShadow = false;
    s.load.dir = "/roms";
    REQUIRE(file.save(s).empty());

    Settings loaded;
    file.load(loaded);
    CHECK_FALSE(loaded.gui.mouseShadow);
    CHECK(loaded.load.dir == "/roms");

    std::ofstream(dir / "game.cfg") << "[gui]\nmouse_shadow = 1\n";
    ConfigFile::overlay(dir / "game.cfg", loaded);
    CHECK(loaded.gui.mouseShadow);
    CHECK(loaded.load.dir == "/roms");

    Settings missing;
    ConfigFile(dir / "nope.cfg").load(missing); // no file: defaults stay
    CHECK(missing.gui.mouseShadow);
}

TEST_CASE("system input profiles override only changed fields and can be reset") {
    using retroz::config::Control;
    retroz::test::TempDir dir;
    Settings global;
    auto gba = global.input;
    const ConfigFile profile(dir / "systems" / "gba.cfg");
    REQUIRE(profile.saveInputProfile(gba, &global.input).empty());
    CHECK_FALSE(std::filesystem::exists(profile.path()));

    gba.players[0][Control::L] = {}; // clearing an inherited key must survive serialization
    REQUIRE(profile.saveInputProfile(gba, &global.input).empty());
    Settings layered = global;
    layered.input.players[0][Control::R] = Binding::key(5);
    profile.load(layered);
    CHECK(layered.input.players[0][Control::L].empty());
    CHECK(layered.input.players[0][Control::R] == Binding::key(5));

    REQUIRE(profile.saveInputProfile(global.input, &global.input).empty());
    layered = global;
    profile.load(layered);
    CHECK(layered.input.players[0] == global.input.players[0]);
}

TEST_CASE("video settings preserve legacy fullscreen IDs and enable new filters") {
    Settings settings;
    using retroz::video::Filter;
    using retroz::video::Scanlines;
    const auto warnings = retroz::config::apply(
        Ini::parse("[video]\nmode = 6\nscanlines = 1\nfilter = 6\ngamma = 12\nadaptive_sync = 0\n"),
        settings);
    CHECK(warnings.empty());
    CHECK(retroz::config::kVideoModes[6].stretch);
    CHECK(retroz::config::kVideoModes[6].scale == 0);
    CHECK(settings.video.mode == 6);
    CHECK(settings.video.effects.scanlines == Scanlines::Full);
    CHECK(settings.video.effects.filter == Filter::Hq4x);
    CHECK(settings.video.effects.gamma == 12);
    CHECK_FALSE(settings.video.adaptiveSync);
    const auto saved = retroz::config::toIni(settings);
    CHECK(saved.get("video", "scanlines") == "1");
    CHECK(saved.get("video", "gamma") == "12");
}

TEST_CASE("bindings serialize, parse and name themselves like ZSNES") {
    for (const Binding& b :
         {Binding{}, Binding::key(4), Binding::button(0, 0), Binding::button(3, 10),
          Binding::axis(1, 1, true), Binding::axis(0, 4, false)}) {
        const auto parsed = Binding::parse(b.serialize());
        REQUIRE(parsed);
        CHECK(*parsed == b);
    }
    CHECK_FALSE(Binding::parse("pad 0 button 1"));
    CHECK_FALSE(Binding::parse("key"));
    CHECK_FALSE(Binding::parse("pad 1 axis 1 *"));

    CHECK(Binding{}.shortName() == "---");
    CHECK(Binding::key(41).shortName() == "ESC");          // SDL_SCANCODE_ESCAPE
    CHECK(Binding::key(4).shortName() == " A ");           // SDL_SCANCODE_A
    CHECK(Binding::key(82).shortName() == "UP ");          // SDL_SCANCODE_UP
    CHECK(Binding::key(229).shortName() == "RSH");         // SDL_SCANCODE_RSHIFT
    CHECK(Binding::key(58).shortName() == "F1 ");          // SDL_SCANCODE_F1
    CHECK(Binding::key(67).shortName() == "F10");          // SDL_SCANCODE_F10
    CHECK(Binding::button(0, 0).shortName() == "1A ");     // pad 1, south
    CHECK(Binding::axis(1, 1, true).shortName() == "2LU"); // pad 2, left stick up
}

TEST_CASE("the GUI theme and its options are stored by name") {
    using namespace retroz::config;
    const Settings defaults;
    CHECK(defaults.gui.theme == GuiTheme::Zsnes);
    CHECK(defaults.gui.blackbirdMode == ThemeMode::Dark);
    CHECK(defaults.gui.blackbirdAccent == ThemeAccent::Amber);
    CHECK(defaults.gui.win32Scheme == Win32Scheme::Windows2000);
    CHECK_FALSE(defaults.gui.win32SystemColors);

    Settings s;
    s.gui.theme = GuiTheme::Win32;
    s.gui.blackbirdMode = ThemeMode::System;
    s.gui.blackbirdAccent = ThemeAccent::Blue;
    s.gui.win32Scheme = Win32Scheme::Windows98;
    s.gui.win32SystemColors = true;
    const Ini ini = toIni(s);
    CHECK(ini.get("gui", "theme") == "win32");
    CHECK(ini.get("gui", "blackbird_mode") == "system");
    CHECK(ini.get("gui", "blackbird_accent") == "blue");
    CHECK(ini.get("gui", "win32_scheme") == "98");

    Settings back;
    CHECK(apply(ini, back).empty());
    CHECK(back.gui.theme == GuiTheme::Win32);
    CHECK(back.gui.blackbirdMode == ThemeMode::System);
    CHECK(back.gui.blackbirdAccent == ThemeAccent::Blue);
    CHECK(back.gui.win32Scheme == Win32Scheme::Windows98);
    CHECK(back.gui.win32SystemColors);

    Settings bad;
    const auto warnings = apply(Ini::parse("[gui]\ntheme = aqua\n"), bad);
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0] == "[gui] theme = 'aqua' isn't one of zsnes, blackbird, win32; using the "
                         "default");
    CHECK(bad.gui.theme == GuiTheme::Zsnes);
}

TEST_CASE("the global shader preset preserves its UTF-8 path and spaces") {
    retroz::test::TempDir temp;
    const ConfigFile config(temp / "retroz.ini");
    Settings s;
    s.video.shaderPreset = "/shaders/Café CRT/profile.slangp";
    REQUIRE(config.save(s).empty());
    Settings loaded;
    config.load(loaded);
    CHECK(loaded.video.shaderPreset == s.video.shaderPreset);
}

TEST_CASE("Super Game Boy preferences round-trip for individual content paths") {
    Settings expected;
    expected.superGameBoyGames.insert("/games/A title.gb");
    expected.superGameBoyGames.insert("/games/Other title.gbc");
    const auto bytes = retroz::config::toIni(expected).serialize();
    Settings loaded;
    CHECK(retroz::config::apply(retroz::config::Ini::parse(bytes), loaded).empty());
    CHECK(loaded.superGameBoyGames == expected.superGameBoyGames);
}
