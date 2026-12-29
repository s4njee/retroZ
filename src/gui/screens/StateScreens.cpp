// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/StateScreens.h"

#include "gui/Gui.h"
#include "gui/Utf8.h"
#include "gui/screens/ConfigScreens.h"
#include "gui/screens/Screens.h"

#include <array>
#include <cctype>

#include <string>

namespace retroz::gui {

using widgets::hitsRadio;
using widgets::inArea;

// --- STATE CONFIRM ---------------------------------------------------------------------------

void StateConfirmScreen::draw(Gui& gui, Painter& p) {
    // The red box marks the keyboard choice.
    if (choice_ != 0) {
        p.marker(79, 29, 117, 42);
    } else {
        p.marker(19, 29, 57, 42);
    }
    const auto base = ButtonTone::Dialog;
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

void StateSelectScreen::draw(Gui& gui, Painter& p) {
    const int slot = gui.host().stateSlot();
    p.textYellow(6, 16, "SELECT SAVE SLOT:");
    for (int d = 0; d < 10; ++d) {
        p.text(radioX(d) + 11, radioY(d) + 3, std::string(1, static_cast<char>('0' + d)));
    }
    p.textYellow(6, 61, "SLOT LEVEL:");
    for (int d = 0; d < 10; ++d) p.radio(radioX(d), radioY(d), slot % 10 == d, "");

    p.sunkenBox(72, 59, 90, 66); // the slot level box
    p.textGreen(83, 61, std::string(1, static_cast<char>('0' + slot / 10)));
    const auto base = ButtonTone::Standard;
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

// --- DISC (retroZ) ----------------------------------------------------------------------------

namespace {

constexpr unsigned kDiscRows = 6;
constexpr std::array<std::pair<int, config::Hotkey>, 3> kDiscKeys{{
    {117, config::Hotkey::DiscEject},
    {127, config::Hotkey::DiscNext},
    {137, config::Hotkey::DiscPrevious},
}};

} // namespace

void DiscScreen::draw(Gui& gui, Painter& p) {
    auto& host = gui.host();
    const unsigned count = host.discCount();
    p.textYellow(6, 16, "SELECT DISC:");
    for (unsigned i = 0; i < count && i < kDiscRows; ++i) {
        std::string label = host.discLabel(i);
        for (char& c : label) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (utf8Length(label) > 27) label = std::string(utf8Substr(label, 0, 24)) + "...";
        p.radio(11, 26 + 10 * static_cast<int>(i), host.discIndex() == i, label);
    }
    const bool open = host.trayOpen();
    p.textYellow(6, 92, "TRAY:");
    p.text(42, 92, GuiText::label(open ? "OPEN" : "CLOSED"));
    const auto base = ButtonTone::Standard;
    p.button(110, 88, 190, 99, GuiText::label(open ? "CLOSE TRAY" : "OPEN TRAY"),
             gui.pressedButton() == 90, base);
    p.textYellow(6, 107, "SHORTCUTS:");
    static constexpr std::array<std::string_view, 3> kLabels{"OPEN/CLOSE TRAY", "NEXT DISC",
                                                             "PREVIOUS DISC"};
    for (std::size_t i = 0; i < kDiscKeys.size(); ++i) {
        const auto [y, hotkey] = kDiscKeys[i];
        p.keyField(10, y, gui.settings().hotkeys[static_cast<std::size_t>(hotkey)].shortName());
        p.text(40, y + 2, GuiText::label(kLabels[i]));
    }
}

void DiscScreen::click(Gui& gui, int x, int y) {
    auto& host = gui.host();
    for (unsigned i = 0; i < host.discCount() && i < kDiscRows; ++i) {
        if (hitsRadio(x, y, 11, 26 + 10 * static_cast<int>(i)) && host.discIndex() != i) {
            host.insertDisc(i);
        }
    }
    if (inArea(x, y, 110, 88, 190, 99)) gui.holdButton(110, 88, 190, 99, 90);
    for (const auto& [boxY, hotkey] : kDiscKeys) {
        if (inArea(x, y, 11, boxY + 1, 30, boxY + 7)) {
            promptHotkey(gui, hotkey);
            return;
        }
    }
}

void DiscScreen::buttonReleased(Gui& gui, int button) {
    if (button == 90) gui.host().setTrayOpen(!gui.host().trayOpen());
}

void DiscScreen::key(Gui& gui, GuiKey key, char character, char upper) {
    auto& host = gui.host();
    if (upper == 'O' || upper == 'C') host.setTrayOpen(!host.trayOpen());
    if (key == GuiKey::Character && character >= '1' && character <= '9') {
        const auto index = static_cast<unsigned>(character - '1');
        if (index < host.discCount()) host.insertDisc(index);
    }
}

// --- DISC SYSTEM (retroZ) -----------------------------------------------------------------------

namespace {
constexpr int kSystemRows = 7; // more than the systems that share a kind of disc image
constexpr int kSystemTop = 48; // the first row, 7 pixels each as in the Load window
constexpr int kSystemRight = 193;
} // namespace

void DiscSystemScreen::draw(Gui& gui, Painter& p) {
    const auto& [path, choices] = gui.discQuestion();
    p.textYellow(6, 16, "WHICH SYSTEM IS THIS DISC FOR?");
    p.text(6, 32, platform::pathToUtf8(path.filename()), Ink::Label, {.maxChars = 31});
    p.sunkenBox(5, kSystemTop - 2, kSystemRight, kSystemTop + 7 * kSystemRows + 2);
    if (!choices.empty()) p.cursorBar(5, kSystemRight, kSystemTop + 7 * cursor_, 7);
    for (int i = 0; i < kSystemRows && i < static_cast<int>(choices.size()); ++i) {
        const auto& system = *choices[static_cast<std::size_t>(i)];
        std::string name(system.name.substr(0, system.name.find(" / ")));
        for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const int y = kSystemTop + 2 + 7 * i;
        p.text(8, y, name, Ink::Value, {.maxChars = 20});
        p.text(132, y, systems::releaseTierName(system.releaseTier), Ink::Label);
    }
    p.text(6, 109, "RETROZ WILL REMEMBER");
    p.button(150, 105, 193, 116, "LOAD", gui.pressedButton() == 91, ButtonTone::Standard);
}

void DiscSystemScreen::click(Gui& gui, int x, int y) {
    if (inArea(x, y, 150, 105, 193, 116)) gui.holdButton(150, 105, 193, 116, 91);
    const auto count = static_cast<int>(gui.discQuestion().choices.size());
    const int row = (y - kSystemTop) / 7;
    if (!inArea(x, y, 5, kSystemTop, kSystemRight, kSystemTop + 7 * kSystemRows - 1) ||
        row >= count)
        return;
    cursor_ = row;
    if (gui.doubleClickTicks() != 0 && lastClick_ == row) {
        gui.doubleClickTicks() = 0;
        load(gui);
        return;
    }
    gui.doubleClickTicks() = 30;
    lastClick_ = row;
}

void DiscSystemScreen::buttonReleased(Gui& gui, int button) {
    if (button == 91) load(gui);
}

void DiscSystemScreen::key(Gui& gui, GuiKey key, char, char) {
    const auto count = static_cast<int>(gui.discQuestion().choices.size());
    if (key == GuiKey::Up && cursor_ > 0) --cursor_;
    if (key == GuiKey::Down && cursor_ + 1 < count) ++cursor_;
    if (key == GuiKey::Enter) load(gui);
}

void DiscSystemScreen::load(Gui& gui) {
    const Gui::DiscQuestion question = gui.discQuestion();
    if (cursor_ >= static_cast<int>(question.choices.size())) return;
    gui.closeWindow(id());
    const auto system = question.choices[static_cast<std::size_t>(cursor_)]->id;
    gui.host().requestDisc(question.path, system, [&gui, path = question.path] {
        gui.rememberGame(path);
        gui.closeWindow(WindowId::Load);
    });
}

} // namespace retroz::gui
