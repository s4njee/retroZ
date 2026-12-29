// The ZSNES GUI: state, input handling and rendering, ported from ZSNES 1.51 (StartGUI,
// ProcessMouseButtons, GUIgetcurrentinput and GUITryMenuItem in src/gui/).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "config/Settings.h"
#include "emu/Cheats.h"
#include "emu/Controllers.h"
#include "emu/Movie.h"
#include "gui/Canvas.h"
#include "gui/DisplayList.h"
#include "gui/Effects.h"
#include "gui/Menu.h"
#include "gui/Palette.h"
#include "gui/Screen.h"
#include "gui/Snow.h"
#include "gui/Theme.h"
#include "gui/Window.h"
#include "input/Binding.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "video/Frame.h"
#include "video/ShaderPreset.h"
#include "video/Viewport.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace retroz {
class CoreOptions;
namespace emu {
class CoreDownloads;
}
} // namespace retroz

namespace retroz::gui {

enum class MovieAction { Play, Record, Stop, DumpLive, DumpMovie };

// What the loaded game and core are, for the About window and menus.
struct GameInfo {
    std::string coreName;
    std::string coreVersion;
    std::string coreLicense;
    std::string systemName;
    std::optional<systems::SystemId> systemId = std::nullopt;
};

// What the GUI asks the application to do.
class GuiHost {
public:
    virtual ~GuiHost() = default;
    virtual void resumeGame() = 0;       // GAME > RUN, or Esc (GUIQuit = 2)
    virtual void quit() = 0;             // GAME > QUIT, or the window's x button (GUIQuit = 1)
    virtual void resetGame() = 0;        // after RESET is confirmed; the GUI closes afterwards
    virtual void toggleFullscreen() = 0; // the menu bar's fullscreen button
    virtual void minimize() = 0;         // the menu bar's minimize button (Windows layout)
    // Loads a game (the Load window, the recent-games menu). Returns false if it failed; the
    // host has reported why.
    virtual bool loadGame(const std::filesystem::path& path) = 0;
    virtual bool canLinkSufami() { return false; }
    virtual bool linkSufami(const std::filesystem::path&) { return false; }
    virtual bool superGameBoy(const std::filesystem::path&) { return false; }
    virtual void toggleSuperGameBoy(const std::filesystem::path&) {}
    virtual void requestGame(const std::filesystem::path& path, std::function<void()> done = {}) {
        if (loadGame(path) && done) done();
    }
    // The same for a disc image whose system the player chose (Gui::askDiscSystem), which the
    // host remembers if the game loads.
    virtual bool loadDisc(const std::filesystem::path&, systems::SystemId) { return false; }
    virtual void requestDisc(const std::filesystem::path& path, systems::SystemId system,
                             std::function<void()> done = {}) {
        if (loadDisc(path, system) && done) done();
    }
    virtual void saveConfig() = 0; // MISC > SAVE CFG
    // A setting changed that the host applies (video, sound, speed...).
    virtual void settingsChanged() {}
    virtual void videoModeChanged() { settingsChanged(); }
    virtual void openUrl(std::string_view) {} // the About window's buttons
    // The loaded core's options (CORE OPTIONS window); null without a core.
    virtual CoreOptions* coreOptions() { return nullptr; }
    virtual emu::CoreDownloads* coreDownloads() { return nullptr; }
    virtual std::string coreName() { return {}; }
    virtual std::string_view inputLabel(unsigned, unsigned) { return {}; }
    // The core's name for a stick axis (port, RETRO_DEVICE_INDEX_ANALOG_*,
    // RETRO_DEVICE_ID_ANALOG_*).
    virtual std::string_view analogLabel(unsigned, unsigned, unsigned) { return {}; }
    // CONFIG > DEVICES: how many ports get a device, the devices the core lets one use (empty
    // without a game, or when it lists none), and the one it has. The window stores a choice in
    // the player's coreDevice and calls settingsChanged().
    virtual unsigned devicePorts() { return 0; }
    virtual std::vector<emu::ControllerType> deviceChoices(unsigned) { return {}; }
    virtual unsigned portDevice(unsigned) { return 1; } // RETRO_DEVICE_JOYPAD
    // Savestates (GAME > SAVE STATE, OPEN STATE, PICK STATE): the current slot (0..99,
    // ZSNES's current_zst) and saving or loading it.
    // Cheats (CHEAT menu): the loaded game's list, applied to the game by cheatsChanged().
    virtual std::vector<emu::Cheat>* cheats() { return nullptr; }
    virtual void cheatsChanged() {}
    // CHEAT > SAVE / LOAD: the game's .cht file. Return whether it worked.
    virtual bool saveCheatFile() { return false; }
    virtual bool loadCheatFile() { return false; }
    // CHEAT > SEARCH: the search and the game RAM it looks at, with the system's addresses.
    virtual emu::CheatSearch* cheatSearch() { return nullptr; }
    virtual emu::CheatMemory cheatMemory() { return {}; }
    // GAME > DISC (retroZ): the game's discs; discCount() is 0 when the core can't change them.
    virtual unsigned discCount() { return 0; }
    virtual unsigned discIndex() { return 0; }
    virtual bool trayOpen() { return false; }
    virtual void setTrayOpen(bool) {}
    virtual void insertDisc(unsigned) {}
    virtual std::string discLabel(unsigned) { return {}; }
    virtual int stateSlot() { return 0; }
    virtual void setStateSlot(int) {}
    virtual void saveState() {}
    virtual void loadState() {}
    virtual emu::MovieMode movieMode() { return emu::MovieMode::Inactive; }
    virtual bool movieExists(int) { return false; }
    virtual bool dumpingVideo() { return false; }
    virtual bool movieAction(MovieAction, int, emu::MovieStart, bool) { return false; }
    virtual std::string movieChapter(emu::MovieChapter) { return {}; }
    virtual void movieCounter(bool) {}
    virtual bool netplayAvailable() const { return false; }
    virtual bool netplayActive() const { return false; }
    virtual void startNetplay(bool, std::string_view, unsigned) {}
    virtual void stopNetplay() {}
    virtual std::string_view netplayStatus() const { return {}; }
    // Changes a core option and remembers it for that core.
    virtual void setCoreOption(const std::string&, const std::string&) {}
    // Loads the game again, for options the core reads only then, and goes on where it was.
    virtual void reloadGame() {}
    // VIDEO > SHADER. The host owns the live OpenGL chain and the writable preset directory.
    virtual std::filesystem::path shaderDirectory() { return {}; }
    virtual void loadShader(const std::filesystem::path&) {}
    virtual std::span<const video::ShaderParameter> shaderParameters() { return {}; }
    virtual void setShaderParameter(std::size_t, float) {}
    virtual void saveShader() {}
    // Whether the OS uses a dark appearance (the Blackbird theme's `system` mode).
    virtual bool systemDarkMode() { return true; }
    // Drives or volumes the Load window lists after the directories.
    virtual std::vector<platform::VolumeRoot> volumeRoots() { return platform::volumeRoots(); }
    virtual bool browseFilesInBackground() const { return false; }
};

class Gui {
public:
    Gui(GuiHost& host, config::Settings& settings, WindowButtons buttons = WindowButtons::Sdl);
    ~Gui();
    Gui(const Gui&) = delete;
    Gui& operator=(const Gui&) = delete;

    // StartGUI: show the GUI over `game` (the frozen last frame; null without a game).
    void open(const video::Frame* game, bool gameLoaded,
              std::optional<video::ScaleMode> backdropMode = std::nullopt);
    bool gameLoaded() const { return gameLoaded_; }
    // Whether STATE CONFIRM asks about loading (GUIStatesText5) rather than saving.
    bool stateConfirmLoads() const { return stateConfirmLoads_; }
    // Which part of the CHEAT window has the keyboard (GUIcurrentcheatwin): 0 the list, 1 the
    // code box, 2 the description box. Set by ADD CODE and BROWSE.
    int cheatFocus() const { return cheatFocus_; }
    void setGameInfo(GameInfo info) { gameInfo_ = std::move(info); }
    const GameInfo& gameInfo() const { return gameInfo_; }
    void rememberGame(const std::filesystem::path& path, std::string_view displayName = {});

    // Asks which of `choices` a disc image is for, in the DISC SYSTEM window, then loads it with
    // GuiHost::requestDisc().
    struct DiscQuestion {
        std::filesystem::path path;
        std::vector<const systems::System*> choices;
    };
    void askDiscSystem(const std::filesystem::path& path,
                       std::vector<const systems::System*> choices);
    const DiscQuestion& discQuestion() const { return discQuestion_; }

    // Input, in GUI coordinates (0..255, 0..223).
    void mouseMoved(int x, int y);
    void mouseButton(bool down);
    void key(GuiKey key, char character = 0);

    // Advances the 36 Hz GUI clock (snow, messages, cursor blink).
    void advanceTicks(unsigned ticks) { pendingTicks_ += ticks; }

    void updateBackdrop(const video::Frame* game);

    // Draws a frame: background, effect, windows, menu bar, pointer, message.
    void render();
    const Canvas& canvas() const { return canvas_; }
    const video::Frame& frame() const { return frame_; } // 256x224, 0xFFRRGGBB

    // GUICMessage / GUICTimer: a line of text at the bottom of the GUI for `ticks` (1/36 s).
    void showMessage(GuiText text, unsigned ticks = 50);

    // The look of everything above the backdrop, which settings().gui.theme picks.
    // themeChanged() switches to the chosen theme (or ZSNES's, if this build lacks it);
    // setTheme() puts any theme in its place (tests).
    void themeChanged();
    void setTheme(std::unique_ptr<Theme> theme);
    // The OS switched between light and dark: a theme following it changes.
    void systemAppearanceChanged();

    // --- High-resolution themes ----------------------------------------------------------------
    bool highResolution() const { return theme_->highResolution(); }
    bool systemCursor() const { return theme_->systemCursor(); }
    // The GUI's size on screen in device pixels, which a high-resolution theme draws at. The app
    // sets it before each render().
    void setChromeSize(int width, int height);
    // What a high-resolution theme drew over frame(): straight-alpha 0xAARRGGBB.
    const video::Frame& chrome() const { return chrome_; }
    // Whether render() drew a new chrome since the last call. It only redraws when what the
    // theme was asked to draw changed.
    bool takeChromeChanged() { return std::exchange(chromeChanged_, false); }

    // Rebuilds the palette after the GUI colors changed (GUISetPal).
    void paletteChanged();
    config::Settings& settings() { return settings_; }
    GuiHost& host() { return host_; }
    MenuBar& menuBar() { return menuBar_; }

    // --- Windows ----------------------------------------------------------------------------
    void openWindow(WindowId id);
    void closeWindow(WindowId id, bool restoreMenu = false);
    bool isOpen(WindowId id) const;
    const std::vector<WindowId>& windows() const { return windowOrder_; } // bottom to top
    Screen& screen(WindowId id);

    // --- For screens: ZSNES's mouse holds ----------------------------------------------------
    // GUIPHoldbutton: the button x1..x2, y1..y2 (window-relative) is pressed; it shows pressed
    // while the pointer stays on it and fires Screen::buttonReleased(id) on release over it.
    void holdButton(int x1, int y1, int x2, int y2, int id);
    // GUIHold 3: keep calling Screen::drag with the pointer clamped to this box.
    void holdBox(int x1, int y1, int x2, int y2);
    // GUIHold 2 and friends: keep calling Screen::click with the pointer on row `y`, x1..x2.
    void holdSlider(int x1, int x2, int y);
    bool holding() const { return hold_ != Hold::None; }
    int pressedButton() const { return pressedButtonId_; } // GUICBHold

    // guipresstest / guipresstestb: a box asking for a key or gamepad control (the lines are
    // its text). The next press answers it; Esc answers nullopt. While it is up the rest of
    // the GUI ignores input.
    using BindingAnswer = std::function<void(Gui&, std::optional<input::Binding>)>;
    void promptBinding(std::vector<OwnedText> lines, BindingAnswer answer, bool large = false);
    bool waitingForBinding() const { return static_cast<bool>(promptAnswer_); }
    void bindingPressed(std::optional<input::Binding> binding);

    // GUIDClickTL: ticks left in which a second click counts as a double click.
    unsigned& doubleClickTicks() { return doubleClickTicks_; }
    // GUIScrolTim1/2: the auto-repeat of held scroll arrows.
    unsigned& scrollTimer1() { return scrollTimer1_; }
    unsigned& scrollTimer2() { return scrollTimer2_; }
    // GUILDFlash / GUICCFlash: 0..15, advancing once per tick; text cursors show while bit 3
    // is clear.
    unsigned flash() const { return flash_; }
    void resetFlash() { flash_ = 0; }

    // --- State, for the app and tests --------------------------------------------------------
    MenuId openMenu() const { return menu_; }
    int menuRow() const { return row_; }
    int mouseX() const { return mouseX_; }
    int mouseY() const { return mouseY_; }
    void setMouseVisible(bool visible) { mouseVisible_ = visible; }
    std::string_view message() const {
        if (messageTicks_ == 0) return {};
        return message_.text;
    }
    // Window position, for tests and savewinpos.
    std::pair<int, int> windowPosition(WindowId id) const;

private:
    enum class Hold : std::uint8_t { None, Move, Slider, Box, Button };
    struct WindowState {
        int x = 0;
        int y = 0;
    };

    void processMouse(bool moved);
    void runHolds();
    void clickTopWindow(int relX, int relY);
    void releaseButton();
    void tryMenuItem();
    void menuKey(GuiKey key, char upper);
    void notAvailable(std::string_view what);
    void loadRecent(int slot);
    void refreshRecentMenu();
    void saveWindowPositions();

    GuiHost& host_;
    config::Settings& settings_;
    std::array<std::uint32_t, 256> palette_{};
    bool backdropGame_ = false; // the backdrop shows a frozen game
    std::optional<video::ScaleMode> backdropMode_;
    Canvas background_; // GUIBufferData: the converted backdrop
    Canvas canvas_;
    video::Frame frame_;
    MenuBar menuBar_;
    Snow snow_;
    Effects effects_;
    std::unique_ptr<Theme> theme_; // draws into canvas_, or chrome_ at high resolution
    video::Frame chrome_;
    DisplayList chromeList_; // what chrome_ shows
    bool chromeDirty_ = true;
    bool chromeChanged_ = false;
    GameInfo gameInfo_;
    DiscQuestion discQuestion_;

    // Windows (GUIwinorder, GUIwinposx/y).
    std::vector<WindowId> windowOrder_;
    std::array<WindowState, kWindowCount> windowPos_{};
    std::array<std::unique_ptr<Screen>, kWindowCount> screens_;

    OwnedText message_; // GUICMessage
    std::vector<OwnedText> promptLines_;
    BindingAnswer promptAnswer_;

    // Menu state (GUIcrowpos, GUIcwinpress, GUIOnMenuItm).
    int row_ = 0;
    int windowButtonPressed_ = 0;
    int onMenuItem_ = 0;

    // Mouse (GUImouseposx/y, GUIHold limits, GUICBHold).
    int mouseX_ = 0;
    int mouseY_ = 0;
    int holdStartX_ = 0, holdStartY_ = 0, holdWinX_ = 0, holdWinY_ = 0;
    int holdX1_ = 0, holdY1_ = 0, holdX2_ = 0, holdY2_ = 0, holdId_ = 0; // window-relative
    int pressedButtonId_ = 0;

    // The 36 Hz clock and what it drives.
    unsigned doubleClickTicks_ = 0; // GUIDClickTL
    unsigned scrollTimer1_ = 0;     // GUIScrolTim1
    unsigned scrollTimer2_ = 0;     // GUIScrolTim2
    unsigned flash_ = 0;            // GUILDFlash
    unsigned messageTicks_ = 0;     // GUICTimer
    unsigned pendingTicks_ = 0;
    unsigned snowMover_ = 0; // SnowMover

    WindowButtons buttons_;
    MenuId menu_ = MenuId::None;         // GUIcmenupos
    MenuId previousMenu_ = MenuId::None; // GUIpmenupos
    Hold hold_ = Hold::None;             // GUIHold
    bool gameLoaded_ = false;
    bool stateConfirmLoads_ = false;
    int cheatFocus_ = 0;
    bool mouseDown_ = false;
    bool mouseVisible_ = true;
    bool clickHandled_ = false; // GUIpclicked
    bool promptLarge_ = false;
};

// The default position and size of each ZSNES window (GUIwinposxo/yo, GUIwinsizex/y).
struct WindowGeometry {
    int x, y, width, height;
};
WindowGeometry defaultWindowGeometry(WindowId id);

} // namespace retroz::gui
