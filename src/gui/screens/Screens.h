// The ZSNES windows retroZ implements, and small helpers they share.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Screen.h"

#include <memory>
#include <string>

namespace retroz::gui {

// The window for `id`, or null for windows retroZ doesn't have yet (their menu items say so).
std::unique_ptr<Screen> createScreen(WindowId id);

namespace widgets {

// GUIClickArea: x1..x2, y1..y2 inclusive.
constexpr bool inArea(int x, int y, int x1, int y1, int x2, int y2) {
    return x >= x1 && y >= y1 && x <= x2 && y <= y2;
}
// GUIClickCButton*: the hit box of a check box drawn at (cx, cy).
constexpr bool hitsCheckbox(int x, int y, int cx, int cy) {
    return inArea(x, y, cx + 1, cy + 3, cx + 6, cy + 8);
}
// GUIPButtonHole: the hit box of a radio button drawn at (rx, ry).
constexpr bool hitsRadio(int x, int y, int rx, int ry) {
    return inArea(x, y, rx + 1, ry + 1, rx + 7, ry + 7);
}
// GUIClickCButton5: a check box that sets `var` to `value`, or back to 0 if it already is.
inline void toggleValue(int& var, int value) { var = var == value ? 0 : value; }

// Formats a number like ZSNES's ascii loops (no leading zeros).
std::string number(int value);

} // namespace widgets

} // namespace retroz::gui
