// A look for the GUI: everything drawn above the backdrop (the frozen game and its effects).
// The ZSNES theme (ZsnesTheme.h) is ZSNES 1.51's look, pixel for pixel.
#pragma once

#include "gui/Menu.h"
#include "gui/Painter.h"
#include "video/Frame.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace retroz::gui {

class Theme {
public:
    Theme() = default;
    virtual ~Theme() = default;
    Theme(const Theme&) = delete;
    Theme& operator=(const Theme&) = delete;

    // GUIDrawWindowBox: a window's frame (title bar, borders, close box) at the given depth in
    // the stack, then a painter for its body.
    virtual std::unique_ptr<Painter> window(int x, int y, int width, int height, int depth,
                                            std::string_view title) = 0;

    // DisplayMenu: the menu bar and the open drop-down. `open` is GUIcmenupos, `row`
    // GUIcrowpos, `pressedButton` GUIcwinpress.
    virtual void menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                         WindowButtons buttons) = 0;

    // guipresstest / guipresstestb: the box asking for a key or gamepad control. Each line is a
    // label or data (a control's name from the core).
    virtual void bindingPrompt(std::span<const OwnedText> lines, bool large) = 0;

    // DrawMouse.
    virtual void pointer(int x, int y, bool shadow) = 0;

    // GUICMessage: a line of text at the bottom of the GUI.
    virtual void message(GuiText text) = 0;

    // The colors the backdrop (the frozen game, or the empty background without one) is drawn
    // with: entries 0..31 of the GUI palette are its 31-step ramp, as 0xFFRRGGBB. A theme can
    // recolor them; ZSNES's tints them with the GUI background color.
    virtual void backdropPalette(std::span<std::uint32_t, 256> /*palette*/, bool /*gameShown*/) {}

    // --- High-resolution themes ----------------------------------------------------------------
    // A high-resolution theme draws over the 256x224 backdrop into a surface of its own, the
    // size of the GUI on screen in device pixels. The GUI records each frame's calls and only
    // asks the theme to draw (between beginFrame and endFrame) when they changed.
    virtual bool highResolution() const { return false; }
    // `unit` is the device pixels per GUI unit (the surface is 256 x 224 units).
    virtual void beginFrame(video::Frame& /*surface*/, float /*unit*/) {}
    virtual void endFrame() {}
    // Whether the system's mouse cursor stays visible over the GUI instead of a drawn pointer.
    virtual bool systemCursor() const { return false; }
};

} // namespace retroz::gui
