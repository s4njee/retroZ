// A recording of everything the GUI asked a theme to draw in one frame. The high-resolution
// themes draw from it only when it differs from the last frame's, and tests read it to check
// the layout (where each widget and run of text went) without drawing anything.
#pragma once

#include "gui/Theme.h"

#include <string>
#include <variant>
#include <vector>

namespace retroz::gui {

namespace ops {

struct Window {
    int x, y, width, height, depth;
    std::string title;
    bool operator==(const Window&) const = default;
};
struct Text {
    int x, y;
    std::string text;
    bool label;
    Ink ink;
    TextOptions options;
    bool operator==(const Text&) const = default;
};
struct Marker {
    int x1, y1, x2, y2;
    bool operator==(const Marker&) const = default;
};
struct CursorBar {
    int x1, x2, y, rows;
    bool operator==(const CursorBar&) const = default;
};
struct Button {
    int x1, y1, x2, y2;
    std::string label;
    bool isLabel, pressed;
    ButtonTone tone;
    int dx, dy;
    bool operator==(const Button&) const = default;
};
struct Check { // a checkbox or radio button
    bool radio;
    int x, y;
    bool on;
    std::string label;
    bool isLabel;
    int underline;
    bool enabled;
    bool operator==(const Check&) const = default;
};
struct Slider {
    int minX, width, y, position;
    std::string value;
    bool operator==(const Slider&) const = default;
};
struct SunkenBox {
    int x1, y1, x2, y2;
    bool rightBorder, focused;
    bool operator==(const SunkenBox&) const = default;
};
struct FieldText {
    int x, y;
    std::string value;
    int visibleChars;
    bool cursor;
    bool operator==(const FieldText&) const = default;
};
struct KeyField {
    int x, y;
    std::string key;
    bool bordered;
    bool operator==(const KeyField&) const = default;
};
struct ScrollBar {
    int x, y, barSize;
    Painter::ScrollMetrics metrics;
    bool upHeld, downHeld;
    bool operator==(const ScrollBar&) const = default;
};
struct Tabs {
    std::vector<std::string> labels;
    int active;
    bool operator==(const Tabs&) const = default;
};
struct Menu {
    MenuBar bar;
    MenuId open;
    int row, pressedButton;
    WindowButtons buttons;
    bool operator==(const Menu&) const = default;
};
struct Prompt {
    std::vector<OwnedText> lines;
    bool large;
    bool operator==(const Prompt&) const = default;
};
struct Pointer {
    int x, y;
    bool shadow;
    bool operator==(const Pointer&) const = default;
};
struct Message {
    OwnedText text;
    bool operator==(const Message&) const = default;
};

} // namespace ops

using Op =
    std::variant<ops::Window, ops::Text, ops::Marker, ops::CursorBar, ops::Button, ops::Check,
                 ops::Slider, ops::SunkenBox, ops::FieldText, ops::KeyField, ops::ScrollBar,
                 ops::Tabs, ops::Menu, ops::Prompt, ops::Pointer, ops::Message>;

struct DisplayList {
    std::vector<Op> ops;
    bool operator==(const DisplayList&) const = default;
};

// A theme that draws nothing and records every call into a display list. Painter calls follow
// the Window op of the window they belong to.
class RecordingTheme final : public Theme {
public:
    explicit RecordingTheme(DisplayList& list) : list_(list) {}

    std::unique_ptr<Painter> window(int x, int y, int width, int height, int depth,
                                    std::string_view title) override;
    void menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                 WindowButtons buttons) override;
    void bindingPrompt(std::span<const OwnedText> lines, bool large) override;
    void pointer(int x, int y, bool shadow) override;
    void message(GuiText text) override;

private:
    DisplayList& list_;
};

// Draws a recorded frame with `theme`.
void replay(const DisplayList& list, Theme& theme);

} // namespace retroz::gui
