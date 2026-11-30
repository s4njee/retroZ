// CHEAT (7): ADD CODE and BROWSE, and CHEAT SEARCH (13).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Screen.h"

#include <cstdint>
#include <string>

namespace retroz::gui {

// DisplayGUICheat: the game's cheats, a code box and a description box.
class CheatScreen final : public Screen {
public:
    CheatScreen() : Screen(WindowId::Cheat) {}
    std::string_view title() const override { return "CHEAT"; }
    void opened(Gui& gui) override;
    void draw(Gui& gui, WindowPainter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
    int focus() const { return focus_; }
    int cursor() const { return cursor_; }

private:
    void add(Gui& gui);
    void remove(Gui& gui);
    void toggle(Gui& gui) const;
    void moveCursor(Gui& gui, int to);

    int focus_ = 0; // GUIcurrentcheatwin
    int cursor_ = 0;
    int view_ = 0;
    std::string code_; // GUICheatTextZ1, 14 characters
    std::string desc_; // GUICheatTextZ2, 18 characters
};

// DisplayGUISearch: choose a size and search type (CheatWinMode 0), search (1), view the
// results (2) and turn one into a cheat (3).
class CheatSearchScreen final : public Screen {
public:
    CheatSearchScreen() : Screen(WindowId::CheatSearch) {}
    std::string_view title() const override { return "CHEAT SEARCH"; }
    int width() const override;
    int height() const override;
    void draw(Gui& gui, WindowPainter& p) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
    void guiReopened(Gui& gui) override;
    int mode() const { return mode_; }

private:
    void start(Gui& gui);
    void runSearch(Gui& gui);
    void addCheat(Gui& gui);
    void type(std::string& field, std::size_t limit, GuiKey key, char character, bool value) const;
    std::uint32_t maxValue() const;
    std::string format(std::uint32_t value) const;
    bool overValue() const; // CSOverValue: the typed value doesn't fit the size

    int mode_ = 0;           // CheatWinMode
    int size_ = 0;           // CheatSrcByteSize: bytes - 1
    int base_ = 0;           // CheatSrcByteBase: 0 decimal, 1 hex
    int type_ = 0;           // CheatSrcSearchType: 0 exact, 1 comparative
    int compare_ = 0;        // CheatCompareValue
    bool upperOnly_ = false; // CheatUpperByteOnly
    std::string input_;      // CSInputDisplay
    std::string desc_;       // CSDescDisplay
    int box_ = 0;            // CurCStextpos in mode 3: 0 the value, 1 the description
    int cursor_ = 0;
    int view_ = 0;
    std::uint32_t entry_ = 0; // the address chosen for ADD (curentryval)
};

} // namespace retroz::gui
