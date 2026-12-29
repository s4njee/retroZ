#include "config/Settings.h"

#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <charconv>
#include <format>

namespace retroz::config {
namespace {

template <typename Input, typename V>
void visitInput(Input& in, V& v) {
    v.boolean("input", "game_specific", in.gameSpecific);
    v.boolean("input", "allow_opposite", in.allowOpposite);
    v.boolean("input", "turbo_30hz", in.turbo30hz);
    v.boolean("input", "swap_12_and_34", in.swap12and34);
    v.integer("input", "analog_deadzone", in.deadzone, 0, 90);
    v.integer("input", "analog_sensitivity", in.sensitivity, 50, 200);
    v.boolean("input", "keyboard_stick", in.keyboardStick);
    v.binding("input", "walk", in.walk);
    v.boolean("input", "rumble", in.rumble);
    for (std::size_t n = 0; n < kPlayers; ++n) {
        auto& player = in.players[n];
        const std::string section = std::format("player{}", n + 1);
        v.integer(section, "device", player.device, 0, 1);
        v.integer(section, "core_device", player.coreDevice, 0, 0xFFFF);
        for (std::size_t c = 0; c < kControlCount; ++c) {
            v.binding(section, controlKey(static_cast<Control>(c)), player.keys[c]);
        }
    }
}

// Visits every setting as (section, key, field, limits). Loading and saving both walk this
// one list, so a setting can't be read without also being written.
template <typename S, typename V>
void visit(S& s, V&& v) {
    auto& g = s.gui;
    v.color("gui", "background_r", g.colors.backgroundR);
    v.color("gui", "background_g", g.colors.backgroundG);
    v.color("gui", "background_b", g.colors.backgroundB);
    v.color("gui", "title_r", g.colors.titleR);
    v.color("gui", "title_g", g.colors.titleG);
    v.color("gui", "title_b", g.colors.titleB);
    v.color("gui", "window_r", g.colors.windowR);
    v.color("gui", "window_g", g.colors.windowG);
    v.color("gui", "window_b", g.colors.windowB);
    v.enumeration("gui", "effect", g.effect, 0, 5);
    v.boolean("gui", "right_click_opens_gui", g.rightClickOpensGui);
    v.boolean("gui", "swap_mouse_buttons", g.swapMouseButtons);
    v.boolean("gui", "mouse_shadow", g.mouseShadow);
    v.boolean("gui", "mouse_wrap", g.mouseWrap);
    v.boolean("gui", "esc_to_menu", g.escToMenu);
    v.boolean("gui", "gamepad_controls_gui", g.gamepadControlsGui);
    v.boolean("gui", "filtered_gui", g.filteredGui);
    v.boolean("gui", "custom_font", g.customFont);
    v.boolean("gui", "save_window_positions", g.saveWindowPositions);
    v.named("gui", "frontend", g.frontend, kFrontendNames);
    v.named("gui", "theme", g.theme, kGuiThemeNames);
    v.named("gui", "blackbird_mode", g.blackbirdMode, kThemeModeNames);
    v.named("gui", "blackbird_accent", g.blackbirdAccent, kThemeAccentNames);
    v.named("gui", "win32_scheme", g.win32Scheme, kWin32SchemeNames);
    v.boolean("gui", "win32_system_colors", g.win32SystemColors);
    for (std::size_t i = 1; i < g.windowX.size(); ++i) {
        v.integer("gui", std::format("window{}_x", i), g.windowX[i], -256, 512);
        v.integer("gui", std::format("window{}_y", i), g.windowY[i], -256, 512);
    }

    auto& l = s.load;
    v.string("load", "dir", l.dir);
    auto& library = s.library;
    v.string("library", "place", library.place);
    v.named("library", "sort", library.sort, kLibrarySortNames);
    v.integer("library", "tile_size", library.tileSize, 140, 320);
    v.boolean("library", "details", library.details);
    v.integer("library", "interface_size", library.interfaceSize, 100, 200);
    v.named("library", "videos", library.videos, kLibraryVideosNames);
    v.boolean("library", "video_sound", library.videoSound);
    v.integer("library", "window_width", library.windowWidth, 480, 16384);
    v.integer("library", "window_height", library.windowHeight, 360, 16384);
    v.boolean("load", "show_all_extensions", l.showAllExtensions);
    v.integer("load", "name_type", l.nameType, 0, 1);
    v.integer("load", "force_timing", l.forceTiming, 0, 2);
    v.integer("load", "force_mapping", l.forceMapping, 0, 2);

    auto& r = s.recent;
    v.boolean("recent", "freeze", r.freeze);
    for (std::size_t i = 0; i < r.games.size(); ++i) {
        v.string("recent", std::format("game{}_name", i), r.games[i].name);
        v.string("recent", std::format("game{}_dir", i), r.games[i].dir);
        v.string("recent", std::format("game{}_file", i), r.games[i].file);
    }

    auto& o = s.options;
    v.boolean("options", "pause_in_background", o.pauseInBackground);
    v.boolean("options", "disable_screen_saver", o.disableScreenSaver);
    v.boolean("options", "allow_network_access", o.allowNetworkAccess);
    v.integer("options", "screenshot_format", o.screenshotFormat, 0, 1);
    v.boolean("options", "auto_patch", o.autoPatch);
    v.boolean("options", "show_rom_info", o.showRomInfo);
    v.boolean("options", "log_rom_info", o.logRomInfo);
    v.boolean("options", "fps_at_start", o.fpsAtStart);
    v.boolean("options", "show_clock", o.showClock);
    v.boolean("options", "twelve_hour_clock", o.twelveHourClock);
    v.boolean("options", "clock_box", o.clockBox);
    v.boolean("options", "small_messages", o.smallMessages);
    v.boolean("options", "transparent_messages", o.transparentMessages);

    auto& vi = s.video;
    v.boolean("video", "vsync", vi.vsync);
    v.boolean("video", "adaptive_sync", vi.adaptiveSync);
    v.integer("video", "mode", vi.mode, 0, static_cast<int>(kVideoModes.size()) - 1);
    v.integer("video", "previous_windowed", vi.previousWindowed, 0,
              static_cast<int>(kVideoModes.size()) - 1);
    v.integer("video", "previous_fullscreen", vi.previousFullscreen, 0,
              static_cast<int>(kVideoModes.size()) - 1);
    v.boolean("video", "keep_4_3", vi.keep43);
    v.boolean("video", "integer_scale", vi.integerScale);
    v.boolean("video", "arcade_portrait_window", vi.arcadePortraitWindow);
    v.boolean("video", "vulkan_presenter", vi.vulkanPresenter);
    v.enumeration("video", "filter", vi.effects.filter, 0, static_cast<int>(video::Filter::Ntsc));
    v.enumeration("video", "scanlines", vi.effects.scanlines, 0,
                  static_cast<int>(video::Scanlines::Half));
    v.integer("video", "gamma", vi.effects.gamma, 0, 15);
    v.boolean("video", "grayscale", vi.effects.grayscale);
    v.boolean("video", "bilinear", vi.bilinear);
    v.string("video", "shader_preset", vi.shaderPreset);

    auto& so = s.sound;
    v.boolean("sound", "enabled", so.enabled);
    v.boolean("sound", "stereo", so.stereo);
    v.boolean("sound", "reverse_stereo", so.reverseStereo);
    v.integer("sound", "volume", so.volume, 0, 100);
    v.integer("sound", "interpolation", so.interpolation, 0, 2);
    v.integer("sound", "latency_ms", so.latencyMs, 16, 500);

    auto& p = s.paths;
    v.string("paths", "saves", p.saves);
    v.string("paths", "states", p.states);
    v.string("paths", "screenshots", p.screenshots);
    v.string("paths", "bios", p.bios);
    v.string("paths", "cores", p.cores);
    v.string("paths", "eden", p.eden);
    v.string("paths", "pcsx2", p.pcsx2);
    v.string("paths", "azahar", p.azahar);
    v.string("paths", "skyscraper", p.skyscraper);

    auto& sa = s.saves;
    v.boolean("saves", "no_save_sram", sa.noSaveSram);
    v.boolean("saves", "sram_check_save", sa.sramCheckSave);
    v.boolean("saves", "load_sram_with_state", sa.loadSramWithState);
    v.boolean("saves", "start_at_latest", sa.startAtLatest);
    v.boolean("saves", "auto_increment_slot", sa.autoIncrementSlot);
    v.boolean("saves", "auto_state", sa.autoState);
    v.boolean("saves", "pause_after_load", sa.pauseAfterLoad);
    v.boolean("saves", "pause_after_rewind", sa.pauseAfterRewind);
    v.integer("saves", "rewind_states", sa.rewindStates, 0, 99);
    v.integer("saves", "rewind_frames", sa.rewindFrames, 1, 99);

    visitInput(s.input, v);

    v.boolean("cheats", "auto_load", s.cheats.autoLoad);
    v.binding("hotkeys", "enable_button", s.hotkeyEnable);
    for (std::size_t h = 0; h < kHotkeyCount; ++h) {
        v.binding("hotkeys", hotkeyKey(static_cast<Hotkey>(h)), s.hotkeys[h]);
    }

    auto& sp = s.speed;
    v.integer("speed", "frameskip", sp.frameskip, 0, 10);
    v.integer("speed", "max_skip", sp.maxSkip, 0, 9);
    v.boolean("speed", "ff_toggle", sp.ffToggle);
    v.integer("speed", "ff_ratio", sp.ffRatio, 0, 28);
    v.integer("speed", "sd_ratio", sp.sdRatio, 0, 28);
    v.integer("speed", "emu_speed", sp.emuSpeed, 0, 58);
}

std::optional<long> parseLong(std::string_view text) {
    long value = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || ptr != text.data() + text.size()) return std::nullopt;
    return value;
}

struct Reader {
    const Ini& ini;
    std::vector<std::string>& warnings;

    std::optional<long> number(std::string_view section, std::string_view key, long lo, long hi) {
        const auto text = ini.get(section, key);
        if (!text) return std::nullopt;
        const auto value = parseLong(*text);
        if (!value || *value < lo || *value > hi) {
            warnings.push_back(std::format("[{}] {} = '{}' isn't a number from {} to {}; using "
                                           "the default",
                                           section, key, *text, lo, hi));
            return std::nullopt;
        }
        return value;
    }
    void color(std::string_view sec, std::string_view key, std::uint8_t& field) {
        if (auto n = number(sec, key, 0, 63)) field = static_cast<std::uint8_t>(*n);
    }
    void integer(std::string_view sec, std::string_view key, int& field, int lo, int hi) {
        if (auto n = number(sec, key, lo, hi)) field = static_cast<int>(*n);
    }
    void boolean(std::string_view sec, std::string_view key, bool& field) {
        if (auto n = number(sec, key, 0, 1)) field = *n != 0;
    }
    template <typename E>
    void enumeration(std::string_view sec, std::string_view key, E& field, int lo, int hi) {
        if (auto n = number(sec, key, lo, hi)) field = static_cast<E>(*n);
    }
    void string(std::string_view sec, std::string_view key, std::string& field) {
        if (auto text = ini.get(sec, key)) field = *text;
    }
    // An enum stored by name; names[i] is the name of value i.
    template <typename E, std::size_t N>
    void named(std::string_view sec, std::string_view key, E& field,
               const std::array<std::string_view, N>& names) {
        const auto text = ini.get(sec, key);
        if (!text) return;
        for (std::size_t i = 0; i < N; ++i) {
            if (names[i] == *text) {
                field = static_cast<E>(i);
                return;
            }
        }
        std::string choices;
        for (std::string_view n : names) choices += (choices.empty() ? "" : ", ") + std::string(n);
        warnings.push_back(std::format("[{}] {} = '{}' isn't one of {}; using the default", sec,
                                       key, *text, choices));
    }
    void binding(std::string_view sec, std::string_view key, input::Binding& field) {
        const auto text = ini.get(sec, key);
        if (!text) return;
        if (auto b = input::Binding::parse(*text)) {
            field = *b;
        } else {
            warnings.push_back(std::format("[{}] {} = '{}' isn't a key or gamepad control; "
                                           "using the default",
                                           sec, key, *text));
        }
    }
};

struct Writer {
    Ini& ini;
    void color(std::string_view sec, std::string_view key, std::uint8_t field) {
        ini.set(sec, key, std::to_string(field));
    }
    void integer(std::string_view sec, std::string_view key, int field, int, int) {
        ini.set(sec, key, std::to_string(field));
    }
    void boolean(std::string_view sec, std::string_view key, bool field) {
        ini.set(sec, key, field ? "1" : "0");
    }
    template <typename E>
    void enumeration(std::string_view sec, std::string_view key, E field, int, int) {
        ini.set(sec, key, std::to_string(static_cast<int>(field)));
    }
    void string(std::string_view sec, std::string_view key, const std::string& field) {
        ini.set(sec, key, field);
    }
    template <typename E, std::size_t N>
    void named(std::string_view sec, std::string_view key, E field,
               const std::array<std::string_view, N>& names) {
        ini.set(sec, key, names[static_cast<std::size_t>(field)]);
    }
    void binding(std::string_view sec, std::string_view key, const input::Binding& field) {
        ini.set(sec, key, field.serialize());
    }
};

std::optional<std::string> readText(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return std::nullopt;
    const auto bytes = file::readAll(path);
    if (!bytes) return std::nullopt;
    return std::string(bytes->begin(), bytes->end());
}

} // namespace

std::string_view controlKey(Control c) {
    static constexpr std::array<std::string_view, kControlCount> kKeys{"up",
                                                                       "down",
                                                                       "left",
                                                                       "right",
                                                                       "start",
                                                                       "select",
                                                                       "a",
                                                                       "b",
                                                                       "x",
                                                                       "y",
                                                                       "l",
                                                                       "r",
                                                                       "turbo_x",
                                                                       "turbo_y",
                                                                       "turbo_l",
                                                                       "turbo_a",
                                                                       "turbo_b",
                                                                       "turbo_r",
                                                                       "down_left",
                                                                       "down_right",
                                                                       "up_left",
                                                                       "up_right",
                                                                       "l2",
                                                                       "r2",
                                                                       "l3",
                                                                       "r3",
                                                                       "right_stick_up",
                                                                       "right_stick_down",
                                                                       "right_stick_left",
                                                                       "right_stick_right"};
    return kKeys[static_cast<std::size_t>(c)];
}

std::string_view hotkeyKey(Hotkey h) {
    static constexpr std::array<std::string_view, kHotkeyCount> kKeys{"bg1",
                                                                      "bg2",
                                                                      "bg3",
                                                                      "bg4",
                                                                      "obj",
                                                                      "channel1",
                                                                      "channel2",
                                                                      "channel3",
                                                                      "channel4",
                                                                      "channel5",
                                                                      "channel6",
                                                                      "channel7",
                                                                      "channel8",
                                                                      "volume_up",
                                                                      "volume_down",
                                                                      "quick_load",
                                                                      "quick_reset",
                                                                      "quick_exit",
                                                                      "clock",
                                                                      "chat",
                                                                      "snapshot",
                                                                      "save_spc",
                                                                      "swap_players",
                                                                      "panic",
                                                                      "show_fps",
                                                                      "battery",
                                                                      "new_gfx",
                                                                      "bg_window",
                                                                      "offset_mode",
                                                                      "gamma_up",
                                                                      "gamma_down",
                                                                      "slot0",
                                                                      "slot1",
                                                                      "slot2",
                                                                      "slot3",
                                                                      "slot4",
                                                                      "slot5",
                                                                      "slot6",
                                                                      "slot7",
                                                                      "slot8",
                                                                      "slot9",
                                                                      "slot_up",
                                                                      "slot_down",
                                                                      "save_state",
                                                                      "load_state",
                                                                      "pick_state",
                                                                      "rewind",
                                                                      "fast_forward",
                                                                      "slow_down",
                                                                      "speed_up",
                                                                      "speed_down",
                                                                      "frame_rate_up",
                                                                      "frame_rate_down",
                                                                      "reset_speed",
                                                                      "pause",
                                                                      "frame_advance",
                                                                      "disc_eject",
                                                                      "disc_next",
                                                                      "disc_previous",
                                                                      "game_focus",
                                                                      "chapter_insert",
                                                                      "chapter_previous",
                                                                      "chapter_next"};
    return kKeys[static_cast<std::size_t>(h)];
}

std::array<input::Binding, kHotkeyCount> defaultHotkeys() {
    // cfg.psr's defaults, as SDL scancodes: 1..6 and 8..0 for the BG and misc toggles,
    // F5..F12 for the sound channels, F2/F3/F4 for save/pick/load state, ` for fast forward,
    // P for pause and T for chat. retroZ adds Scroll Lock for GAME FOCUS.
    std::array<input::Binding, kHotkeyCount> h{};
    const auto set = [&](Hotkey k, int scancode) {
        h[static_cast<std::size_t>(k)] = input::Binding::key(scancode);
    };
    set(Hotkey::Bg1, 30); // SDL_SCANCODE_1
    set(Hotkey::Bg2, 31);
    set(Hotkey::Bg3, 32);
    set(Hotkey::Bg4, 33);
    set(Hotkey::Obj, 34);
    set(Hotkey::Panic, 35);      // 6
    set(Hotkey::NewGfx, 37);     // 8
    set(Hotkey::BgWindow, 38);   // 9
    set(Hotkey::OffsetMode, 39); // 0
    for (int i = 0; i < 6; ++i)
        set(static_cast<Hotkey>(static_cast<int>(Hotkey::Channel1) + i), 62 + i); // F5..F10
    set(Hotkey::Channel7, 68);                                                    // F11
    set(Hotkey::Channel8, 69);                                                    // F12
    set(Hotkey::SaveState, 59);                                                   // F2
    set(Hotkey::PickState, 60);                                                   // F3
    set(Hotkey::LoadState, 61);                                                   // F4
    set(Hotkey::FastForward, 53);                                                 // `
    set(Hotkey::Pause, 19);                                                       // P
    set(Hotkey::Chat, 23);                                                        // T
    set(Hotkey::GameFocus, 71);                                                   // Scroll Lock
    return h;
}

std::array<PlayerInput, kPlayers> defaultPlayers() {
    // input.psr's player 1 (SDL scancodes for the same keys).
    std::array<PlayerInput, kPlayers> players{};
    auto& p1 = players[0];
    p1[Control::Up] = input::Binding::key(82);      // SDL_SCANCODE_UP
    p1[Control::Down] = input::Binding::key(81);    // SDL_SCANCODE_DOWN
    p1[Control::Left] = input::Binding::key(80);    // SDL_SCANCODE_LEFT
    p1[Control::Right] = input::Binding::key(79);   // SDL_SCANCODE_RIGHT
    p1[Control::Start] = input::Binding::key(40);   // SDL_SCANCODE_RETURN
    p1[Control::Select] = input::Binding::key(229); // SDL_SCANCODE_RSHIFT
    p1[Control::A] = input::Binding::key(27);       // SDL_SCANCODE_X
    p1[Control::B] = input::Binding::key(29);       // SDL_SCANCODE_Z
    p1[Control::X] = input::Binding::key(22);       // SDL_SCANCODE_S
    p1[Control::Y] = input::Binding::key(4);        // SDL_SCANCODE_A
    p1[Control::L] = input::Binding::key(7);        // SDL_SCANCODE_D
    p1[Control::R] = input::Binding::key(6);        // SDL_SCANCODE_C
    // retroZ's extra controls: Q and W for L2 and R2 (the GameCube's triggers), I, K, J and L
    // for the right stick (its C-stick). L3 and R3 start unbound.
    p1[Control::L2] = input::Binding::key(20);              // SDL_SCANCODE_Q
    p1[Control::R2] = input::Binding::key(26);              // SDL_SCANCODE_W
    p1[Control::RightStickUp] = input::Binding::key(12);    // SDL_SCANCODE_I
    p1[Control::RightStickDown] = input::Binding::key(14);  // SDL_SCANCODE_K
    p1[Control::RightStickLeft] = input::Binding::key(13);  // SDL_SCANCODE_J
    p1[Control::RightStickRight] = input::Binding::key(15); // SDL_SCANCODE_L
    return players;
}

// Core options live in sections named "core <name>".
constexpr std::string_view kCorePrefix = "core ";
// Disc images' systems: "disc0 = psp /games/Game.chd".
constexpr std::string_view kDiscSystems = "disc_systems";
constexpr std::string_view kSuperGameBoy = "super_game_boy";
// The library's folders: "folder0 = /games".
constexpr std::string_view kLibrary = "library";

std::vector<std::string> apply(const Ini& ini, Settings& settings) {
    std::vector<std::string> warnings;
    visit(settings, Reader{ini, warnings});
    for (const auto& section : ini.sections()) {
        if (!section.name.starts_with(kCorePrefix)) continue;
        auto& values = settings.coreOptions[section.name.substr(kCorePrefix.size())];
        for (const auto& e : section.entries) values[e.key] = e.value;
    }
    if (const auto* games = ini.section(kSuperGameBoy)) {
        for (const auto& entry : games->entries) {
            if (!entry.value.empty()) settings.superGameBoyGames.insert(entry.value);
        }
    }
    if (const auto* discs = ini.section(kDiscSystems)) {
        for (const auto& [key, value] : discs->entries) {
            const auto space = value.find(' ');
            if (space == 0 || space == std::string::npos) {
                warnings.push_back(
                    std::format("[{}] {}: expected a system and a file", kDiscSystems, key));
                continue;
            }
            settings.discSystems[value.substr(space + 1)] = value.substr(0, space);
        }
    }
    std::vector<std::string> folders;
    for (int i = 0; const auto folder = ini.get(kLibrary, std::format("folder{}", i)); ++i) {
        if (!folder->empty()) folders.emplace_back(*folder);
    }
    if (!folders.empty()) settings.library.folders = std::move(folders);
    return warnings;
}

Ini toIni(const Settings& settings) {
    Ini ini;
    visit(settings, Writer{ini});
    for (const auto& [core, values] : settings.coreOptions) {
        for (const auto& [key, value] : values)
            ini.set(std::string(kCorePrefix) + core, key, value);
    }
    for (int i = 0; const auto& file : settings.superGameBoyGames) {
        ini.set(kSuperGameBoy, std::format("game{}", i++), file);
    }
    for (int i = 0; const auto& [file, system] : settings.discSystems) {
        ini.set(kDiscSystems, std::format("disc{}", i++), system + " " + file);
    }
    for (int i = 0; const auto& folder : settings.library.folders) {
        ini.set(kLibrary, std::format("folder{}", i++), folder);
    }
    return ini;
}

void ConfigFile::overlay(const std::filesystem::path& path, Settings& settings) {
    const auto text = readText(path);
    if (!text) return;
    std::vector<std::string> warnings;
    const Ini ini = Ini::parse(*text, &warnings);
    for (const auto& w : apply(ini, settings)) warnings.push_back(w);
    for (const auto& w : warnings) log::warn("{}: {}", platform::pathToUtf8(path), w);
    log::info("Loaded settings from {}", platform::pathToUtf8(path));
}

namespace {

void transformPaths(Settings& settings, const std::filesystem::path& root,
                    std::filesystem::path (*transform)(const std::filesystem::path&,
                                                       const std::filesystem::path&)) {
    const auto change = [&](std::string_view path) {
        return platform::pathToUtf8(transform(platform::pathFromUtf8(path), root));
    };
    auto& paths = settings.paths;
    for (auto* path :
         {&paths.saves, &paths.states, &paths.screenshots, &paths.cores, &paths.bios, &paths.eden,
          &paths.skyscraper, &settings.video.shaderPreset, &settings.load.dir}) {
        *path = change(*path);
    }
    for (auto& game : settings.recent.games) game.dir = change(game.dir);
    for (auto& folder : settings.library.folders) folder = change(folder);
    decltype(settings.discSystems) discs;
    for (const auto& [path, system] : settings.discSystems) discs[change(path)] = system;
    settings.discSystems = std::move(discs);
}

} // namespace

void ConfigFile::load(Settings& settings) const {
    overlay(path_, settings);
    if (!portableRoot_.empty())
        transformPaths(settings, portableRoot_, platform::resolvePortablePath);
}

std::string ConfigFile::save(const Settings& settings) const {
    Ini ini;
    if (portableRoot_.empty()) {
        ini = toIni(settings);
    } else {
        Settings portable = settings;
        transformPaths(portable, portableRoot_, platform::portableStoredPath);
        ini = toIni(portable);
    }
    const std::string text =
        ini.serialize("retroZ settings. Written by retroZ on exit and by MISC > SAVE CFG.\n"
                      "Unknown keys are ignored; a bad value falls back to its default.");
    const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
    return file::writeAtomic(path_, std::span(data, text.size()));
}

std::string ConfigFile::saveInputProfile(const Settings::Input& input,
                                         const Settings::Input* inherited) const {
    Ini all;
    Writer writer{all};
    visitInput(input, writer);
    if (inherited) {
        Ini base;
        Writer baseWriter{base};
        visitInput(*inherited, baseWriter);
        Ini changed;
        for (const auto& section : all.sections()) {
            for (const auto& entry : section.entries) {
                if (base.get(section.name, entry.key) != entry.value) {
                    changed.set(section.name, entry.key, entry.value);
                }
            }
        }
        std::error_code ec;
        if (changed.sections().empty() && !std::filesystem::exists(path_, ec)) return {};
        all = std::move(changed);
    }
    const std::string text = all.serialize("retroZ input profile.");
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    return file::writeAtomic(path_, std::span(bytes, text.size()));
}

} // namespace retroz::config
