// Port of ZSNES 1.51's GUI palette (GUISetPal16 in src/gui/gui.asm).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include <array>
#include <cstdint>

namespace retroz::gui {

// The user-adjustable GUI colors from ZSNES's GUI OPTIONS window, in ZSNES's 6-bit units.
// Defaults are ZSNES 1.51's (cfg.psr: GUIRAdd/GUITRAdd/GUIWRAdd and friends).
struct GuiColors {
    std::uint8_t backgroundR = 15, backgroundG = 10, backgroundB = 31; // GUIRAdd, GUIGAdd, GUIBAdd
    std::uint8_t titleR = 0, titleG = 10, titleB = 31;                 // GUITRAdd, GUITGAdd, ...
    std::uint8_t windowR = 8, windowG = 8, windowB = 25;               // GUIWRAdd, GUIWGAdd, ...

    bool operator==(const GuiColors&) const = default;
};

// The 256-entry GUI palette as RGB565, exactly as GUISetPal16 builds GUICPC. Entries ZSNES
// never sets are 0 (black).
//
// Index ranges ZSNES uses:
//   0..31    background ramp (tinted grey; the paused game is drawn with 1..31)
//   32..63   grey (menu text)          64..71  menu-bar / title gradient
//   72..89   menu highlight and misc   96..127 background ramp in shadow
//   128..147 orange (mouse pointer)    148..167 window colors (three depth levels)
//   168..187 window colors in shadow   189..220 grey ramp (text, icons)
//   221..238 green, red, snow and other accents
std::array<std::uint16_t, 256> buildPalette565(const GuiColors& colors);

// Expands RGB565 to 0xFFRRGGBB by bit replication (the same expansion as video/Frame).
std::uint32_t rgb565ToXrgb8888(std::uint16_t c);

std::array<std::uint32_t, 256> toXrgb8888(const std::array<std::uint16_t, 256>& palette565);

} // namespace retroz::gui
