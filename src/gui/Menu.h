// Port of ZSNES 1.51's menu bar and drop-down menus (DisplayMenu, GUIDrawMenuM and
// GUIMenuDisplay in src/gui/gui.asm; menu data from gui.asm and guiwindp.inc).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Canvas.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::gui {

// GUIcmenupos values.
enum class MenuId : std::uint8_t { None = 0, Recent = 1, Game, Config, Cheat, NetPlay, Misc };

enum class ItemState : std::uint8_t { Separator = 0, Normal = 1, Disabled = 2 };

struct MenuItem {
    std::string text;
    ItemState state = ItemState::Normal;
    bool verbatim = false; // a game's name, which a theme never re-cases
    std::string data{};    // that name in full, as UTF-8 (`text` is cut and in ZSNES's font)

    bool operator==(const MenuItem&) const = default;
};

// One drop-down, with the geometry GUIDrawMenuM is called with and ZSNES's MenuDat
// navigation table (first byte: the row Up wraps to; then per row 3 = first, 1 = normal,
// 0 = separator, 2 = last).
struct MenuDef {
    MenuId id = MenuId::None;
    int x = 0;         // left edge
    int chars = 0;     // width in characters
    int textX = 0;     // %6: text column
    int shadowX = 0;   // %7: shadow column
    int tabLength = 0; // %10: width of the gap the bar's tab leaves in the top edge
    std::uint8_t wrapToRow = 0;
    std::vector<std::uint8_t> rowFlags;
    std::vector<MenuItem> items;

    int rows() const { return static_cast<int>(rowFlags.size()); }
    int left() const { return x + 1; }              // GUIMenuL
    int right() const { return x + 6 * chars + 3; } // GUIMenuR
    int bottom() const { return 18 + rows() * 10; } // GUIMenuD

    bool operator==(const MenuDef&) const = default;
};

// The menu bar's titled boxes (GUIDMHelp, rows 3..13), left to right.
struct MenuBarItem {
    MenuId id;
    int x1, x2;
    std::string_view label;
};
inline constexpr std::array<MenuBarItem, 5> kMenuBarItems{{
    {MenuId::Game, 17, 47, "GAME"},
    {MenuId::Config, 52, 94, "CONFIG"},
    {MenuId::Cheat, 99, 135, "CHEAT"},
    {MenuId::NetPlay, 140, 188, "NETPLAY"},
    {MenuId::Misc, 193, 223, "MISC"},
}};
// The recent-games box at its left.
inline constexpr int kRecentBoxX1 = 4;
inline constexpr int kRecentBoxX2 = 12;

// The window buttons drawn at the right of the menu bar. ZSNES's SDL build shows fullscreen
// and close; its Windows build adds minimize.
enum class WindowButtons : std::uint8_t { Sdl, Windows };

class MenuBar {
public:
    MenuBar();

    const MenuDef& menu(MenuId id) const { return menus_[static_cast<std::size_t>(id) - 1]; }
    MenuDef& menu(MenuId id) { return menus_[static_cast<std::size_t>(id) - 1]; }

    // LoadDetermine: grey out the items that need a game.
    void setGameLoaded(bool loaded);

    // GUIQuickLoadUpdate: the recent-games list (up to 10 entries, shown as "1." .. "0.") and
    // the FREEZE DATA switch.
    void setRecent(const std::vector<std::string>& names, bool freeze);

    // DisplayMenu. `open` is GUIcmenupos, `row` GUIcrowpos, `pressedButton` GUIcwinpress.
    void draw(Canvas& canvas, MenuId open, int row, int pressedButton, WindowButtons buttons) const;

    bool operator==(const MenuBar&) const = default;

private:
    std::array<MenuDef, 6> menus_;
};

// An item's text without its padding ("SPEED       " -> "SPEED").
std::string trimmedItem(const MenuDef& menu, int row);

// Menu-bar hit testing for a click at (x, y) in the bar (ProcessMouseButtons).
MenuId menuAtBar(int x, int y);

} // namespace retroz::gui
