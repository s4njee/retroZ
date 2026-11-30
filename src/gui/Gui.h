// The ZSNES GUI: state, input handling and rendering, ported from ZSNES 1.51 (StartGUI,
// ProcessMouseButtons, GUIgetcurrentinput and GUITryMenuItem in src/gui/).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Canvas.h"
#include "gui/Menu.h"
#include "gui/Palette.h"
#include "gui/Snow.h"
#include "gui/Window.h"
#include "video/Frame.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace retroz::gui {

// What the GUI asks the application to do.
class GuiHost {
public:
    virtual ~GuiHost() = default;
    virtual void resumeGame() = 0;       // GAME > RUN, or Esc (GUIQuit = 2)
    virtual void quit() = 0;             // GAME > QUIT, or the window's x button (GUIQuit = 1)
    virtual void resetGame() = 0;        // after RESET is confirmed; the GUI closes afterwards
    virtual void toggleFullscreen() = 0; // the menu bar's fullscreen button
    virtual void minimize() = 0;         // the menu bar's minimize button (Windows layout)
};

// Keys the GUI understands. Gamepads are mapped onto these, as ZSNES's JoyPad1Move did.
enum class GuiKey : std::uint8_t {
    Up,
    Down,
    Left,
    Right,
    Home,
    End,
    PageUp,
    PageDown,
    Enter,
    Escape,
    Character, // a printable character, passed separately
};

// ZSNES window numbers (the order of GUIwinposxo and DisplayBoxes).
enum class WindowId : std::uint8_t {
    Load = 1,
    ChooseSave,
    Input,
    Options,
    Video,
    Sound,
    Cheat,
    NetPlay,
    GameKeys,
    GuiOptions,
    About,
    Reset,
    CheatSearch,
    StateConfirm,
    Movie,
    Combo,
    AddOns,
    ChipConfig,
    Paths,
    Saves,
    Speed,
};

struct GuiOptions {
    GuiColors colors;
    bool snow = true;        // GUIEffect = 1
    bool mouseShadow = true; // mouseshad
    // esctomenu: what is open when the GUI appears. 1 = the GAME menu (ZSNES's default),
    // 0 = whatever was open last time, 2 = nothing.
    int escToMenu = 1;
    WindowButtons buttons = WindowButtons::Sdl;
};

class Gui {
public:
    explicit Gui(GuiHost& host, GuiOptions options = {});

    // StartGUI: show the GUI over `game` (the frozen last frame; null without a game).
    void open(const video::Frame* game, bool gameLoaded);
    bool gameLoaded() const { return gameLoaded_; }

    // Input, in GUI coordinates (0..255, 0..223).
    void mouseMoved(int x, int y);
    void mouseButton(bool down);
    void key(GuiKey key, char character = 0);

    // Advances the 36 Hz GUI clock (snow, messages, cursor blink).
    void advanceTicks(unsigned ticks) { pendingTicks_ += ticks; }

    // Draws a frame: background, snow, windows, menu bar, pointer, message.
    void render();
    const Canvas& canvas() const { return canvas_; }
    const video::Frame& frame() const { return frame_; } // 256x224, 0xFFRRGGBB

    // GUICMessage / GUICTimer: a line of text at the bottom of the GUI for `ticks` (1/36 s).
    void showMessage(std::string_view text, unsigned ticks = 50);

    void setOptions(const GuiOptions& options);
    const GuiOptions& options() const { return options_; }
    MenuBar& menuBar() { return menuBar_; }

    // --- State, for the app and tests --------------------------------------------------------
    MenuId openMenu() const { return menu_; }
    int menuRow() const { return row_; }
    const std::vector<WindowId>& windows() const { return windowOrder_; } // bottom to top
    void openWindow(WindowId id);
    int mouseX() const { return mouseX_; }
    int mouseY() const { return mouseY_; }
    void setMouseVisible(bool visible) { mouseVisible_ = visible; }

private:
    struct WindowState {
        int x = 0;
        int y = 0;
    };
    // A pressed window button that triggers on release (GUIHold = 4).
    struct ButtonHold {
        int x1 = 0, y1 = 0, x2 = 0, y2 = 0; // window-relative
        int id = 0;                         // GUICBHold2
    };

    void processMouse(bool moved);
    void clickTopWindow(int relX, int relY);
    void releaseButton();
    void closeTopWindow(bool restoreMenu);
    void tryMenuItem();
    void menuKey(GuiKey key, char upper);
    void windowKey(WindowId id, GuiKey key, char upper);
    void notAvailable(std::string_view what);

    void drawWindow(WindowId id, int depth);
    void drawResetWindow(const WindowStyle& style);

    GuiHost& host_;
    GuiOptions options_;
    std::array<std::uint32_t, 256> palette_{};
    Canvas background_; // GUIBufferData: the converted backdrop
    Canvas canvas_;
    video::Frame frame_;
    MenuBar menuBar_;
    Snow snow_;
    bool gameLoaded_ = false;

    // Menu state (GUIcmenupos, GUIpmenupos, GUIcrowpos, GUIcwinpress, GUIOnMenuItm).
    MenuId menu_ = MenuId::None;
    MenuId previousMenu_ = MenuId::None;
    int row_ = 0;
    int windowButtonPressed_ = 0;
    int onMenuItem_ = 0;

    // Windows (GUIwinorder, GUIwinposx/y).
    std::vector<WindowId> windowOrder_;
    std::array<WindowState, 22> windowPos_{};

    // Mouse (GUImouseposx/y, GUIpclicked, GUIHold, GUICBHold).
    int mouseX_ = 0;
    int mouseY_ = 0;
    bool mouseDown_ = false;
    bool mouseVisible_ = true;
    bool clickHandled_ = false;
    int hold_ = 0;
    int holdStartX_ = 0, holdStartY_ = 0, holdWinX_ = 0, holdWinY_ = 0;
    ButtonHold buttonHold_;
    int pressedButtonId_ = 0;

    // Per-window state.
    int resetChoice_ = 1; // GUICResetPos: 0 = YES, 1 = NO

    std::string message_;
    unsigned messageTicks_ = 0;
    unsigned pendingTicks_ = 0;
};

// The default position and size of each ZSNES window (GUIwinposxo/yo, GUIwinsizex/y).
struct WindowGeometry {
    int x, y, width, height;
};
WindowGeometry defaultWindowGeometry(WindowId id);

} // namespace retroz::gui
