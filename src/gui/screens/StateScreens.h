// STATE SELECT (2) and STATE CONFIRM (14): GAME > PICK STATE, SAVE STATE and OPEN STATE.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Screen.h"

namespace retroz::gui {

// DisplayGUIStates: "OKAY TO SAVE STATE?" / "OKAY TO LOAD STATE?" with YES and NO.
class StateConfirmScreen final : public Screen {
public:
    StateConfirmScreen() : Screen(WindowId::StateConfirm) {}
    std::string_view title() const override { return "STATE CONFIRM"; }
    void opened(Gui&) override { choice_ = 1; } // GUICStatePos: NO
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

private:
    void confirm(Gui& gui);
    int choice_ = 1; // 0 = YES, 1 = NO
};

// DisplayGUIChoseSave: ten radio buttons for the slot and the SLOT LEVEL (tens) with + and -.
class StateSelectScreen final : public Screen {
public:
    StateSelectScreen() : Screen(WindowId::ChooseSave) {}
    std::string_view title() const override { return "STATE SELECT"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
};

// retroZ's DISC window (GAME > DISC): the game's discs, the tray and the disc shortcuts.
class DiscScreen final : public Screen {
public:
    DiscScreen() : Screen(WindowId::Disc) {}
    std::string_view title() const override { return "DISC"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
};

// retroZ's DISC SYSTEM window: which system a disc image is for, when the disc doesn't show it
// (Gui::askDiscSystem).
class DiscSystemScreen final : public Screen {
public:
    DiscSystemScreen() : Screen(WindowId::DiscSystem) {}
    std::string_view title() const override { return "DISC SYSTEM"; }
    void opened(Gui&) override { cursor_ = 0; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

private:
    void load(Gui& gui);
    int cursor_ = 0;
    int lastClick_ = -1;
};

} // namespace retroz::gui
