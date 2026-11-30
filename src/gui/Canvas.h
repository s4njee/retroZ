// Ports of the ZSNES 1.51 GUI drawing primitives (src/gui/guitools.inc, gui.asm).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::gui {

// ZSNES draws its GUI into `vidbuffer`, an 8-bit palette-indexed buffer 288 bytes wide with a
// 16-byte left margin. GUI coordinate (x, y) is byte y * 288 + x + 16. Rows 1..224 are what
// reaches the screen (row 0 is never shown, just like SNES line 0), so the menu bar starts at
// y = 1. The routines below keep ZSNES's linear addressing, including its quirks, so the result
// is pixel-identical; out-of-buffer accesses are dropped instead of corrupting memory.
inline constexpr long kPitch = 288;
inline constexpr int kRows = 256;
inline constexpr int kMargin = 16;
inline constexpr int kGuiWidth = 256;  // visible width
inline constexpr int kGuiHeight = 224; // visible height (rows 1..224)
inline constexpr int kFirstVisibleRow = 1;

class Canvas {
public:
    static constexpr long offset(int x, int y) {
        return static_cast<long>(y) * kPitch + x + kMargin;
    }

    std::uint8_t get(long off) const {
        return inRange(off) ? pixels_[static_cast<std::size_t>(off)] : 0;
    }
    void set(long off, std::uint8_t value) {
        if (inRange(off)) pixels_[static_cast<std::size_t>(off)] = value;
    }
    std::uint8_t at(int x, int y) const { return get(offset(x, y)); }

    void fill(std::uint8_t value) { std::ranges::fill(pixels_, value); }
    std::span<const std::uint8_t> pixels() const { return pixels_; }
    std::span<std::uint8_t> pixels() { return pixels_; }

    // GUIBox: fills x1..x2, y1..y2 (inclusive) with no clipping.
    void box(int x1, int y1, int x2, int y2, std::uint8_t color);

    // GUIHLine: a clipped horizontal line from x1 to x2 (inclusive) on row y.
    void hline(int x1, int x2, int y, std::uint8_t color);

    // GUIShadow: darkens the region x1..x2, y1..y2 as a drop shadow.
    void shadow(int x1, int y1, int x2, int y2);

    // GUIDrawShadow2: darkens background pixels (indices < 32) in a w x h block at `start`.
    void shadow2(long start, int width, int height);

    // GUIOuttext: menu text. Each glyph pixel is `color - row - column + 1`, which gives ZSNES's
    // diagonal gradient. Not clipped.
    void menuText(int x, int y, std::string_view text, std::uint8_t color);

    // GUIOutputStringwin: window text in one color. Glyphs left of -8 or right of 255 are
    // skipped, as are glyph rows outside the 224 visible rows.
    void windowText(int x, int y, std::string_view text, std::uint8_t color);

    // OutputUnder: the red underline ZSNES draws under a shortcut letter at text position x.
    void underline(int x, int y);

    // GUIoutputiconwin: a 10x10 icon. Index 0 is transparent; other indices are shifted by
    // `colorAdd` (GUIWincoladd) for inactive windows.
    void icon(int x, int y, std::span<const std::uint8_t, 100> data, int colorAdd);

    // GUIDrawSlideBar: the scroll-bar track and thumb for a list.
    void slideBar(int x, int y, int barSize, int startY, int endY, int colorAdd);

    // DrawMouse: the 8x8 ZSNES pointer at (x, y), optionally with its drop shadow.
    void mousePointer(int x, int y, bool shadow);

private:
    static bool inRange(long off) { return off >= 0 && off < kPitch * kRows; }
    void glyph(long start, std::uint8_t glyphIndex, std::uint8_t color);
    void glyphWindow(long start, std::uint8_t glyphIndex, std::uint8_t color);

    // On the heap: a Gui holds two canvases, and Windows threads get only 1 MB of stack.
    std::vector<std::uint8_t> pixels_ =
        std::vector<std::uint8_t>(static_cast<std::size_t>(kPitch) * kRows);
};

// Converts UTF-8 text to the bytes ZSNES's font understands. ASCII passes through, halfwidth
// katakana map to their Shift-JIS bytes (which ZSNES has glyphs for), and every other
// character becomes '?' so unknown filenames still render.
std::string toGuiText(std::string_view utf8);

} // namespace retroz::gui
