// Every user setting retroZ keeps in retroz.cfg, with ZSNES 1.51's defaults (src/cfg.psr) where
// ZSNES had the same setting. Field comments name the ZSNES variable.
#pragma once

#include "config/Ini.h"
#include "input/Binding.h"
#include "video/Filters.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::config {

// The user-adjustable GUI colors from ZSNES's GUI OPTIONS window, in ZSNES's 6-bit units.
struct GuiColors {
    std::uint8_t backgroundR = 15, backgroundG = 10, backgroundB = 31; // GUIRAdd, GUIGAdd, GUIBAdd
    std::uint8_t titleR = 0, titleG = 10, titleB = 31;                 // GUITRAdd, GUITGAdd, ...
    std::uint8_t windowR = 8, windowG = 8, windowB = 25;               // GUIWRAdd, GUIWGAdd, ...

    bool operator==(const GuiColors&) const = default;
};

// GUIEffect: what moves behind the GUI windows.
enum class GuiEffect : std::uint8_t {
    None = 0,
    Snow = 1,
    WaterA = 2,
    WaterB = 3,
    Burn = 4,
    Smoke = 5
};

// How the GUI looks (docs/themes-plan.md). ZSNES's own look is the default.
enum class GuiTheme : std::uint8_t { Zsnes = 0, Blackbird = 1, Win32 = 2 };
inline constexpr std::array<std::string_view, 3> kGuiThemeNames{"zsnes", "blackbird", "win32"};

// Blackbird's light or dark theme, or whichever the OS uses.
enum class ThemeMode : std::uint8_t { Dark = 0, Light = 1, System = 2 };
inline constexpr std::array<std::string_view, 3> kThemeModeNames{"dark", "light", "system"};

// Blackbird's accent: its amber, or one of the design system's alternates.
enum class ThemeAccent : std::uint8_t { Amber = 0, Red = 1, Blue = 2, Green = 3 };
inline constexpr std::array<std::string_view, 4> kThemeAccentNames{"amber", "red", "blue", "green"};

// What retroZ opens with (docs/library-plan.md): ZSNES's GUI with its windows, or the library.
enum class Frontend : std::uint8_t { Zsnes = 0, Library = 1 };
inline constexpr std::array<std::string_view, 2> kFrontendNames{"zsnes", "library"};

// The order of the library's games.
enum class LibrarySort : std::uint8_t { Name = 0, Played = 1, Year = 2, Rating = 3 };
inline constexpr std::array<std::string_view, 4> kLibrarySortNames{"name", "played", "year",
                                                                   "rating"};

// Which of the library's games play their video.
enum class LibraryVideos : std::uint8_t { Selected = 0, Visible = 1, None = 2 };
inline constexpr std::array<std::string_view, 3> kLibraryVideosNames{"selected", "visible", "none"};

// Win32 Classic's color scheme.
enum class Win32Scheme : std::uint8_t { Windows2000 = 0, Windows98 = 1 };
inline constexpr std::array<std::string_view, 2> kWin32SchemeNames{"2000", "98"};

// One entry of the recent-games menu (prevloadiname, prevloaddnamel, prevloadfnamel).
struct RecentGame {
    std::string name; // what the menu shows (the name the Load window showed)
    std::string dir;  // UTF-8 directory
    std::string file; // UTF-8 file name inside `dir`

    bool empty() const { return file.empty(); }
    bool operator==(const RecentGame&) const = default;
};

// The controls of one player, in the order of ZSNES's INPUT window (GUIInputDispAll).
enum class Control : std::uint8_t {
    Up,
    Down,
    Left,
    Right,
    Start,
    Select,
    A,
    B,
    X,
    Y,
    L,
    R,
    TurboX,
    TurboY,
    TurboL,
    TurboA,
    TurboB,
    TurboR,
    DownLeft,
    DownRight,
    UpLeft,
    UpRight,
    // retroZ: the RetroPad's other buttons and the right stick, which ZSNES's pad lacks (the
    // GameCube's analog triggers and C-stick, the DS's extra buttons).
    L2,
    R2,
    L3,
    R3,
    RightStickUp,
    RightStickDown,
    RightStickLeft,
    RightStickRight,
    Count
};
inline constexpr std::size_t kControlCount = static_cast<std::size_t>(Control::Count);
inline constexpr std::size_t kPlayers = 5;

// The config-file name of each control ("up", "turbo_a", "down_left", ...).
std::string_view controlKey(Control c);

struct PlayerInput {
    int device = 1; // plNcontrl: 0 = none, 1 = keyboard/gamepad
    // The device the core is told this port has (retro_set_controller_port_device), from the
    // ones it lists; CONFIG > DEVICES picks it. RETRO_DEVICE_JOYPAD (1) unless chosen.
    int coreDevice = 1;
    std::array<input::Binding, kControlCount> keys{};

    input::Binding& operator[](Control c) { return keys[static_cast<std::size_t>(c)]; }
    const input::Binding& operator[](Control c) const { return keys[static_cast<std::size_t>(c)]; }
    bool operator==(const PlayerInput&) const = default;
};

// ZSNES 1.51's default input (input.psr): player 1 on the keyboard, the others unbound.
// retroZ leaves every player's device on so a second gamepad works without setup.
std::array<PlayerInput, kPlayers> defaultPlayers();

// Hotkeys from ZSNES's MISC KEYS, SAVES and SPEED windows (cfg.psr Key*). The actions arrive
// with M5; M3 stores and edits the bindings.
enum class Hotkey : std::uint8_t {
    // MISC KEYS
    Bg1,
    Bg2,
    Bg3,
    Bg4,
    Obj,
    Channel1,
    Channel2,
    Channel3,
    Channel4,
    Channel5,
    Channel6,
    Channel7,
    Channel8,
    VolumeUp,
    VolumeDown,
    QuickLoad,
    QuickReset,
    QuickExit,
    Clock,
    Chat,
    Snapshot,
    SaveSpc,
    SwapPlayers,
    Panic,
    ShowFps,
    Battery,
    NewGfx,
    BgWindow,
    OffsetMode,
    GammaUp,
    GammaDown,
    // SAVES
    Slot0,
    Slot1,
    Slot2,
    Slot3,
    Slot4,
    Slot5,
    Slot6,
    Slot7,
    Slot8,
    Slot9,
    SlotUp,
    SlotDown,
    SaveState,
    LoadState,
    PickState,
    Rewind,
    // SPEED
    FastForward,
    SlowDown,
    SpeedUp,
    SpeedDown,
    FrameRateUp,
    FrameRateDown,
    ResetSpeed,
    Pause,
    FrameAdvance,
    // DISC (retroZ): multi-disc games.
    DiscEject,
    DiscNext,
    DiscPrevious,
    // MISC KEYS (retroZ): the whole keyboard goes to the core.
    GameFocus,
    // MOVIE OPT (ZSNES cfg.psr: KeyInsrtChap, KeyPrevChap, KeyNextChap).
    ChapterInsert,
    ChapterPrevious,
    ChapterNext,
    Count
};
inline constexpr std::size_t kHotkeyCount = static_cast<std::size_t>(Hotkey::Count);
std::string_view hotkeyKey(Hotkey h); // config-file name
std::array<input::Binding, kHotkeyCount> defaultHotkeys();

// The video modes of retroZ's VIDEO window (ZSNES's GUIVideoModeNames, retroZ's own list).
struct VideoMode {
    std::string_view name; // as the list shows it
    int scale;             // window size as a multiple of the native frame; 0 = fullscreen
    bool stretch;          // S: fill the screen; otherwise R: keep the aspect ratio
};
inline constexpr std::array<VideoMode, 8> kVideoModes{{
    {"1X NATIVE    DR W", 1, false},
    {"2X NATIVE    DR W", 2, false},
    {"3X NATIVE    DR W", 3, false},
    {"4X NATIVE    DR W", 4, false},
    {"5X NATIVE    DR W", 5, false},
    {"FULLSCREEN   DR F", 0, false},
    {"FULLSCREEN   DS F", 0, true},
    {"6X NATIVE    DR W", 6, false}, // append to preserve saved fullscreen IDs
}};

struct Settings {
    struct Gui {
        GuiColors colors;
        GuiEffect effect = GuiEffect::Snow; // GUIEffect
        bool rightClickOpensGui = false;    // GUIRClick
        bool swapMouseButtons = false;      // lhguimouse
        bool mouseShadow = true;            // mouseshad
        bool mouseWrap = false;             // mousewrap
        bool escToMenu = true;              // esctomenu: Esc opens the GAME menu
        // JoyPad1Move. ZSNES defaulted to off; retroZ turns it on so a pad alone can drive the
        // GUI (see docs/zsnes-reference/divergences.md).
        bool gamepadControlsGui = true;
        bool filteredGui = true;          // FilteredGUI: video filters apply to the GUI (M6)
        bool customFont = false;          // newfont
        bool saveWindowPositions = false; // savewinpos
        Frontend frontend = Frontend::Library;
        // The theme and its options (retroZ additions).
        GuiTheme theme = GuiTheme::Zsnes;
        ThemeMode blackbirdMode = ThemeMode::Dark;
        ThemeAccent blackbirdAccent = ThemeAccent::Amber;
        Win32Scheme win32Scheme = Win32Scheme::Windows2000;
        bool win32SystemColors = false; // Windows only: the system's colors and dialog font
        // GUIwinposx/y when saveWindowPositions, by window number (gui::WindowId, 1..22;
        // 0,0 = never moved).
        std::array<int, 27> windowX{};
        std::array<int, 27> windowY{};
    } gui;

    struct Load {
        std::string dir;                // ZRomPath (UTF-8); empty = the home directory
        bool showAllExtensions = false; // showallext
        int nameType = 0;               // GUIloadfntype: 0 = file name, 1 = header name
        int forceTiming = 0;            // ForceROMTiming: 0 = auto, 1 = NTSC, 2 = PAL
        int forceMapping = 0;           // ForceHiLoROM: 0 = auto, 1 = LoROM, 2 = HiROM
    } load;

    struct Recent {
        std::array<RecentGame, 10> games; // most recent first
        bool freeze = false;              // prevlfreeze
    } recent;

    struct Options {
        bool pauseInBackground = false; // PauseFocusChange
        bool allowNetworkAccess = false;
        bool disableScreenSaver = true;   // DisableScreenSaver
        int screenshotFormat = 1;         // ScreenShotFormat: 0 = BMP, 1 = PNG
        bool autoPatch = true;            // AutoPatch (IPS/UPS/BPS)
        bool showRomInfo = true;          // DisplayInfo
        bool logRomInfo = true;           // RomInfo
        bool fpsAtStart = false;          // FPSAtStart
        bool showClock = false;           // TimerEnable
        bool twelveHourClock = false;     // TwelveHourClock
        bool clockBox = true;             // ClockBox
        bool smallMessages = false;       // SmallMsgText
        bool transparentMessages = false; // GUIEnableTransp
    } options;

    struct Video {
        int mode = 2;               // cvidmode, an index into kVideoModes
        int previousWindowed = 2;   // PrevWinMode: what the fullscreen button returns to
        int previousFullscreen = 5; // PrevFSMode
        bool vsync = true;          // vsyncon (ZSNES: off; retroZ paces to the display when it can)
        bool adaptiveSync = true;   // use SDL's adaptive swap interval in fullscreen when supported
        bool keep43 = true;         // Keep4_3Ratio
        bool integerScale = false;
        bool arcadePortraitWindow = false;
        bool vulkanPresenter = false;
        video::FilterOptions effects;
        std::string shaderPreset; // UTF-8 path to the global .slangp selection
        bool bilinear = false;    // BilinearFilter
    } video;

    struct Sound {
        bool enabled = true;        // soundon
        bool stereo = true;         // StereoSound
        bool reverseStereo = false; // RevStereo
        int volume = 100;           // MusicRelVol, 0..100
        int interpolation = 1;      // SoundInterpType: 0 none, 1 gaussian, 2 cubic (core option)
        int latencyMs = 64;         // retroZ addition
    } sound;

    struct Paths {
        std::string saves;       // SRAMPath (empty = <data dir>/saves)
        std::string states;      // retroZ addition (empty = the saves directory)
        std::string screenshots; // SnapPath (empty = <data dir>/screenshots)
        std::string bios;        // the libretro system directory (empty = <data dir>/system)
        std::string cores;       // extra core directory, searched first (empty = none)
        std::string eden;        // absolute Eden executable or macOS bundle (empty = search)
        std::string pcsx2;       // absolute PCSX2 executable or macOS bundle (empty = search)
        std::string azahar;      // absolute Azahar executable or macOS bundle (empty = search)
        std::string skyscraper;  // absolute path of the Skyscraper program (empty = search)
    } paths;

    struct Saves {
        bool noSaveSram = false;        // nosaveSRAM
        bool sramCheckSave = false;     // SRAMSave5Sec
        bool loadSramWithState = true;  // SRAMState
        bool startAtLatest = false;     // LatestSave
        bool autoIncrementSlot = false; // AutoIncSaveSlot
        bool autoState = false;         // AutoState
        bool pauseAfterLoad = false;    // PauseLoad
        bool pauseAfterRewind = false;  // PauseRewind
        int rewindStates = 8;           // RewindStates, 0..99
        int rewindFrames = 15;          // RewindFrames (1/5 s per rewind), 1..99
    } saves;

    struct Input {
        std::array<PlayerInput, kPlayers> players = defaultPlayers();
        bool gameSpecific = false;  // GameSpecificInput
        bool allowOpposite = false; // AllowUDLR: let Up+Down and Left+Right through
        bool turbo30hz = true;      // Turbo30hz: turbo buttons toggle at 30 Hz, not 60
        bool swap12and34 = false;   // pl12s34
        // retroZ additions for analog sticks (PSX, N64), set in retroz.cfg:
        int deadzone = 15;         // percent of the stick's travel ignored around the center
        int sensitivity = 100;     // percent; above 100 reaches full tilt sooner
        bool keyboardStick = true; // the D-pad keys also tilt the left stick
        input::Binding walk = input::Binding::key(225); // left Shift: half tilt from the keys
        bool rumble = true;
    } input;

    std::array<input::Binding, kHotkeyCount> hotkeys = defaultHotkeys();
    // A retroZ addition: while bound, gamepad hotkeys work only with this held, so pad buttons
    // can be both game controls and hotkeys. Keyboard hotkeys always work.
    input::Binding hotkeyEnable;

    struct Library {
        std::vector<std::string> folders; // searched for games (UTF-8); library::addFolder()
        std::string place = "all";        // "all", "favourites", "recent" or a console's key
        LibrarySort sort = LibrarySort::Name;
        int tileSize = 184;      // the least width of a game in the grid, in pixels at 100%
        bool details = false;    // the panel about the selected game is open
        int interfaceSize = 100; // percent
        LibraryVideos videos = LibraryVideos::Selected;
        bool videoSound = false; // the selected game's is heard
        int windowWidth = 1280;  // in points
        int windowHeight = 800;
    } library;

    // The system the player chose for a disc image that didn't show which one it is for: the
    // file's full path (UTF-8), and the system's key.
    std::map<std::string, std::string> discSystems;
    std::set<std::string> superGameBoyGames; // absolute paths of games that use bsnes

    // Core options the user changed, per core (by the name the core reports).
    std::map<std::string, std::map<std::string, std::string>> coreOptions;

    struct Cheats {
        bool autoLoad = false; // AutoLoadCht: AUTO-LOAD .CHT FILE AT GAME LOAD
    } cheats;

    struct Speed {
        int frameskip = 0;     // frameskip: 0 = auto, n = draw every nth frame
        int maxSkip = 9;       // maxskip
        bool ffToggle = false; // FastFwdToggle
        int ffRatio = 8;       // FFRatio (shown +2: 10x)
        int sdRatio = 0;       // SDRatio (shown +2: /2)
        int emuSpeed = 29;     // EmuSpeed: 29 = 1x, below = slow motion, above = faster
    } speed;
};

// Reads `ini` into `settings`, leaving fields whose key is missing untouched. A value that
// can't be parsed, or is out of range, keeps the current value and adds a warning.
std::vector<std::string> apply(const Ini& ini, Settings& settings);

// Every field of `settings` as INI.
Ini toIni(const Settings& settings);

// retroz.cfg: loads and saves `Settings`, layered as global, then per system, then per game.
class ConfigFile {
public:
    explicit ConfigFile(std::filesystem::path path, std::filesystem::path portableRoot = {})
        : path_(std::move(path)), portableRoot_(std::move(portableRoot)) {}

    // Reads the file (if it exists) into `settings`. Warnings go to the log.
    void load(Settings& settings) const;
    // Overlays another file (per system or per game) if it exists.
    static void overlay(const std::filesystem::path& path, Settings& settings);
    // Writes `settings`. Returns an error message, or empty on success.
    std::string save(const Settings& settings) const;
    // Writes just the input fields, optionally omitting values inherited from another profile.
    std::string saveInputProfile(const Settings::Input& input,
                                 const Settings::Input* inherited = nullptr) const;

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::filesystem::path portableRoot_;
};

} // namespace retroz::config
