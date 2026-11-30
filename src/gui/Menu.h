// Port of ZSNES 1.51's menu bar and drop-down menus (DisplayMenu, GUIDrawMenuM and
// GUIMenuDisplay in src/gui/gui.asm; menu data from gui.asm and guiwindp.inc).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Canvas.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace retroz::gui {

// GUIcmenupos values.
enum class MenuId : std::uint8_t { None = 0, Recent = 1, Game, Config, Cheat, NetPlay, Misc };

enum class ItemState : std::uint8_t { Separator = 0, Normal = 1, Disabled = 2 };

struct MenuItem {
    std::string text;
    ItemState state = ItemState::Normal;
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
};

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

private:
    std::array<MenuDef, 6> menus_;
};

// An item's text without its padding ("SPEED       " -> "SPEED").
std::string trimmedItem(const MenuDef& menu, int row);

// Menu-bar hit testing for a click at (x, y) in the bar (ProcessMouseButtons).
MenuId menuAtBar(int x, int y);

} // namespace retroz::gui
