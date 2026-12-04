// ZSNES 1.51's look: windows, menus, prompts and the pointer drawn into the palette-indexed
// GUI canvas exactly as ZSNES drew them (src/gui/gui.asm, guiwindp.inc).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Canvas.h"
#include "gui/Theme.h"

namespace retroz::gui {

class ZsnesTheme final : public Theme {
public:
    explicit ZsnesTheme(Canvas& canvas) : canvas_(canvas) {}

    std::unique_ptr<Painter> window(int x, int y, int width, int height, int depth,
                                    std::string_view title) override;
    void menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                 WindowButtons buttons) override;
    void bindingPrompt(std::span<const OwnedText> lines, bool large) override;
    void pointer(int x, int y, bool shadow) override;
    void message(GuiText text) override;

private:
    Canvas& canvas_;
};

} // namespace retroz::gui
