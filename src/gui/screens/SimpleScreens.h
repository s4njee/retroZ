// RESET GAME, ABOUT and GUI OPTIONS.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Screen.h"
#include "systems/Bios.h"

#include <vector>

namespace retroz::gui {

class ResetScreen final : public Screen {
public:
    ResetScreen() : Screen(WindowId::Reset) {}
    std::string_view title() const override { return "RESET GAME"; }
    void opened(Gui&) override { choice_ = 1; } // GUICResetPos: NO
    void draw(Gui& gui, Painter& p) override;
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
    void draw(Gui& gui, Painter& p) override;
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
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

private:
    int palette_ = 0; // CurPalSelect: 0 = background, 1 = title, 2 = window
};

// retroZ's BIOS window (CONFIG > BIOS), in ZSNES's style: the BIOS folder and each BIOS file
// the default cores use, found, missing or a bad dump.
class BiosScreen final : public Screen {
public:
    BiosScreen() : Screen(WindowId::Bios) {}
    std::string_view title() const override { return "BIOS"; }
    void opened(Gui& gui) override;
    void draw(Gui& gui, Painter& p) override;
    void click(Gui&, int x, int y) override;
    void key(Gui&, GuiKey key, char, char) override;
    void showSystem(systems::SystemId system);

private:
    void scrollTo(int first);
    std::vector<systems::BiosStatus> status_;
    int first_ = 0;
};

} // namespace retroz::gui
