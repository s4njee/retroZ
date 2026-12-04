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
#include "gui/Painter.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace retroz::gui {

// GUIDrawWindowBox: drop shadow, title bar, body, borders, title text and close icon.
WindowStyle drawWindowFrame(Canvas& canvas, int x, int y, int width, int height, int depth,
                            std::string_view title);

// Whether (x, y) hits the close icon / title bar of a window at the given position
// (GUIWinClicked's tests). Coordinates are relative to the window.
bool hitsCloseIcon(int relX, int relY, int width);
bool hitsTitleBar(int relY);

// The ZSNES theme's painter: ZSNES's window macros, drawing into the GUI canvas.
class ZsnesPainter final : public Painter {
public:
    ZsnesPainter(Canvas& canvas, const WindowStyle& style) : Painter(style), canvas_(canvas) {}

protected:
    void drawText(int x, int y, GuiText s, Ink ink, const TextOptions& options) override;
    void drawMarker(int x1, int y1, int x2, int y2) override;
    void drawCursorBar(int x1, int x2, int y, int rows) override;
    void drawButton(int x1, int y1, int x2, int y2, GuiText label, bool pressed, ButtonTone tone,
                    int dx, int dy) override;
    void drawCheckbox(int x, int y, bool checked, GuiText label, int underlinePos,
                      bool enabled) override;
    void drawRadio(int x, int y, bool selected, GuiText label, int underlinePos,
                   bool enabled) override;
    void drawSlider(int minX, int width, int y, int position, GuiText valueText) override;
    void drawSunkenBox(int x1, int y1, int x2, int y2, bool rightBorder, bool focused) override;
    void drawFieldText(int x, int y, GuiText value, int visibleChars, bool cursorVisible) override;
    void drawKeyField(int x, int y, GuiText keyName, bool bordered) override;
    void drawScrollBar(int x, int y, int barSize, const ScrollMetrics& m, bool upHeld,
                       bool downHeld) override;
    void drawTabs(std::span<const std::string_view> labels, int active) override;

private:
    // Fills x1..x2, y1..y2 (inclusive, window-relative) with clipped lines (DrawGUILine).
    void fill(int x1, int y1, int x2, int y2, std::uint8_t color);
    // GUIDisplayIconWin.
    void icon(int x, int y, std::span<const std::uint8_t, 100> data, int extraColorAdd = 0);

    Canvas& canvas_;
};

} // namespace retroz::gui
