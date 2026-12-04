// What a GUI window draws, independent of how it looks. Screens describe their contents in
// ZSNES's window-relative coordinates through a Painter; a Theme decides what each widget looks
// like (the ZSNES theme reproduces ZSNES 1.51 pixel for pixel).
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace retroz::gui {

// Text a window shows: either a label the program wrote, which a theme may re-case, or
// verbatim data (file names, values, descriptions, anything the user typed), which it never
// changes. A string literal is a label; any other string is data unless made with label().
class GuiText {
public:
    template <std::size_t N>
    GuiText(const char (&literal)[N]) : text_(literal), label_(true) {} // NOLINT: implicit
    GuiText(std::string_view data) : text_(data) {}                     // NOLINT: implicit
    GuiText(const std::string& data) : text_(data) {}                   // NOLINT: implicit

    static GuiText label(std::string_view text) {
        GuiText t(text);
        t.label_ = true;
        return t;
    }

    std::string_view view() const { return text_; }
    bool isLabel() const { return label_; }

private:
    std::string_view text_;
    bool label_ = false;
};

// A GuiText that owns its text, for text kept between frames (a prompt, a message).
struct OwnedText {
    std::string text;
    bool label = false;

    OwnedText() = default;
    template <std::size_t N>
    OwnedText(const char (&literal)[N]) : text(literal), label(true) {} // NOLINT: implicit
    OwnedText(std::string data) : text(std::move(data)) {}              // NOLINT: implicit
    OwnedText(GuiText t) : text(t.view()), label(t.isLabel()) {}        // NOLINT: implicit

    GuiText view() const { return label ? GuiText::label(text) : GuiText(text); }
    bool operator==(const OwnedText&) const = default;
};

// What a run of text means. The ZSNES theme maps each to the colors ZSNES used.
enum class Ink : std::uint8_t {
    Label,    // GUIDisplayText: grey with a shadow
    Heading,  // GUIDisplayTextY: yellow
    Value,    // GUIDisplayTextG and the list text: green
    Disabled, // a setting retroZ can't honor (a retroZ addition): the shadow color only
    Error,    // a value out of range (CHEAT SEARCH's new value)
};

// Text reaches the painter as UTF-8. Lengths count characters (see Utf8.h): ZSNES's font gives
// each one 6 units, which is the room a theme has for the text.
struct TextOptions {
    int maxChars = -1;    // draw at most this many characters
    bool keepEnd = false; // ...the last ones (a long path), not the first
    bool dots = false;    // ...ending a cut text in "..", within maxChars
    int underline = -1;   // the shortcut letter's index, or -1
    // ZSNES draws this text's shadow one pixel left of it instead of right (the CHEAT SEARCH
    // results). The text itself is still at (x-1, y-1).
    bool shadowLeft = false;

    bool operator==(const TextOptions&) const = default;
};

// Which of ZSNES's button text colors (GUItextcolor) a button uses.
enum class ButtonTone : std::uint8_t {
    Standard,  // 217 in the front window, 211 behind
    Dialog,    // RESET and STATE CONFIRM's YES/NO: 220 in front, 211 behind
    LoadQuirk, // the Load window's LOAD button: 217 in front, 111 behind
};

// A window on screen. The colors are ZSNES's for its depth in the stack (cwindrawn): the front
// window is drawn brightest, the next one darker, all others darker still.
struct WindowStyle {
    int x = 0;              // GUIwinposx
    int y = 0;              // GUIwinposy
    int width = 0;          // GUIwinsizex
    int height = 0;         // GUIwinsizey (body, below the 10-pixel title bar)
    int depth = 0;          // 0 for the front window
    int colorAdd = 0;       // GUIWincoladd: 0 for the front window, 4 otherwise
    std::uint8_t color = 0; // GUIWincol: 148, 153 or 158

    static WindowStyle forDepth(int x, int y, int width, int height, int depth);
};

// Draws a window's contents at window-relative coordinates, the way ZSNES's window macros do.
// Positions are ZSNES's: text at (x, y) is drawn at (x-1, y-1) with its shadow at (x, y), and
// every widget fills the rectangle ZSNES gives it, so hit-testing is the same in every theme.
class Painter {
public:
    explicit Painter(const WindowStyle& style) : style_(style) {}
    virtual ~Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    const WindowStyle& style() const { return style_; }
    bool front() const { return style_.depth == 0; }

    // Text in one ink, with its shadow.
    void text(int x, int y, GuiText s, Ink ink = Ink::Label, TextOptions options = {}) {
        drawText(x, y, s, ink, options);
    }
    // GUIDisplayTextu: label text with the shortcut letter at `underlinePos` underlined.
    void textUnderlined(int x, int y, GuiText s, int underlinePos) {
        drawText(x, y, s, Ink::Label, {.underline = underlinePos});
    }
    void textYellow(int x, int y, GuiText s) { drawText(x, y, s, Ink::Heading, {}); }
    void textGreen(int x, int y, GuiText s) { drawText(x, y, s, Ink::Value, {}); }
    void textDisabled(int x, int y, GuiText s, int underlinePos = -1) {
        drawText(x, y, s, Ink::Disabled, {.underline = underlinePos});
    }

    // The red box around RESET's and STATE CONFIRM's keyboard choice.
    void marker(int x1, int y1, int x2, int y2) { drawMarker(x1, y1, x2, y2); }

    // DrawGUIWinBox2: a list's cursor bar, `rows` lines from x1 to x2+1 starting at row y.
    void cursorBar(int x1, int x2, int y, int rows) { drawCursorBar(x1, x2, y, rows); }

    // DrawGUIButton x1,y1,x2,y2: a raised button, sunken while `pressed`. Fills x1..x2+1,
    // y1..y2. (dx, dy) nudge the label.
    void button(int x1, int y1, int x2, int y2, GuiText label, bool pressed,
                ButtonTone tone = ButtonTone::Standard, int dx = 0, int dy = 0) {
        drawButton(x1, y1, x2, y2, label, pressed, tone, dx, dy);
    }

    // GUIDisplayCheckbox / GUIDisplayCheckboxu: a check box with its label at (x+15, y+5).
    void checkbox(int x, int y, bool checked, GuiText label, int underlinePos = -1,
                  bool enabled = true) {
        drawCheckbox(x, y, checked, label, underlinePos, enabled);
    }

    // GUIDisplayButtonHoleTu: a radio button with its label at (x+15, y+3).
    void radio(int x, int y, bool selected, GuiText label, int underlinePos = -1,
               bool enabled = true) {
        drawRadio(x, y, selected, label, underlinePos, enabled);
    }

    // GUIDrawSlider: a horizontal track from minX to minX+width at row y, the thumb `position`
    // pixels along it, and the value after the track.
    void slider(int minX, int width, int y, int position, GuiText valueText) {
        drawSlider(minX, width, y, position, valueText);
    }

    // GUIDisplayBBox / GUIDisplayBBoxS: a sunken box (text fields, lists). The S variant has no
    // right border. A focused box is the one with the keyboard (drawn red by ZSNES).
    void sunkenBox(int x1, int y1, int x2, int y2, bool rightBorder = true, bool focused = false) {
        drawSunkenBox(x1, y1, x2, y2, rightBorder, focused);
    }

    // GUIOuttextwin2d: the text of a text field (drawn inside a sunkenBox), showing at most the
    // last `visibleChars` characters, plus the '_' cursor while it blinks on.
    void fieldText(int x, int y, GuiText value, int visibleChars, bool cursorVisible) {
        drawFieldText(x, y, value, visibleChars, cursorVisible);
    }

    // DDrawBox: a bordered key-binding field showing a 3-character key name.
    void keyField(int x, int y, GuiText keyName) { drawKeyField(x, y, keyName, true); }
    // DGOptnsDrawBox2: the borderless key field used in the input window.
    void keyFieldPlain(int x, int y, GuiText keyName) { drawKeyField(x, y, keyName, false); }

    // DrawSlideBar: up/down arrows and the scroll thumb for a list `barSize` pixels tall. The
    // metrics are ZSNES's in every theme, since the screens' click handling uses them.
    struct ScrollMetrics {
        int below = 0;  // track pixels below the thumb (minus one), ZSNES's first output
        int startY = 0; // thumb start, relative to the track
        int endY = 0;   // thumb end, relative to the track

        bool operator==(const ScrollMetrics&) const = default;
    };
    static ScrollMetrics scrollMetrics(int listPosition, int listSize, int visibleRows,
                                       int barSize);
    ScrollMetrics scrollBar(int x, int y, int listPosition, int listSize, int visibleRows,
                            int barSize, bool upHeld = false, bool downHeld = false) {
        const ScrollMetrics m = scrollMetrics(listPosition, listSize, visibleRows, barSize);
        drawScrollBar(x, y, barSize, m, upHeld, downHeld);
        return m;
    }
    // The same with the metrics already worked out (replaying a recorded frame).
    void replayScrollBar(int x, int y, int barSize, const ScrollMetrics& m, bool upHeld,
                         bool downHeld) {
        drawScrollBar(x, y, barSize, m, upHeld, downHeld);
    }

    // GUIDrawTArea + GUIDrawTabs: the tab strip across the top of a window. `active` is the
    // index of the selected tab.
    void tabs(std::span<const std::string_view> labels, int active) { drawTabs(labels, active); }

protected:
    virtual void drawText(int x, int y, GuiText s, Ink ink, const TextOptions& options) = 0;
    virtual void drawMarker(int x1, int y1, int x2, int y2) = 0;
    virtual void drawCursorBar(int x1, int x2, int y, int rows) = 0;
    virtual void drawButton(int x1, int y1, int x2, int y2, GuiText label, bool pressed,
                            ButtonTone tone, int dx, int dy) = 0;
    virtual void drawCheckbox(int x, int y, bool checked, GuiText label, int underlinePos,
                              bool enabled) = 0;
    virtual void drawRadio(int x, int y, bool selected, GuiText label, int underlinePos,
                           bool enabled) = 0;
    virtual void drawSlider(int minX, int width, int y, int position, GuiText valueText) = 0;
    virtual void drawSunkenBox(int x1, int y1, int x2, int y2, bool rightBorder, bool focused) = 0;
    virtual void drawFieldText(int x, int y, GuiText value, int visibleChars,
                               bool cursorVisible) = 0;
    virtual void drawKeyField(int x, int y, GuiText keyName, bool bordered) = 0;
    virtual void drawScrollBar(int x, int y, int barSize, const ScrollMetrics& m, bool upHeld,
                               bool downHeld) = 0;
    virtual void drawTabs(std::span<const std::string_view> labels, int active) = 0;

    WindowStyle style_;
};

} // namespace retroz::gui
