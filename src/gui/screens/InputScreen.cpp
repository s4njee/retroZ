// INPUT DEVICE (window 3): DisplayGUIInput, DisplayGUIInputClick, GUIInputKeys, SetDevice
// and the key prompts (guipresstest, guipresstestb).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/InputScreen.h"

#include "gui/Gui.h"
#include "gui/Utf8.h"
#include "gui/screens/Screens.h"
#include "input/InputManager.h"

#include <libretro.h>

#include <array>
#include <memory>

namespace retroz::gui {
namespace {

using config::Control;
using widgets::hitsCheckbox;
using widgets::inArea;

// GUIInputNames for ZSNES's SDL build.
constexpr std::array<std::string_view, 2> kDevices{"NONE", "KEYBOARD/GAMEPAD"};
constexpr int kDeviceRows = 5;

struct KeyBox {
    int x, y; // the inner box (DGOptnsDrawBox2); its border sits one pixel up and left
    Control control;
};
// GUIInputDispAll.
constexpr std::array<KeyBox, config::kControlCount> kBoxes{{
    {45, 102, Control::Up},        {45, 112, Control::Down},       {45, 122, Control::Left},
    {45, 132, Control::Right},     {45, 142, Control::Start},      {45, 152, Control::Select},
    {85, 102, Control::A},         {85, 112, Control::B},          {85, 122, Control::X},
    {85, 132, Control::Y},         {85, 142, Control::L},          {85, 152, Control::R},
    {125, 102, Control::TurboX},   {125, 112, Control::TurboY},    {125, 122, Control::TurboL},
    {165, 102, Control::TurboA},   {165, 112, Control::TurboB},    {165, 122, Control::TurboR},
    {125, 142, Control::DownLeft}, {125, 152, Control::DownRight}, {165, 142, Control::UpLeft},
    {165, 152, Control::UpRight},
}};

// The order SET KEYS asks in (guipresstext4b).
constexpr std::array<std::pair<Control, std::string_view>, 12> kSetKeys{{
    {Control::Up, "FOR UP"},
    {Control::Down, "FOR DOWN"},
    {Control::Left, "FOR LEFT"},
    {Control::Right, "FOR RIGHT"},
    {Control::Start, "FOR START"},
    {Control::Select, "FOR SELECT"},
    {Control::A, "FOR A (RIGHT BUTTON)"},
    {Control::B, "FOR B (DOWN BUTTON)"},
    {Control::X, "FOR X (TOP BUTTON)"},
    {Control::Y, "FOR Y (LEFT BUTTON)"},
    {Control::L, "FOR THE L BUTTON"},
    {Control::R, "FOR THE R BUTTON"},
}};

std::string_view descriptor(Gui& gui, unsigned player, Control control) {
    const int button = input::retroButtonForControl(control);
    return button < 0 ? std::string_view{}
                      : gui.host().inputLabel(player, static_cast<unsigned>(button));
}

bool showsControl(Gui& gui, unsigned player, Control control) {
    using systems::SystemId;
    const auto system = gui.gameInfo().systemId;
    if (system != SystemId::NES && system != SystemId::GB && system != SystemId::GBC &&
        system != SystemId::GBA)
        return true;
    if (!descriptor(gui, player, control).empty()) return true;
    switch (input::retroButtonForControl(control)) {
    case RETRO_DEVICE_ID_JOYPAD_X:
    case RETRO_DEVICE_ID_JOYPAD_Y: return false;
    case RETRO_DEVICE_ID_JOYPAD_L:
    case RETRO_DEVICE_ID_JOYPAD_R: return system == SystemId::GBA;
    default: return true;
    }
}

void drawBindingLabel(Gui& gui, Painter& p, unsigned player, Control control, int x, int y,
                      std::string_view fallback, std::size_t maxChars) {
    if (!showsControl(gui, player, control)) return;
    const std::string_view label = descriptor(gui, player, control);
    if (!label.empty() && utf8Length(label) <= maxChars) {
        p.text(x, y, label);
    } else {
        p.text(x, y, GuiText::label(fallback));
    }
}

// guipresstestb, one key after another. Esc skips a key and keeps its binding.
void askNext(Gui& gui, std::size_t player, std::size_t step) {
    const auto port = static_cast<unsigned>(player);
    while (step < kSetKeys.size() && !showsControl(gui, port, kSetKeys[step].first)) ++step;
    if (step == kSetKeys.size()) {
        gui.host().settingsChanged();
        return;
    }
    const auto [control, fallback] = kSetKeys[step];
    const auto label = descriptor(gui, port, control);
    gui.promptBinding(
        {"ENTER THE KEY", "OR BUTTON TO USE",
         // The control's name is the core's, so it's data; ZSNES's font has no lower case.
         label.empty() ? OwnedText(GuiText::label(fallback))
                       : OwnedText("for " + std::string(label.substr(0, 16))),
         "(ESC TO SKIP)"},
        [player, step](Gui& g, std::optional<input::Binding> b) {
            if (b) g.settings().input.players[player][kSetKeys[step].first] = *b;
            askNext(g, player, step + 1);
        },
        true);
}

} // namespace

config::PlayerInput& InputScreen::player(Gui& gui) const {
    return gui.settings().input.players[static_cast<std::size_t>(tab_)];
}

void InputScreen::freshSelect(Gui& gui) {
    // GUIFreshInputSelect: the list cursor jumps to the player's device.
    cursor_ = player(gui).device;
    view_ = centeredView(cursor_, static_cast<int>(kDevices.size()), kDeviceRows);
}

void InputScreen::opened(Gui& gui) { freshSelect(gui); }

void InputScreen::draw(Gui& gui, Painter& p) {
    const auto& in = gui.settings().input;
    const config::PlayerInput& pl = player(gui);

    static constexpr std::array<std::string_view, 5> kTabs{"#1", "#2", "#3", "#4", "#5"};
    p.tabs(kTabs, tab_);
    p.textYellow(6, 26, "DEVICE:");
    p.textYellow(60, 83, GuiText::label(kDevices[static_cast<std::size_t>(pl.device)]));
    p.textYellow(6, 83, "CURRENT:");
    p.textYellow(6, 94, "KEYS:");
    const auto port = static_cast<unsigned>(tab_);
    constexpr std::array<std::string_view, 6> kDirections{"    UP", "  DOWN", "  LEFT",
                                                          " RIGHT", " START", "SELECT"};
    constexpr std::array<std::string_view, 6> kFaceButtons{"A", "B", "X", "Y", "L", "R"};
    for (std::size_t i = 0; i < kDirections.size(); ++i) {
        const int y = 104 + 10 * static_cast<int>(i);
        drawBindingLabel(gui, p, port, kBoxes[i].control, 6, y, kDirections[i], 6);
        drawBindingLabel(gui, p, port, kBoxes[i + kDirections.size()].control, 76, y,
                         kFaceButtons[i], 1);
    }
    p.textYellow(116, 94, "TURBO:");
    constexpr std::array<std::string_view, 6> kTurboButtons{"X", "Y", "L", "A", "B", "R"};
    for (std::size_t i = 0; i < kTurboButtons.size(); ++i) {
        const KeyBox& box = kBoxes[i + kDirections.size() + kFaceButtons.size()];
        drawBindingLabel(gui, p, port, box.control, box.x - 9, box.y + 2, kTurboButtons[i], 1);
    }
    p.textYellow(113, 134, "DIAGONALS:");
    p.text(153, 144, "UL");
    p.text(153, 154, "UR");
    p.text(113, 144, "DL");
    p.text(113, 154, "DR");

    // ZSNES's per-game input files (GAME SPECIFIC) become retroZ's per-game settings.
    p.checkbox(5, 160, in.gameSpecific, "GAME SPECIFIC", 0);
    p.checkbox(5, 170, in.allowOpposite, "ALLOW U+D/L+R", 0);
    p.checkbox(105, 170, in.turbo30hz, "TURBO AT 30HZ", 0);
    p.checkbox(5, 180, in.swap12and34, "USE PL3/4 AS PL1/2", 0);

    const auto base = ButtonTone::Standard;
    p.button(123, 34, 153, 45, "SET", gui.pressedButton() == 14, base);
    p.button(123, 50, 177, 61, "SET KEYS", gui.pressedButton() == 40, base);

    p.sunkenBox(5, 34, 107, 77, false);
    p.cursorBar(5, 107, (cursor_ - view_) * 8 + 36, 7);
    for (int row = 0; row < kDeviceRows; ++row) {
        const int i = view_ + row;
        if (i >= 0 && i < static_cast<int>(kDevices.size())) {
            p.textGreen(11, 38 + 8 * row, GuiText::label(kDevices[static_cast<std::size_t>(i)]));
        }
    }
    p.scrollBar(109, 34, view_, static_cast<int>(kDevices.size()), kDeviceRows, 44);

    for (const KeyBox& box : kBoxes) {
        if (!showsControl(gui, port, box.control)) continue;
        p.keyField(box.x - 1, box.y - 1, pl[box.control].shortName());
        const int x = gui.mouseX() - p.style().x;
        const int y = gui.mouseY() - p.style().y;
        if (!p.front() || !inArea(x, y, box.x - 8, box.y, box.x + 19, box.y + 6)) continue;
        const std::string_view label = descriptor(gui, port, box.control);
        // The area under SET KEYS has room for three lines of the core's full label.
        constexpr std::size_t kLineWidth = 12;
        const std::size_t length = utf8Length(label);
        for (std::size_t start = 0; start < length && start < kLineWidth * 3; start += kLineWidth) {
            p.textGreen(116, 67 + 8 * static_cast<int>(start / kLineWidth),
                        utf8Substr(label, start, kLineWidth));
        }
    }
}

void InputScreen::click(Gui& gui, int x, int y) {
    auto& in = gui.settings().input;
    // The device list (GUIWinControl 5,36,107,74; 8 pixels per entry from row 35).
    if (inArea(x, y, 5, 36, 107, 74)) {
        const int index = (y - 35) / 8 + view_;
        if (index <= static_cast<int>(kDevices.size()) - 1) cursor_ = index;
        gui.holdBox(5, 35, 107, 75);
        return;
    }
    // The player tabs (GUIPTabClick).
    for (int t = 0; t < 5; ++t) {
        if (inArea(x, y, t * 22 + 1, 11, t * 22 + 20, 22)) {
            tab_ = t;
            freshSelect(gui);
        }
    }
    if (inArea(x, y, 123, 34, 153, 45)) gui.holdButton(123, 34, 153, 45, 14);
    if (inArea(x, y, 123, 50, 177, 61)) gui.holdButton(123, 50, 177, 61, 40);

    // A key box asks for one key (DGOptnsProcBox), unless the player has no device.
    if (player(gui).device != 0) {
        for (const KeyBox& box : kBoxes) {
            if (!inArea(x, y, box.x, box.y, box.x + 19, box.y + 6)) continue;
            const auto playerIndex = static_cast<std::size_t>(tab_);
            const Control control = box.control;
            if (!showsControl(gui, static_cast<unsigned>(playerIndex), control)) continue;
            const auto label = descriptor(gui, static_cast<unsigned>(playerIndex), control);
            std::vector<OwnedText> lines{"ENTER THE KEY", "OR BUTTON TO USE"};
            if (!label.empty()) lines.emplace_back(std::string(label.substr(0, 20)));
            lines.emplace_back("(ESC TO CLEAR)");
            gui.promptBinding(
                std::move(lines),
                [playerIndex, control](Gui& g, std::optional<input::Binding> b) {
                    g.settings().input.players[playerIndex][control] = b.value_or(input::Binding{});
                    g.host().settingsChanged();
                },
                !label.empty());
            return;
        }
    }

    if (hitsCheckbox(x, y, 5, 160)) in.gameSpecific = !in.gameSpecific;
    if (hitsCheckbox(x, y, 5, 170)) in.allowOpposite = !in.allowOpposite;
    if (hitsCheckbox(x, y, 105, 170)) in.turbo30hz = !in.turbo30hz;
    if (hitsCheckbox(x, y, 5, 180)) in.swap12and34 = !in.swap12and34;
    gui.host().settingsChanged();
}

void InputScreen::drag(Gui& gui, int x, int y) { click(gui, x, y); }

void InputScreen::buttonReleased(Gui& gui, int button) {
    if (button == 14) { // SET: SetDevice
        player(gui).device = cursor_;
        gui.host().settingsChanged();
    } else if (button == 40 && player(gui).device != 0) { // SET KEYS
        askNext(gui, static_cast<std::size_t>(tab_), 0);
    }
}

void InputScreen::key(Gui& gui, GuiKey key, char, char upper) {
    auto& in = gui.settings().input;
    if (key == GuiKey::Tab) {
        tab_ = (tab_ + 1) % 5;
        freshSelect(gui);
        return;
    }
    switch (upper) {
    case 'G': in.gameSpecific = !in.gameSpecific; break;
    case 'A': in.allowOpposite = !in.allowOpposite; break;
    case 'T': in.turbo30hz = !in.turbo30hz; break;
    case 'U': in.swap12and34 = !in.swap12and34; break;
    default: return;
    }
    gui.host().settingsChanged();
}

} // namespace retroz::gui
