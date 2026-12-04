#include "gui/DisplayList.h"

namespace retroz::gui {
namespace {

std::string owned(GuiText t) { return std::string(t.view()); }

GuiText text(const std::string& s, bool label) { return label ? GuiText::label(s) : GuiText(s); }

class RecordingPainter final : public Painter {
public:
    RecordingPainter(DisplayList& list, const WindowStyle& style) : Painter(style), list_(list) {}

protected:
    void drawText(int x, int y, GuiText s, Ink ink, const TextOptions& options) override {
        list_.ops.emplace_back(ops::Text{x, y, owned(s), s.isLabel(), ink, options});
    }
    void drawMarker(int x1, int y1, int x2, int y2) override {
        list_.ops.emplace_back(ops::Marker{x1, y1, x2, y2});
    }
    void drawCursorBar(int x1, int x2, int y, int rows) override {
        list_.ops.emplace_back(ops::CursorBar{x1, x2, y, rows});
    }
    void drawButton(int x1, int y1, int x2, int y2, GuiText label, bool pressed, ButtonTone tone,
                    int dx, int dy) override {
        list_.ops.emplace_back(
            ops::Button{x1, y1, x2, y2, owned(label), label.isLabel(), pressed, tone, dx, dy});
    }
    void drawCheckbox(int x, int y, bool checked, GuiText label, int underlinePos,
                      bool enabled) override {
        list_.ops.emplace_back(
            ops::Check{false, x, y, checked, owned(label), label.isLabel(), underlinePos, enabled});
    }
    void drawRadio(int x, int y, bool selected, GuiText label, int underlinePos,
                   bool enabled) override {
        list_.ops.emplace_back(
            ops::Check{true, x, y, selected, owned(label), label.isLabel(), underlinePos, enabled});
    }
    void drawSlider(int minX, int width, int y, int position, GuiText valueText) override {
        list_.ops.emplace_back(ops::Slider{minX, width, y, position, owned(valueText)});
    }
    void drawSunkenBox(int x1, int y1, int x2, int y2, bool rightBorder, bool focused) override {
        list_.ops.emplace_back(ops::SunkenBox{x1, y1, x2, y2, rightBorder, focused});
    }
    void drawFieldText(int x, int y, GuiText value, int visibleChars, bool cursorVisible) override {
        list_.ops.emplace_back(ops::FieldText{x, y, owned(value), visibleChars, cursorVisible});
    }
    void drawKeyField(int x, int y, GuiText keyName, bool bordered) override {
        list_.ops.emplace_back(ops::KeyField{x, y, owned(keyName), bordered});
    }
    void drawScrollBar(int x, int y, int barSize, const ScrollMetrics& m, bool upHeld,
                       bool downHeld) override {
        list_.ops.emplace_back(ops::ScrollBar{x, y, barSize, m, upHeld, downHeld});
    }
    void drawTabs(std::span<const std::string_view> labels, int active) override {
        list_.ops.emplace_back(
            ops::Tabs{std::vector<std::string>(labels.begin(), labels.end()), active});
    }

private:
    DisplayList& list_;
};

// Forwards a recorded painter call to a theme's painter through Painter's public calls.
struct Replayer {
    Theme& theme;
    std::unique_ptr<Painter> painter;

    void operator()(const ops::Window& w) {
        painter = theme.window(w.x, w.y, w.width, w.height, w.depth, w.title);
    }
    void operator()(const ops::Text& t) const {
        if (painter) painter->text(t.x, t.y, text(t.text, t.label), t.ink, t.options);
    }
    void operator()(const ops::Marker& m) const {
        if (painter) painter->marker(m.x1, m.y1, m.x2, m.y2);
    }
    void operator()(const ops::CursorBar& c) const {
        if (painter) painter->cursorBar(c.x1, c.x2, c.y, c.rows);
    }
    void operator()(const ops::Button& b) const {
        if (painter) {
            painter->button(b.x1, b.y1, b.x2, b.y2, text(b.label, b.isLabel), b.pressed, b.tone,
                            b.dx, b.dy);
        }
    }
    void operator()(const ops::Check& c) const {
        if (!painter) return;
        if (c.radio) {
            painter->radio(c.x, c.y, c.on, text(c.label, c.isLabel), c.underline, c.enabled);
        } else {
            painter->checkbox(c.x, c.y, c.on, text(c.label, c.isLabel), c.underline, c.enabled);
        }
    }
    void operator()(const ops::Slider& s) const {
        if (painter) painter->slider(s.minX, s.width, s.y, s.position, s.value);
    }
    void operator()(const ops::SunkenBox& b) const {
        if (painter) painter->sunkenBox(b.x1, b.y1, b.x2, b.y2, b.rightBorder, b.focused);
    }
    void operator()(const ops::FieldText& f) const {
        if (painter) painter->fieldText(f.x, f.y, f.value, f.visibleChars, f.cursor);
    }
    void operator()(const ops::KeyField& k) const {
        if (!painter) return;
        if (k.bordered) {
            painter->keyField(k.x, k.y, k.key);
        } else {
            painter->keyFieldPlain(k.x, k.y, k.key);
        }
    }
    void operator()(const ops::ScrollBar& s) const {
        if (painter) painter->replayScrollBar(s.x, s.y, s.barSize, s.metrics, s.upHeld, s.downHeld);
    }
    void operator()(const ops::Tabs& t) const {
        if (!painter) return;
        const std::vector<std::string_view> labels(t.labels.begin(), t.labels.end());
        painter->tabs(labels, t.active);
    }
    void operator()(const ops::Menu& m) {
        painter.reset();
        theme.menuBar(m.bar, m.open, m.row, m.pressedButton, m.buttons);
    }
    void operator()(const ops::Prompt& p) {
        painter.reset();
        theme.bindingPrompt(p.lines, p.large);
    }
    void operator()(const ops::Pointer& p) {
        painter.reset();
        theme.pointer(p.x, p.y, p.shadow);
    }
    void operator()(const ops::Message& m) {
        painter.reset();
        theme.message(m.text.view());
    }
};

} // namespace

std::unique_ptr<Painter> RecordingTheme::window(int x, int y, int width, int height, int depth,
                                                std::string_view title) {
    list_.ops.emplace_back(ops::Window{x, y, width, height, depth, std::string(title)});
    return std::make_unique<RecordingPainter>(list_,
                                              WindowStyle::forDepth(x, y, width, height, depth));
}

void RecordingTheme::menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                             WindowButtons buttons) {
    list_.ops.emplace_back(ops::Menu{bar, open, row, pressedButton, buttons});
}

void RecordingTheme::bindingPrompt(std::span<const OwnedText> lines, bool large) {
    list_.ops.emplace_back(ops::Prompt{std::vector<OwnedText>(lines.begin(), lines.end()), large});
}

void RecordingTheme::pointer(int x, int y, bool shadow) {
    list_.ops.emplace_back(ops::Pointer{x, y, shadow});
}

void RecordingTheme::message(GuiText text) {
    list_.ops.emplace_back(ops::Message{OwnedText(text)});
}

void replay(const DisplayList& list, Theme& theme) {
    Replayer r{theme, nullptr};
    for (const Op& op : list.ops) std::visit(r, op);
}

} // namespace retroz::gui
