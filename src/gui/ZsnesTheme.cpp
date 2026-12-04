// ZSNES 1.51's look (DisplayBoxes, DisplayMenu, guipresstest, DrawMouse and the GUICMessage
// line in src/gui/gui.asm).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/ZsnesTheme.h"

#include "gui/Window.h"

namespace retroz::gui {

std::unique_ptr<Painter> ZsnesTheme::window(int x, int y, int width, int height, int depth,
                                            std::string_view title) {
    return std::make_unique<ZsnesPainter>(
        canvas_, drawWindowFrame(canvas_, x, y, width, height, depth, title));
}

void ZsnesTheme::menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                         WindowButtons buttons) {
    bar.draw(canvas_, open, row, pressedButton, buttons);
}

void ZsnesTheme::bindingPrompt(std::span<const OwnedText> lines, bool large) {
    // guipresstest(b): a plain box over everything.
    const int x1 = large ? 65 : 75;
    const int y1 = large ? 80 : 95;
    const int x2 = large ? 194 : 180;
    const int y2 = large ? 126 : 131;
    canvas_.box(x1, y1, x2, y2, 160);
    canvas_.box(x1, y1, x2, y1, 162);
    canvas_.box(x1, y1, x1, y2, 161);
    canvas_.box(x2, y1, x2, y2, 159);
    canvas_.box(x1, y2, x2, y2, 158);
    int y = y1 + 5;
    for (const OwnedText& line : lines) {
        const std::string text = toGuiText(line.text);
        canvas_.menuText(x1 + 6, y + 1, text, 220 - 15);
        canvas_.menuText(x1 + 5, y, text, 220);
        y += 10;
    }
}

void ZsnesTheme::pointer(int x, int y, bool shadow) { canvas_.mousePointer(x, y, shadow); }

void ZsnesTheme::message(GuiText text) {
    const std::string gui = toGuiText(text.view());
    canvas_.menuText(21, 211, gui, 50);
    canvas_.menuText(20, 210, gui, 63);
}

} // namespace retroz::gui
