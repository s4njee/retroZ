// What ZSNES 1.51 drew over the running game (video/procvid.asm): messages (copyvid), the
// frame-rate counter (showfps), the clock (ClockOutput) and the savestate slot picker
// (saveselect). Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "video/Frame.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace retroz::gui {

// MsgCount: how many frames a message stays (ZSNES: 120 NTSC, 100 PAL).
inline constexpr unsigned kMessageFrames = 120;

// The 256x224 overlay, as 0xAARRGGBB: ZSNES drew into the game picture, so text and boxes are
// opaque and its "darken" and "transparent" pixels are 50% black or white.
class Osd {
public:
    struct Options {
        bool smallText = false;   // SmallMsgText: the 5x5 GUI font, no shadow
        bool transparent = false; // GUIEnableTransp: text blended 50% with the game
        bool showFps = false;     // FPSOn
        unsigned fps = 0;         // frames drawn in the last second (lastfps)
        unsigned fpsTarget = 60;  // 60 or 50, divided by the slow-motion factor
        bool showClock = false;   // TimerEnable
        bool twelveHour = false;  // TwelveHourClock
        bool clockBox = true;     // ClockBox
        int hour = 0, minute = 0, second = 0;
    };

    // A one-line message (Msgptr / MessageOn), replacing any current one.
    void show(std::string text, unsigned frames = kMessageFrames);
    // The four 5x5 lines of SHOW ROM INFO ON LOAD (showinfogui, CSStatus..CSStatus4).
    void showInfo(std::array<std::string, 4> lines, unsigned frames = kMessageFrames);
    void clear();
    bool hasMessage() const { return frames_ > 0; }
    const std::string& message() const { return text_; }
    // A frame was drawn: the message counts down (dec dword[MessageOn]).
    void frameDrawn();

    // Draws messages, FPS and clock into `out` (resized to 256x224 and cleared). Returns
    // whether anything was drawn.
    bool render(video::Frame& out, const Options& options) const;

private:
    std::string text_;
    std::array<std::string, 4> info_;
    bool infoShown_ = false;
    unsigned frames_ = 0;
};

// The F3 slot picker (saveselect): which slot is highlighted, which slots hold states, the
// newest one on this level, and the highlighted slot's thumbnail.
struct SlotPickerView {
    int slot = 0;                    // current_zst, 0..99
    std::array<bool, 10> exists{};   // this level's slots with a state (drawfillboxsc)
    int newest = -1;                 // index 0..9 of the newest of those, or -1
    bool cursorWhite = true;         // the blinking box: white, or red
    const video::Frame* thumbnail{}; // 64x56, or null/empty for none
    bool loading = false;
};
void renderSlotPicker(video::Frame& out, const SlotPickerView& view);

// Overlay drawing primitives, in ZSNES's buffer coordinates (288 wide with a 16-pixel left
// margin; game line 0 on row 1), exposed for tests.
namespace osd {
// OutputGraphicString16b: 8x8 text with a one-pixel drop shadow.
void text8(video::Frame& out, int bufferX, int bufferRow, std::string_view text, bool transparent);
// OutputGraphicString16b5x5: 5x5 GUI-font text, opaque white, 6 pixels per character.
void text5(video::Frame& out, int bufferX, int bufferRow, std::string_view text);
// `overlay` over a picture of the same size, blended as the presenter does.
video::Frame composite(const video::Frame& base, const video::Frame& overlay);
} // namespace osd

} // namespace retroz::gui
