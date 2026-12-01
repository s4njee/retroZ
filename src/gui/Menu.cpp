// Port of ZSNES 1.51's menu bar. Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ.
// GPL-2.0-only (see assets/zsnes/PROVENANCE.md).
#include "gui/Menu.h"

#include <cstdlib>
#include <string_view>

namespace retroz::gui {
namespace {

constexpr auto N = ItemState::Normal;
constexpr auto D = ItemState::Disabled;
constexpr auto S = ItemState::Separator;

MenuItem separator() { return {"------------", S}; }

// GUIDMHelp and friends: a raised (or, when highlighted, sunken) box with a label.
struct BarBox {
    int top, faceBottom, bottom; // rows of the top line, last face row, bottom line
    int textY;                   // row of the shadow text
    int textDx;                  // label offset from x1
};

void barBox(Canvas& c, int x1, int x2, std::string_view label, bool highlighted, const BarBox& g) {
    const std::array<std::uint8_t, 5> normal{46, 42, 38, 44, 40};
    const std::array<std::uint8_t, 5> sunken{38, 40, 46, 40, 44};
    const auto& col = highlighted ? sunken : normal;
    c.box(x1, g.top, x2, g.top, col[0]);
    c.box(x1, g.top + 1, x2, g.faceBottom, col[1]);
    c.box(x1, g.bottom, x2, g.bottom, col[2]);
    c.box(x1, g.top, x1, g.faceBottom, col[3]);
    c.box(x2, g.top + 1, x2, g.bottom, col[4]);
    c.menuText(x1 + g.textDx + 1, g.textY, label, 44);
    c.menuText(x1 + g.textDx, g.textY - 1, label, 62);
}

constexpr BarBox kMenuBox{3, 12, 13, 7, 4};          // GUIDMHelp
constexpr BarBox kButtonBox{3, 13, 14, 7, 2};        // GUIDMHelpB
constexpr BarBox kButtonTopBox{3, 6, 7, 5, 2};       // GUIDMHelpB2
constexpr BarBox kButtonBottomBox{9, 12, 13, 11, 2}; // GUIDMHelpB3

void drawDropDown(Canvas& c, const MenuDef& m, int row) {
    const int n = m.chars;
    const int rows = m.rows();
    const int right = m.x + 4 + n * 6;
    const int bottom = 19 + rows * 10; // %9

    c.shadow(m.shadowX, 22, m.shadowX + 4 + n * 6, 22 + 3 + rows * 10);
    c.box(m.x, 16, right, 16 + 3 + rows * 10, 43);

    // The highlight bar behind the current row.
    long p = Canvas::offset(m.x + 1, 18 + row * 10);
    const int barWidth = 6 * n + 3;
    for (int k = 0; k < barWidth; ++k) c.set(p + k, 73);
    for (int r = 1; r <= 7; ++r) {
        for (int k = 0; k < barWidth; ++k) c.set(p + r * kPitch + k, 72);
    }
    for (int k = 0; k < barWidth; ++k) c.set(p + 8 * kPitch + k, 73);

    c.box(m.x + m.tabLength, 16, right, 16, 47);
    c.box(m.x, 16, m.x, bottom, 45);
    c.box(m.x, bottom, right, bottom, 39);
    c.box(right, 17, right, bottom, 41);

    // GUIMenuDisplay.
    long esi = Canvas::offset(m.textX, 20);
    for (int bl = 0; bl < rows; ++bl, esi += 10L * kPitch) {
        const MenuItem& item = m.items[static_cast<std::size_t>(bl)];
        if (item.state == ItemState::Separator) {
            const long line = esi + 4L * kPitch;
            for (int k = 0; k < 6 * n; ++k) {
                c.set(line + k, 45);
                c.set(line + k - (kPitch + 1), 40);
                c.set(line + k + kPitch + 1, 42);
            }
            continue;
        }
        const bool dark = item.state == ItemState::Disabled;
        const auto [x, y] =
            std::pair{static_cast<int>(esi % kPitch) - kMargin, static_cast<int>(esi / kPitch)};
        if (row != bl) c.menuText(x + 1, y + 1, item.text, dark ? 42 : 44);
        c.menuText(x, y, item.text, dark ? 57 : 63);
    }
}

} // namespace

MenuBar::MenuBar() {
    MenuDef& recent = menus_[0];
    recent = {MenuId::Recent, 4, 30, 6, 9, 8, 12, {3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 2}, {}};
    setRecent({}, false);

    menus_[1] = {MenuId::Game,
                 17,
                 10,
                 19,
                 22,
                 30,
                 9,
                 // retroZ adds DISC after PICK STATE, so QUIT moves down a row.
                 {3, 1, 1, 0, 1, 1, 1, 1, 0, 2},
                 {{"LOAD        ", N},
                  {"RUN  [ESC]  ", N},
                  {"RESET       ", N},
                  separator(),
                  {"SAVE STATE  ", N},
                  {"OPEN STATE  ", N},
                  {"PICK STATE  ", N},
                  {"DISC        ", N},
                  separator(),
                  {"QUIT        ", N}}};

    menus_[2] = {MenuId::Config,
                 52,
                 8,
                 54,
                 57,
                 42,
                 13,
                 // retroZ adds CORE OPTS and BIOS below a separator, so the list ends at row 13.
                 {3, 0, 1, 1, 0, 1, 1, 1, 1, 1, 1, 0, 1, 2},
                 {{"INPUT       ", N},
                  separator(),
                  {"DEVICES     ", N},
                  {"CHIP CFG    ", N},
                  separator(),
                  {"OPTIONS     ", N},
                  {"VIDEO       ", N},
                  {"SOUND       ", N},
                  {"PATHS       ", N},
                  {"SAVES       ", N},
                  {"SPEED       ", N},
                  separator(),
                  {"CORE OPTS   ", N},
                  {"BIOS        ", N}}};

    menus_[3] = {MenuId::Cheat,
                 99,
                 8,
                 101,
                 104,
                 36,
                 2,
                 {3, 1, 2},
                 {{"ADD CODE    ", N}, {"BROWSE      ", N}, {"SEARCH      ", N}}};

    // The SDL/Windows builds show one row; netplay is always greyed out in 1.51.
    menus_[4] = {MenuId::NetPlay, 140, 10, 142, 145, 48, 0, {2}, {{"INTERNET    ", D}}};

    menus_[5] = {MenuId::Misc,
                 193,
                 9,
                 195,
                 198,
                 30,
                 6,
                 {3, 1, 1, 1, 1, 0, 2},
                 {{"MISC KEYS   ", N},
                  {"GUI OPTS    ", N},
                  {"MOVIE OPT   ", N},
                  {"KEY COMB.   ", N},
                  {"SAVE CFG    ", N},
                  separator(),
                  {"ABOUT       ", N}}};

    setGameLoaded(false);
}

void MenuBar::setGameLoaded(bool loaded) {
    const ItemState s = loaded ? N : D;
    MenuDef& game = menu(MenuId::Game);
    for (int row : {1, 2, 4, 5, 6}) game.items[static_cast<std::size_t>(row)].state = s;
    for (auto& item : menu(MenuId::Cheat).items) item.state = s;
    menu(MenuId::Misc).items[2].state = s; // MOVIE OPT
}

void MenuBar::setRecent(const std::vector<std::string>& names, bool freeze) {
    auto& items = menus_[0].items;
    items.clear();
    for (int i = 0; i < 10; ++i) {
        std::string text = std::to_string((i + 1) % 10) + ".";
        if (static_cast<std::size_t>(i) < names.size()) {
            std::string name = toGuiText(names[static_cast<std::size_t>(i)]);
            if (name.size() > 28) name = name.substr(0, 25) + "...";
            text += name;
        }
        text.resize(30, ' ');
        items.push_back({text, N});
    }
    items.push_back(separator());
    items.push_back({freeze ? "FREEZE DATA: ON    " : "FREEZE DATA: OFF   ", N});
    items.push_back({"CLEAR ALL DATA     ", N});
}

std::string trimmedItem(const MenuDef& menu, int row) {
    std::string text = menu.items[static_cast<std::size_t>(row)].text;
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text;
}

void MenuBar::draw(Canvas& c, MenuId open, int row, int pressedButton,
                   WindowButtons buttons) const {
    c.shadow(5, 7, 235, 21);
    for (int r = 1; r <= 15; ++r) {
        c.box(0, r, 229, r, static_cast<std::uint8_t>(64 + std::abs(8 - r)));
    }

    if (buttons == WindowButtons::Sdl) {
        c.shadow(238, 9, 247, 20);
        c.shadow(249, 9, 257, 20);
        barBox(c, 233, 242, "\xF7", pressedButton == 1, kButtonBox);
        barBox(c, 244, 253, "x", pressedButton == 2, kButtonBox);
    } else {
        c.shadow(238, 9, 247, 14);
        c.shadow(238, 16, 247, 20);
        c.shadow(249, 9, 257, 20);
        barBox(c, 233, 242, "\xF9", pressedButton == 1, kButtonTopBox);
        barBox(c, 233, 242, "\xF8", pressedButton == 3, kButtonBottomBox);
        barBox(c, 244, 253, "x", pressedButton == 2, kButtonBox);
    }

    // The upper-left box opens the recent-games list.
    barBox(c, 4, 12, "", open == MenuId::Recent, kMenuBox);
    c.menuText(4 + 3, 7, "\x19", 44);
    c.menuText(4 + 2, 6, "\x19", 62);

    barBox(c, 17, 47, "GAME  ", open == MenuId::Game, kMenuBox);
    barBox(c, 52, 94, "CONFIG", open == MenuId::Config, kMenuBox);
    barBox(c, 99, 135, "CHEAT ", open == MenuId::Cheat, kMenuBox);
    barBox(c, 140, 188, "NETPLAY", open == MenuId::NetPlay, kMenuBox);
    barBox(c, 193, 223, "MISC  ", open == MenuId::Misc, kMenuBox);

    if (open != MenuId::None) drawDropDown(c, menu(open), row);
}

MenuId menuAtBar(int x, int y) {
    if (y < 3 || y > 13) return MenuId::None;
    if (x >= 4 && x <= 12) return MenuId::Recent;
    if (x >= 17 && x <= 47) return MenuId::Game;
    if (x >= 52 && x <= 94) return MenuId::Config;
    if (x >= 99 && x <= 135) return MenuId::Cheat;
    if (x >= 140 && x <= 188) return MenuId::NetPlay;
    if (x >= 193 && x <= 223) return MenuId::Misc;
    return MenuId::None;
}

} // namespace retroz::gui
