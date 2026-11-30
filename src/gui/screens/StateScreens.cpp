// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/StateScreens.h"

#include "gui/Gui.h"
#include "gui/screens/Screens.h"

#include <string>

namespace retroz::gui {

using widgets::hitsRadio;
using widgets::inArea;

// --- STATE CONFIRM ---------------------------------------------------------------------------

void StateConfirmScreen::draw(Gui& gui, WindowPainter& p) {
    // The red box marks the keyboard choice.
    const std::uint8_t red = p.front() ? 224 : 225;
    if (choice_ != 0) {
        p.fill(79, 29, 117, 42, red);
    } else {
        p.fill(19, 29, 57, 42, red);
    }
    const std::uint8_t base = p.buttonTextBase();
    p.button(20, 30, 56, 41, "YES", gui.pressedButton() == 10, base);
    p.button(80, 30, 116, 41, "NO", gui.pressedButton() == 11, base);
    p.textYellow(6, 16, gui.stateConfirmLoads() ? "OKAY TO LOAD STATE?" : "OKAY TO SAVE STATE?");
}

void StateConfirmScreen::click(Gui& gui, int x, int y) {
    // DisplayGUIStatesClick: GUIPHoldbutton for YES (10) and NO (11).
    if (inArea(x, y, 20, 30, 56, 41)) gui.holdButton(20, 30, 56, 41, 10);
    if (inArea(x, y, 80, 30, 116, 41)) gui.holdButton(80, 30, 116, 41, 11);
}

void StateConfirmScreen::confirm(Gui& gui) {
    // GUIProcStates: close the window, then save or load (statesaver / loadstate2).
    const bool load = gui.stateConfirmLoads();
    gui.closeWindow(id());
    if (load) {
        gui.host().loadState();
    } else {
        gui.host().saveState();
    }
}

void StateConfirmScreen::buttonReleased(Gui& gui, int button) {
    if (button == 10) {
        confirm(gui);
    } else {
        gui.closeWindow(id());
    }
}

void StateConfirmScreen::key(Gui& gui, GuiKey key, char, char upper) {
    // GUIStateKeys (as GUIResetKeys).
    if (key == GuiKey::Left) choice_ = 0;
    if (key == GuiKey::Right) choice_ = 1;
    bool yes = upper == 'Y';
    bool no = upper == 'N';
    if (key == GuiKey::Enter) (choice_ == 0 ? yes : no) = true;
    if (yes) {
        confirm(gui);
    } else if (no) {
        gui.closeWindow(id(), true);
    }
}

// --- STATE SELECT ----------------------------------------------------------------------------

namespace {

constexpr int radioX(int digit) { return 10 + 20 * (digit % 5); }
constexpr int radioY(int digit) { return digit < 5 ? 28 : 43; }

} // namespace

void StateSelectScreen::draw(Gui& gui, WindowPainter& p) {
    const int slot = gui.host().stateSlot();
    p.textYellow(6, 16, "SELECT SAVE SLOT:");
    for (int d = 0; d < 10; ++d) {
        p.text(radioX(d) + 11, radioY(d) + 3, std::string(1, static_cast<char>('0' + d)));
    }
    p.textYellow(6, 61, "SLOT LEVEL:");
    for (int d = 0; d < 10; ++d) p.radio(radioX(d), radioY(d), slot % 10 == d, "");

    p.sunkenBox(72, 59, 90, 66); // the slot level box
    p.textGreen(83, 61, std::string(1, static_cast<char>('0' + slot / 10)));
    const std::uint8_t base = p.front() ? 217 : 211;
    p.button(94, 59, 102, 67, "+", gui.pressedButton() == 80, base, -2, -1);
    p.button(105, 59, 113, 67, "-", gui.pressedButton() == 81, base, -2, -1);
}

void StateSelectScreen::click(Gui& gui, int x, int y) {
    // DisplayGUIChoseSaveClick.
    int level = gui.host().stateSlot() / 10;
    int digit = gui.host().stateSlot() % 10;
    if (inArea(x, y, 94, 59, 102, 67) && !gui.holding()) {
        gui.holdButton(94, 59, 102, 67, 80);
        if (level != 9) ++level;
    }
    if (inArea(x, y, 105, 59, 113, 67) && !gui.holding()) {
        gui.holdButton(105, 59, 113, 67, 81);
        if (level != 0) --level;
    }
    for (int d = 0; d < 10; ++d) {
        if (hitsRadio(x, y, radioX(d), radioY(d))) digit = d;
    }
    gui.host().setStateSlot(level * 10 + digit);
}

void StateSelectScreen::key(Gui& gui, GuiKey key, char character, char) {
    // GUIStateSelKeys.
    if (key == GuiKey::Enter) {
        gui.closeWindow(id(), true);
        return;
    }
    const int slot = gui.host().stateSlot();
    int digit = slot % 10;
    switch (key) {
    case GuiKey::Left: digit = digit == 0 ? 4 : digit == 5 ? 9 : digit - 1; break;
    case GuiKey::Right: digit = digit == 4 ? 0 : digit == 9 ? 5 : digit + 1; break;
    case GuiKey::Up:
    case GuiKey::Down: digit = digit >= 5 ? digit - 5 : digit + 5; break;
    case GuiKey::PageUp:
        if (slot < 90) gui.host().setStateSlot(slot + 10);
        return;
    case GuiKey::PageDown:
        if (slot >= 10) gui.host().setStateSlot(slot - 10);
        return;
    case GuiKey::Character:
        if (character < '0' || character > '9') return;
        digit = character - '0';
        break;
    default: return;
    }
    gui.host().setStateSlot(slot / 10 * 10 + digit);
}

} // namespace retroz::gui
