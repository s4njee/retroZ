// A ZSNES GUI window: its drawing (DisplayGUI*), mouse handling (DisplayGUI*Click) and keys
// (GUI*Keys). One subclass per window, in src/gui/screens/.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Painter.h"
#include "gui/Window.h"

#include <cstdint>
#include <string_view>

namespace retroz::gui {

class Gui;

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
    Backspace,
    Tab,
    Character, // a printable ASCII character, passed separately
};

// ZSNES window numbers (the order of GUIwinposxo and DisplayBoxes).
enum class WindowId : std::uint8_t {
    None = 0,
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
    // retroZ additions, numbered after ZSNES's own.
    CoreOptions,
    Bios,
    Disc,
    DiscSystem,
    Cores,
};
inline constexpr std::size_t kWindowCount = 27; // ids 1..26

class Screen {
public:
    explicit Screen(WindowId id) : id_(id) {}
    virtual ~Screen() = default;
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;

    WindowId id() const { return id_; }
    virtual std::string_view title() const = 0;
    // The window size (GUIwinsizex, GUIwinsizey), which a few windows change while open.
    virtual int width() const;
    virtual int height() const;

    // The window was opened (or reopened from the menu).
    virtual void opened(Gui&) {}
    virtual void closed(Gui&) {}
    virtual void draw(Gui&, Painter&) = 0;
    // A click in the body, window-relative (DisplayGUI*Click). Also called every frame during
    // a slider hold, with the pointer clamped to the slider (GUIHold 2, 5, 6, 7).
    virtual void click(Gui&, int, int) {}
    // Every frame during a box hold (GUIHold 3, GUIWindowMove), pointer clamped to the box.
    virtual void drag(Gui&, int, int) {}
    // A held button (GUIPHoldbutton) was released over itself.
    virtual void buttonReleased(Gui&, int) {}
    // A key while this window is in front (GUI*Keys). `upper` is `character` uppercased.
    virtual void key(Gui&, GuiKey, char, char) {}
    // Whether this window wants Esc itself instead of closing (waiting for a key to bind).
    virtual bool wantsEscape() const { return false; }
    // The 36 Hz GUI clock ticked (GUI36hzcall).
    virtual void tick(Gui&) {}
    // The GUI was opened again over the game (StartGUI) with this window still open.
    virtual void guiReopened(Gui&) {}

private:
    WindowId id_;
};

} // namespace retroz::gui
