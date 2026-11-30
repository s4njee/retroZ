// Ports of ZSNES 1.51's window frame and widget drawing (src/gui/guiwindp.inc).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/Window.h"

#include "zsnes/ZsnesData.h"

#include <algorithm>
#include <string>

namespace retroz::gui {
namespace {

std::uint8_t sub(int a, int b) { return static_cast<std::uint8_t>(a - b); }
std::uint8_t plus(std::uint8_t a, int b) { return static_cast<std::uint8_t>(a + b); }

} // namespace

WindowStyle WindowStyle::forDepth(int x, int y, int width, int height, int depth) {
    WindowStyle s;
    s.x = x;
    s.y = y;
    s.width = width;
    s.height = height;
    s.colorAdd = depth == 0 ? 0 : 4;
    s.color = depth == 0 ? 148 : depth == 1 ? 153 : 158;
    return s;
}

WindowStyle drawWindowFrame(Canvas& canvas, int x, int y, int width, int height, int depth,
                            std::string_view title) {
    const WindowStyle s = WindowStyle::forDepth(x, y, width, height, depth);
    const int c = s.colorAdd;

    // drawshadow2: darken the background 3 pixels down and right of the window.
    [&] {
        int top = y;
        if (top > 223) return;
        if (top < 0) top = 0;
        int bottom = top + height + 9;
        if (bottom < 0) return;
        if (bottom > 223) bottom = 223;
        int left = x;
        if (left > 255) return;
        if (left < -3) left = -3;
        int right = x + width;
        if (right < 0) return;
        if (right > 255) right = 255;
        const long start = static_cast<long>(top) * kPitch + left + kPitch * 3 + 3 + kMargin;
        canvas.shadow2(start, right - left + 1, bottom - top + 1);
    }();

    // DrawTitleBar.
    const int right = x + width;
    canvas.hline(x, right, y, sub(209, c));
    for (int i = 1; i <= 8; ++i) canvas.hline(x, right, y + i, sub(208 - i, c));
    canvas.hline(x, right, y + 9, sub(199, c));
    for (int i = 0; i < 9; ++i) canvas.hline(x, x, y + i, sub(205, c));
    for (int i = 1; i <= 9; ++i) canvas.hline(right, right, y + i, sub(201, c));

    // Body and borders.
    for (int i = 0; i < height - 1; ++i) canvas.hline(x, right, y + 10 + i, plus(s.color, 2));
    canvas.hline(x, right, y + 9 + height, s.color);
    for (int i = 0; i < height - 1; ++i) canvas.hline(x, x, y + 10 + i, plus(s.color, 3));
    for (int i = 0; i < height; ++i) canvas.hline(right, right, y + 10 + i, plus(s.color, 1));

    // Title and close icon.
    canvas.windowText(x + 3, y + 3, title, 184);
    canvas.windowText(x + 2, y + 2, title, c == 0 ? 220 : 214);
    canvas.icon(right - 10, y, zsnes_data::kIconClose, c);
    return s;
}

bool hitsCloseIcon(int relX, int relY, int width) {
    const int esi = relX - width + 10;
    return esi > -1 && esi < 10 && relY > 0 && relY < 10;
}

bool hitsTitleBar(int relY) { return relY < 10; }

void WindowPainter::fill(int x1, int y1, int x2, int y2, std::uint8_t color) {
    for (int row = y1; row <= y2; ++row) {
        canvas_.hline(style_.x + x1, style_.x + x2, style_.y + row, color);
    }
}

void WindowPainter::text(int x, int y, std::string_view s) {
    const std::uint8_t color = style_.colorAdd == 0 ? 202 : 196;
    canvas_.windowText(style_.x + x, style_.y + y, s, color);
    canvas_.windowText(style_.x + x - 1, style_.y + y - 1, s, plus(color, 15));
}

void WindowPainter::textUnderlined(int x, int y, std::string_view s, int underlinePos) {
    const std::uint8_t color = style_.colorAdd == 0 ? 202 : 196;
    if (underlinePos >= 0) canvas_.underline(style_.x + x + underlinePos * 6, style_.y + y);
    canvas_.windowText(style_.x + x, style_.y + y, s, color);
    canvas_.windowText(style_.x + x - 1, style_.y + y - 1, s, plus(color, 15));
}

void WindowPainter::textYellow(int x, int y, std::string_view s) {
    canvas_.windowText(style_.x + x, style_.y + y, s, style_.color);
    canvas_.windowText(style_.x + x - 1, style_.y + y - 1, s, style_.colorAdd == 0 ? 163 : 164);
}

void WindowPainter::textGreen(int x, int y, std::string_view s) {
    canvas_.windowText(style_.x + x, style_.y + y, s, 223);
    canvas_.windowText(style_.x + x - 1, style_.y + y - 1, s, style_.colorAdd == 0 ? 221 : 222);
}

void WindowPainter::textDisabled(int x, int y, std::string_view s, int underlinePos) {
    const std::uint8_t color = style_.colorAdd == 0 ? 202 : 196;
    if (underlinePos >= 0) canvas_.underline(style_.x + x + underlinePos * 6, style_.y + y);
    canvas_.windowText(style_.x + x - 1, style_.y + y - 1, s, color);
}

void WindowPainter::textColor(int x, int y, std::string_view s, std::uint8_t color, int maxChars) {
    if (maxChars >= 0 && static_cast<int>(s.size()) > maxChars) {
        s = s.substr(0, static_cast<std::size_t>(maxChars));
    }
    canvas_.windowText(style_.x + x, style_.y + y, s, color);
}

void WindowPainter::listHighlight(int x1, int x2, int y, int rows, std::uint8_t color) {
    const std::uint8_t c = style_.colorAdd == 0 ? color : plus(color, 1);
    for (int r = 0; r < rows; ++r)
        canvas_.hline(style_.x + x1, style_.x + x2 + 1, style_.y + y + r, c);
}

void WindowPainter::button(int x1, int y1, int x2, int y2, std::string_view label, bool pressed,
                           std::uint8_t textBase, int dx, int dy) {
    // DrawGUIButton, its five DrawGUIWinBox calls expanded (see Window.h):
    //   top row      x1..x2+1, y1           left 2 columns x1..x1+1, y1..y2
    //   face         x1+1..x2+1, y1+1..y2   right column   x2+1, y1+1..y2
    //   bottom row   x1..x2, y2
    const std::uint8_t b = textBase;
    if (!pressed) {
        fill(x1, y1, x2 + 1, y1, sub(b, 5));
        fill(x1, y1, x1 + 1, y2, sub(b, 8));
        fill(x1 + 1, y1 + 1, x2 + 1, y2, sub(b, 11));
        fill(x2 + 1, y1 + 1, x2 + 1, y2, sub(b, 14));
        fill(x1, y2, x2, y2, sub(b, 17));
        canvas_.windowText(style_.x + x1 + 5 + dx, style_.y + y1 + 4 + dy, label, sub(b, 15));
        canvas_.windowText(style_.x + x1 + 4 + dx, style_.y + y1 + 3 + dy, label, b);
    } else {
        fill(x1, y1, x2 + 1, y1, sub(b, 18));
        fill(x1, y1, x1 + 1, y2, sub(b, 16));
        fill(x1 + 1, y1 + 1, x2 + 1, y2, sub(b, 14));
        fill(x2 + 1, y1 + 1, x2 + 1, y2, sub(b, 12));
        fill(x1, y2, x2, y2, sub(b, 10));
        canvas_.windowText(style_.x + x1 + 6 + dx, style_.y + y1 + 5 + dy, label, sub(b, 18));
        canvas_.windowText(style_.x + x1 + 5 + dx, style_.y + y1 + 4 + dy, label, sub(b, 3));
    }
}

void WindowPainter::icon(int x, int y, std::span<const std::uint8_t, 100> data, int extraColorAdd) {
    canvas_.icon(style_.x + x, style_.y + y, data, style_.colorAdd + extraColorAdd);
}

void WindowPainter::checkbox(int x, int y, bool checked, std::string_view label, int underlinePos,
                             bool enabled) {
    icon(x, y, checked ? zsnes_data::kIconCheckBoxChecked : zsnes_data::kIconCheckBoxUnchecked);
    if (!enabled) {
        textDisabled(x + 15, y + 5, label, underlinePos);
    } else if (underlinePos >= 0) {
        textUnderlined(x + 15, y + 5, label, underlinePos);
    } else {
        text(x + 15, y + 5, label);
    }
}

void WindowPainter::radio(int x, int y, bool selected, std::string_view label, int underlinePos,
                          bool enabled) {
    icon(x, y, selected ? zsnes_data::kIconButtonFill : zsnes_data::kIconButtonHole);
    if (!enabled) {
        textDisabled(x + 15, y + 3, label, underlinePos);
    } else {
        textUnderlined(x + 15, y + 3, label, underlinePos);
    }
}

void WindowPainter::slider(int minX, int width, int y, int position, std::string_view valueText) {
    const int c = style_.colorAdd;
    canvas_.hline(style_.x + minX, style_.x + minX + width, style_.y + y, sub(215, c));
    canvas_.hline(style_.x + minX + 1, style_.x + minX + width + 1, style_.y + y + 1, sub(202, c));
    icon(minX - 4 + position, y - 4, zsnes_data::kIconSlideBar);
    textGreen(minX + width + 6, y - 1, valueText);
}

void WindowPainter::sunkenBox(int x1, int y1, int x2, int y2, std::uint8_t color,
                              bool rightBorder) {
    // GUIDisplayBBox, expanded: face x1..x2+1 by y1..y2; top line at y1-1 (x1..x2+1); left
    // column x1-1; bottom line at y2+1 (x1..x2+1); right column x2+2 (BBox only).
    const std::uint8_t w = style_.color;
    fill(x1, y1, x2 + 1, y2, color);
    fill(x1, y1 - 1, x2 + 1, y1 - 1, w);
    fill(x1 - 1, y1, x1 - 1, y2, plus(w, 1));
    fill(x1, y2 + 1, x2 + 1, y2 + 1, plus(w, 4));
    if (rightBorder) fill(x2 + 2, y1, x2 + 2, y2, plus(w, 3));
}

void WindowPainter::fieldText(int x, int y, std::string_view value, int visibleChars,
                              bool cursorVisible) {
    if (visibleChars >= 0 && static_cast<int>(value.size()) > visibleChars) {
        value.remove_prefix(value.size() - static_cast<std::size_t>(visibleChars));
    }
    textGreen(x, y, value);
    if (cursorVisible) textGreen(x + static_cast<int>(value.size()) * 6, y, "_");
}

void WindowPainter::keyField(int x, int y, std::string_view keyName) {
    const std::uint8_t w = style_.color;
    fill(x + 1, y + 1, x + 21, y + 7, 167);
    const std::string name(keyName.substr(0, 3));
    canvas_.windowText(style_.x + x + 4, style_.y + y + 3, name, 223);
    canvas_.windowText(style_.x + x + 3, style_.y + y + 2, name, style_.colorAdd == 0 ? 221 : 222);
    // DGOptnsBorderBox, expanded.
    fill(x + 1, y, x + 21, y, w);
    fill(x, y + 1, x, y + 7, plus(w, 1));
    fill(x + 1, y + 8, x + 21, y + 8, plus(w, 4));
    fill(x + 22, y + 1, x + 22, y + 7, plus(w, 3));
}

void WindowPainter::keyFieldPlain(int x, int y, std::string_view keyName) {
    fill(x, y, x + 20, y + 6, 167);
    const std::string name(keyName.substr(0, 3));
    canvas_.windowText(style_.x + x + 3, style_.y + y + 2, name, 223);
    canvas_.windowText(style_.x + x + 2, style_.y + y + 1, name, style_.colorAdd == 0 ? 221 : 222);
}

WindowPainter::ScrollMetrics WindowPainter::scrollBar(int x, int y, int listPosition, int listSize,
                                                      int visibleRows, int barSize, bool upHeld,
                                                      bool downHeld) {
    // DrawSlideBarWin on the track between the arrows.
    const int track = barSize - 16;
    long size = std::max(listSize, visibleRows);
    long position = listPosition;
    if (position + visibleRows > size) position = size - visibleRows;
    long thumb = size > 0 ? static_cast<long>(visibleRows) * track / size : track;
    if (thumb < 5) thumb = 5;
    const long range = size - visibleRows;
    const long start = range == 0 ? 0 : (track - thumb) * position / range;
    const long end = thumb + start;

    ScrollMetrics m;
    m.below = static_cast<int>(track - end + start - 1);
    m.startY = static_cast<int>(start);
    m.endY = static_cast<int>(end);
    canvas_.slideBar(style_.x + x, style_.y + y + 8, track, m.startY, m.endY, style_.colorAdd);

    icon(x, y, zsnes_data::kIconUpArrow, upHeld ? 3 : 0);
    icon(x, y + barSize - 8, zsnes_data::kIconDownArrow, downHeld ? 3 : 0);
    return m;
}

void WindowPainter::tabs(std::span<const std::string_view> labels, int active) {
    const std::uint8_t w = style_.color;
    // GUIDrawTArea: the strip behind the tabs, and the line under it.
    for (int i = 0; i < 12; ++i) {
        canvas_.hline(style_.x, style_.x + style_.width, style_.y + 10 + i, plus(w, 1));
    }
    canvas_.hline(style_.x + 1, style_.x + style_.width, style_.y + 22, plus(w, 4));

    int minX = style_.x;
    const int minY = style_.y + 10;
    for (std::size_t t = 0; t < labels.size(); ++t) {
        const std::string label = toGuiText(labels[t]);
        const int right = minX + 8 + 6 * static_cast<int>(label.size());
        if (static_cast<int>(t) == active) { // DrawTabOn
            canvas_.hline(minX + 1, right, minY, plus(w, 4));
            for (int i = 1; i <= 12; ++i) canvas_.hline(minX + 1, right, minY + i, plus(w, 2));
            for (int i = 1; i <= 11; ++i) canvas_.hline(minX, minX, minY + i, plus(w, 3));
            canvas_.windowText(minX + 6, minY + 5, label, w);
            canvas_.windowText(minX + 5, minY + 4, label, style_.colorAdd == 0 ? 163 : 164);
            for (int i = 1; i <= 12; ++i) {
                canvas_.hline(right + 1, right + 1, minY + i, plus(w, 3));
            }
        } else { // DrawTabOff
            canvas_.hline(minX + 1, right, minY + 1, plus(w, 3));
            for (int i = 2; i <= 11; ++i) canvas_.hline(minX, minX, minY + i, plus(w, 2));
            const std::uint8_t color = style_.colorAdd == 0 ? 202 : 196;
            canvas_.windowText(minX + 6, minY + 6, label, color);
            canvas_.windowText(minX + 5, minY + 5, label, plus(color, 15));
            for (int i = 2; i <= 11; ++i) canvas_.hline(right + 1, right + 1, minY + i, w);
        }
        minX = right + 2;
    }
}

} // namespace retroz::gui
