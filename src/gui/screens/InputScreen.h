// INPUT DEVICE (window 3). Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ.
// GPL-2.0-only (see assets/zsnes/PROVENANCE.md).
#pragma once

#include "config/Settings.h"
#include "gui/Screen.h"
#include "gui/screens/FileList.h"

namespace retroz::gui {

class InputScreen final : public Screen {
public:
    InputScreen() : Screen(WindowId::Input) {}
    std::string_view title() const override { return "INPUT DEVICE"; }
    void opened(Gui& gui) override;
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void drag(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

    int player() const { return tab_; }
    int deviceCursor() const { return cursor_; }
    // Whether the key boxes show MORE KEYS (L2, R2, L3, R3, the right stick) in place of the
    // turbo buttons and diagonals.
    bool moreKeys() const { return more_; }

private:
    config::PlayerInput& player(Gui& gui) const;
    void freshSelect(Gui& gui);

    int tab_ = 0;    // GUIInputTabs - 1 (cplayernum)
    int cursor_ = 1; // GUIcurrentinputcursloc
    int view_ = 0;   // GUIcurrentinputviewloc
    bool more_ = false;
};

} // namespace retroz::gui
