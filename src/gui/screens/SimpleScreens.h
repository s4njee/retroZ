// RESET GAME, ABOUT and GUI OPTIONS.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Screen.h"

namespace retroz::gui {

class ResetScreen final : public Screen {
public:
    ResetScreen() : Screen(WindowId::Reset) {}
    std::string_view title() const override { return "RESET GAME"; }
    void opened(Gui&) override { choice_ = 1; } // GUICResetPos: NO
    void draw(Gui& gui, WindowPainter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int id) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

private:
    int choice_ = 1; // 0 = YES, 1 = NO
};

class AboutScreen final : public Screen {
public:
    AboutScreen() : Screen(WindowId::About) {}
    std::string_view title() const override { return "ABOUT"; }
    void draw(Gui& gui, WindowPainter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int id) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

private:
    bool easterEgg_ = false; // EEgg
};

class GuiOptionsScreen final : public Screen {
public:
    GuiOptionsScreen() : Screen(WindowId::GuiOptions) {}
    std::string_view title() const override { return "GUI OPTIONS"; }
    void draw(Gui& gui, WindowPainter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

private:
    int palette_ = 0; // CurPalSelect: 0 = background, 1 = title, 2 = window
};

} // namespace retroz::gui
