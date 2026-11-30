// Ports of ZSNES 1.51's window frame and widget drawing (src/gui/guiwindp.inc).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
//
// A note on coordinates: ZSNES's widget macros are NASM macros, and NASM substitutes macro
// arguments as text. `DrawGUIWinBox x1,y1,x2,y2` computes its width as `%4-%2+1`, so when a
// caller passes `x+1` the width becomes `x2-x-1+1+1`, not `x2-(x+1)+1`. The ZSNES authors
// compensated by hand at each call site. Every widget below has been expanded that way, so the
// rectangles in comments are the pixels ZSNES really fills.
#pragma once

#include "gui/Canvas.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace retroz::gui {

// Colors that depend on how deep a window is in the stack (cwindrawn): the front window is
// drawn brightest, the next one darker, all others darker still.
struct WindowStyle {
    int x = 0;              // GUIwinposx
    int y = 0;              // GUIwinposy
    int width = 0;          // GUIwinsizex
    int height = 0;         // GUIwinsizey (body, below the 10-pixel title bar)
    int colorAdd = 0;       // GUIWincoladd: 0 for the front window, 4 otherwise
    std::uint8_t color = 0; // GUIWincol: 148, 153 or 158

    static WindowStyle forDepth(int x, int y, int width, int height, int depth);
};

// GUIDrawWindowBox: drop shadow, title bar, body, borders, title text and close icon.
WindowStyle drawWindowFrame(Canvas& canvas, int x, int y, int width, int height, int depth,
                            std::string_view title);

// Whether (x, y) hits the close icon / title bar of a window at the given position
// (GUIWinClicked's tests). Coordinates are relative to the window.
bool hitsCloseIcon(int relX, int relY, int width);
bool hitsTitleBar(int relY);

// Draws widgets at window-relative coordinates, the way ZSNES's window macros do.
class WindowPainter {
public:
    WindowPainter(Canvas& canvas, const WindowStyle& style) : canvas_(canvas), style_(style) {}

    const WindowStyle& style() const { return style_; }

    // Fills x1..x2, y1..y2 (inclusive, window-relative) with clipped lines (DrawGUILine).
    void fill(int x1, int y1, int x2, int y2, std::uint8_t color);

    // GUIDisplayText: grey text with a shadow (shadow at x, y; text at x-1, y-1).
    void text(int x, int y, std::string_view s);
    // GUIDisplayTextu: the same with the shortcut letter at `underlinePos` underlined.
    void textUnderlined(int x, int y, std::string_view s, int underlinePos);
    // GUIDisplayTextY: yellow heading text.
    void textYellow(int x, int y, std::string_view s);
    // GUIDisplayTextG: green value text.
    void textGreen(int x, int y, std::string_view s);
    // A label for a setting retroZ can't honor: the shadow color only, so it reads as greyed
    // out (a retroZ addition; ZSNES hid such settings instead).
    void textDisabled(int x, int y, std::string_view s, int underlinePos = -1);
    // GUIOuttextwin2 / GUIOuttextwin2l: text in one color, at most `maxChars` characters.
    void textColor(int x, int y, std::string_view s, std::uint8_t color, int maxChars = -1);
    // DrawGUIWinBox2: `rows` lines from x1 to x2+1 starting at row y, one shade lighter in
    // windows that aren't in front (the Load window's cursor bar).
    void listHighlight(int x1, int x2, int y, int rows, std::uint8_t color);
    bool front() const { return style_.colorAdd == 0; }

    // The text color DrawGUIButton starts from (GUItextcolor): 220 in the front window.
    std::uint8_t buttonTextBase() const { return style_.colorAdd == 0 ? 220 : 211; }

    // DrawGUIButton x1,y1,x2,y2: a raised button, sunken while `pressed`. Fills x1..x2+1,
    // y1..y2. (dx, dy) nudge the label.
    void button(int x1, int y1, int x2, int y2, std::string_view label, bool pressed,
                std::uint8_t textBase, int dx = 0, int dy = 0);

    // GUIDisplayCheckbox / GUIDisplayCheckboxu: a check box with its label at (x+15, y+5).
    void checkbox(int x, int y, bool checked, std::string_view label, int underlinePos = -1,
                  bool enabled = true);

    // GUIDisplayButtonHoleTu: a radio button with its label at (x+15, y+3).
    void radio(int x, int y, bool selected, std::string_view label, int underlinePos = -1,
               bool enabled = true);

    // GUIDrawSlider: a horizontal track from minX to minX+width at row y, the thumb `position`
    // pixels along it, and the value in green after the track.
    void slider(int minX, int width, int y, int position, std::string_view valueText);

    // GUIDisplayBBox / GUIDisplayBBoxS: a sunken black box (text fields, lists). The S variant
    // has no right border.
    void sunkenBox(int x1, int y1, int x2, int y2, std::uint8_t color = 167,
                   bool rightBorder = true);

    // GUIOuttextwin2d: the green text of a text field (drawn inside a sunkenBox), showing at
    // most the last `visibleChars` characters, plus the '_' cursor while it blinks on.
    void fieldText(int x, int y, std::string_view value, int visibleChars, bool cursorVisible);

    // DDrawBox: a bordered key-binding field showing a 3-character key name.
    void keyField(int x, int y, std::string_view keyName);
    // DGOptnsDrawBox2: the borderless key field used in the input window.
    void keyFieldPlain(int x, int y, std::string_view keyName);

    // DrawSlideBar: up/down arrows and the scroll thumb for a list `barSize` pixels tall.
    struct ScrollMetrics {
        int below = 0;  // track pixels below the thumb (minus one), ZSNES's first output
        int startY = 0; // thumb start, relative to the track
        int endY = 0;   // thumb end, relative to the track
    };
    ScrollMetrics scrollBar(int x, int y, int listPosition, int listSize, int visibleRows,
                            int barSize, bool upHeld = false, bool downHeld = false);

    // GUIDrawTArea + GUIDrawTabs: the tab strip across the top of a window. `active` is the
    // index of the selected tab.
    void tabs(std::span<const std::string_view> labels, int active);

    // GUIDisplayIconWin.
    void icon(int x, int y, std::span<const std::uint8_t, 100> data, int extraColorAdd = 0);

private:
    Canvas& canvas_;
    WindowStyle style_;
};

} // namespace retroz::gui
