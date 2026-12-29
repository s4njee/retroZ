// OPTIONS, SOUND CONFIG, MISC KEYS, SETUP PATHS, SAVE OPTIONS and SPEED OPTIONS: ports of
// DisplayGUIOption, DisplayGUISound, DisplayGameOptns, DisplayGUIPaths, DisplayGUISave and
// DisplayGUISpeed with their click (guimouse.inc) and key (guikeys.inc) handlers.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/ConfigScreens.h"

#include "gui/Gui.h"
#include "gui/screens/Screens.h"

#include <array>
#include <format>

namespace retroz::gui {
namespace {

using config::Hotkey;
using widgets::hitsCheckbox;
using widgets::hitsRadio;
using widgets::inArea;

void toggle(bool& b) { b = !b; }

std::string hotkeyName(Gui& gui, Hotkey h) {
    return gui.settings().hotkeys[static_cast<std::size_t>(h)].shortName();
}

// DDrawBox / DGOptnsProcBox: the box is drawn at (x, y); clicks land on (x+1..x+20, y+1..y+7).
struct HotkeyBox {
    int x, y;
    Hotkey hotkey;
};
bool hitsKeyBox(int x, int y, const HotkeyBox& b) {
    return inArea(x, y, b.x + 1, b.y + 1, b.x + 20, b.y + 7);
}

// ZSNES's two-digit boxes: "08" (Saves) or " 8" (Speed).
std::string twoDigits(int value, bool spaceForZero) {
    std::string s = std::format("{:02}", value % 100);
    if (spaceForZero && s[0] == '0') s[0] = ' ';
    return s;
}

// GUIPHoldbutton2: a +/- button changes `value` as it is pressed, then holds like a button.
void stepButton(Gui& gui, int x, int y, int x1, int y1, int x2, int y2, int id, int& value,
                int delta, int limit) {
    if (!inArea(x, y, x1, y1, x2, y2) || gui.holding()) return;
    gui.holdButton(x1, y1, x2, y2, id);
    if (value != limit) value += delta;
    gui.host().settingsChanged();
}

} // namespace

void promptHotkey(Gui& gui, Hotkey hotkey) {
    gui.promptBinding({"ENTER THE KEY", "OR BUTTON TO USE", "(ESC TO CLEAR)"},
                      [hotkey](Gui& g, std::optional<input::Binding> b) {
                          g.settings().hotkeys[static_cast<std::size_t>(hotkey)] =
                              b.value_or(input::Binding{});
                          g.host().settingsChanged();
                      });
}

// --- OPTIONS ----------------------------------------------------------------------------------

void OptionsScreen::draw(Gui& gui, Painter& p) {
    const auto& o = gui.settings().options;
    // ZSNES's Windows build had the SYSTEM switches; retroZ offers them everywhere it can.
    p.textYellow(11, 13, "SYSTEM:");
    p.checkbox(11, 28, o.pauseInBackground, "PAUSE EMU IN BACKGROUND", 13);
    p.checkbox(11, 38, false, "INCREASE EMU PRIORITY", 16, false);
    p.checkbox(11, 48, o.disableScreenSaver, "DISABLE POWER MANAGEMENT", 0);
    p.checkbox(11, 55, o.allowNetworkAccess, "ALLOW NETWORK ACCESS", 6);

    // The SNES renderer belongs to the core, so ZSNES's engine switches don't apply.
    p.textYellow(11, 63, "GFX ENGINES:");
    p.checkbox(11, 68, true, "USE NEW GFX ENG", 4, false);

    p.textYellow(140, 63, "SSHOTS:");
    p.radio(143, 70, o.screenshotFormat == 0, "BMP", 2);
    p.radio(143, 80, o.screenshotFormat == 1, "PNG", 2);

    p.textYellow(11, 93, "ROM:");
    // retroZ also applies UPS and BPS patches here.
    p.checkbox(11, 98, o.autoPatch, "ENABLE IPS AUTO-PATCHING", 7);
    p.checkbox(11, 108, o.showRomInfo, "SHOW ROM INFO ON LOAD", 3);
    p.checkbox(11, 118, o.logRomInfo, "LOG ROM INFO", 4);

    p.textYellow(11, 133, "OVERLAYS:");
    p.checkbox(11, 138, o.fpsAtStart, "SHOW FPS CNTR ON EMU LOAD", 5);
    p.checkbox(11, 148, o.showClock, "SHOW CLOCK", 5);
    if (o.showClock) {
        p.checkbox(89, 148, o.twelveHourClock, "12 HOUR MODE", 0);
        p.checkbox(11, 158, o.clockBox, "SHOW CLOCK BOX", 13);
    }

    p.textYellow(11, 173, "MESSAGES:");
    p.checkbox(11, 178, o.smallMessages, "USE SMALL MESSAGE TEXT", 4);
    p.checkbox(11, 188, o.transparentMessages, "USE TRANSPARENT TEXT", 4);
}

void OptionsScreen::click(Gui& gui, int x, int y) {
    auto& o = gui.settings().options;
    if (hitsCheckbox(x, y, 11, 28)) toggle(o.pauseInBackground);
    if (hitsCheckbox(x, y, 11, 48)) toggle(o.disableScreenSaver);
    if (hitsCheckbox(x, y, 11, 55)) toggle(o.allowNetworkAccess);
    if (hitsRadio(x, y, 143, 70)) o.screenshotFormat = 0;
    if (hitsRadio(x, y, 143, 80)) o.screenshotFormat = 1;
    if (hitsCheckbox(x, y, 11, 98)) toggle(o.autoPatch);
    if (hitsCheckbox(x, y, 11, 108)) toggle(o.showRomInfo);
    if (hitsCheckbox(x, y, 11, 118)) toggle(o.logRomInfo);
    if (hitsCheckbox(x, y, 11, 138)) toggle(o.fpsAtStart);
    if (hitsCheckbox(x, y, 11, 148)) toggle(o.showClock);
    if (hitsCheckbox(x, y, 89, 148)) toggle(o.twelveHourClock);
    if (hitsCheckbox(x, y, 11, 158)) toggle(o.clockBox);
    if (hitsCheckbox(x, y, 11, 178)) toggle(o.smallMessages);
    if (hitsCheckbox(x, y, 11, 188)) toggle(o.transparentMessages);
    gui.host().settingsChanged();
}

void OptionsScreen::key(Gui& gui, GuiKey, char, char upper) {
    // GUIOptionKeys.
    auto& o = gui.settings().options;
    switch (upper) {
    case 'P': o.screenshotFormat = 0; break;
    case 'G': o.screenshotFormat = 1; break;
    case 'F': toggle(o.fpsAtStart); break;
    case 'C': toggle(o.showClock); break;
    case 'X': toggle(o.clockBox); break;
    case '1': toggle(o.twelveHourClock); break;
    case 'S': toggle(o.smallMessages); break;
    case 'R': toggle(o.logRomInfo); break;
    case 'W': toggle(o.showRomInfo); break;
    case 'T': toggle(o.transparentMessages); break;
    case 'B': toggle(o.pauseInBackground); break;
    case 'D': toggle(o.disableScreenSaver); break;
    case 'I': toggle(o.autoPatch); break;
    case 'N': toggle(o.allowNetworkAccess); break;
    default: return;
    }
    gui.host().settingsChanged();
}

// --- SOUND CONFIG -----------------------------------------------------------------------------

void SoundScreen::draw(Gui& gui, Painter& p) {
    const auto& s = gui.settings().sound;
    p.textYellow(6, 16, "SOUND SWITCHES:");
    // The core always emulates the SPC700; there is nothing to switch off.
    p.checkbox(11, 21, false, "DISABLE SPC EMULATION", 0, false);
    p.checkbox(11, 31, s.enabled, "ENABLE SOUND", 0);
    if (s.enabled) {
        p.checkbox(11, 41, s.stereo, "ENABLE STEREO SOUND", 7);
        if (s.stereo) {
            p.checkbox(11, 51, s.reverseStereo, "REVERSE STEREO CHANNELS", 2);
            p.checkbox(11, 61, false, "SIMULATE SURROUND SOUND", 2, false);
        }
    }

    // SoundInterpType becomes the SNES core's audio interpolation option.
    p.textYellow(6, 152, "INTERPOLATION:");
    p.radio(11, 157, s.interpolation == 0, "NONE", 0);
    p.radio(11, 167, s.interpolation == 1, "GAUSSIAN", 0);
    p.radio(11, 177, s.interpolation == 2, "CUBIC SPLINE", 0);

    p.textYellow(106, 152, "LOWPASS:");
    p.radio(111, 157, true, "NONE", 1, false);
    p.radio(111, 167, false, "SIMPLE", 1, false);
    p.radio(111, 177, false, "DYNAMIC", 1, false);

    // The output rate is the sound device's; retroZ resamples to it.
    p.textYellow(6, 93, "SAMPLING RATE:");
    p.sunkenBox(15, 101, 69, 109);
    p.textGreen(23, 104, "   AUTO");

    p.textYellow(6, 116, "VOLUME LEVEL:");
    // VolslidSet / VolslidText: the value is the position; three digits and '%'.
    p.slider(15, 100, 131, s.volume, std::format("{:>3}%", s.volume));
}

void SoundScreen::click(Gui& gui, int x, int y) {
    auto& s = gui.settings().sound;
    if (hitsCheckbox(x, y, 11, 31)) toggle(s.enabled);
    if (hitsCheckbox(x, y, 11, 41)) toggle(s.stereo);
    if (hitsCheckbox(x, y, 11, 51)) toggle(s.reverseStereo);
    for (int i = 0; i < 3; ++i) {
        if (!hitsRadio(x, y, 11, 157 + 10 * i)) continue;
        s.interpolation = i;
        // SoundInterpType is the SNES core's interpolation option; the last change wins.
        static constexpr std::array<const char*, 3> kValues{"none", "gaussian", "cubic"};
        gui.host().setCoreOption("snes9x_audio_interpolation",
                                 kValues[static_cast<std::size_t>(i)]);
    }
    if (inArea(x, y, 15, 129, 115, 133)) {
        s.volume = x - 15;
        gui.holdSlider(15, 115, 131);
    }
    gui.host().settingsChanged();
}

void SoundScreen::key(Gui& gui, GuiKey, char, char upper) {
    auto& s = gui.settings().sound;
    switch (upper) {
    case 'E': toggle(s.enabled); break;
    case 'S': toggle(s.stereo); break;
    case 'V': toggle(s.reverseStereo); break;
    default: return;
    }
    gui.host().settingsChanged();
}

// --- MISC KEYS --------------------------------------------------------------------------------

namespace {

constexpr std::array<HotkeyBox, 32> kMiscBoxes{{
    {26, 22, Hotkey::Bg1},         {71, 22, Hotkey::Bg2},          {116, 22, Hotkey::Bg3},
    {161, 22, Hotkey::Bg4},        {206, 22, Hotkey::Obj},         {26, 40, Hotkey::Channel1},
    {71, 40, Hotkey::Channel2},    {116, 40, Hotkey::Channel3},    {161, 40, Hotkey::Channel4},
    {213, 40, Hotkey::VolumeUp},   {26, 49, Hotkey::Channel5},     {71, 49, Hotkey::Channel6},
    {116, 49, Hotkey::Channel7},   {161, 49, Hotkey::Channel8},    {213, 49, Hotkey::VolumeDown},
    {32, 69, Hotkey::QuickLoad},   {90, 69, Hotkey::QuickReset},   {141, 69, Hotkey::QuickExit},
    {199, 69, Hotkey::Clock},      {32, 79, Hotkey::Chat},         {109, 79, Hotkey::Snapshot},
    {185, 79, Hotkey::SaveSpc},    {77, 99, Hotkey::SwapPlayers},  {77, 109, Hotkey::Panic},
    {77, 119, Hotkey::ShowFps},    {77, 129, Hotkey::Battery},     {190, 99, Hotkey::NewGfx},
    {190, 109, Hotkey::BgWindow},  {190, 119, Hotkey::OffsetMode}, {190, 129, Hotkey::GammaUp},
    {190, 139, Hotkey::GammaDown}, {77, 139, Hotkey::GameFocus},
}};

// Hotkeys for ZSNES features retroZ has no counterpart for (netplay chat, SPC dumps, ZSNES's
// own renderer switches): shown greyed, not editable.
bool miscKeyAvailable(Hotkey h) {
    return h != Hotkey::Chat && h != Hotkey::SaveSpc && h != Hotkey::NewGfx &&
           h != Hotkey::BgWindow && h != Hotkey::OffsetMode;
}

} // namespace

void MiscKeysScreen::draw(Gui& gui, Painter& p) {
    p.textYellow(6, 16, "BG DISABLES:");
    for (int i = 0; i < 4; ++i) p.text(9 + 45 * i, 25, std::format("BG{}", i + 1));
    p.text(9 + 180, 25, "OBJ");
    p.textYellow(6, 34, "SOUND KEYS:");
    for (int i = 0; i < 4; ++i) {
        p.text(9 + 45 * i, 43, std::format("CH{}", i + 1));
        p.text(9 + 45 * i, 52, std::format("CH{}", i + 5));
    }
    p.text(9 + 180, 43, "+VOL");
    p.text(9 + 180, 52, "-VOL");
    p.textYellow(6, 61, "QUICK KEYS:");
    p.text(9, 72, "LOAD");
    p.text(9 + 52, 72, "RESET");
    p.text(9 + 109, 72, "EXIT");
    p.text(9 + 160, 72, "CLOCK");
    p.textDisabled(9, 82, "CHAT");
    p.text(9 + 52, 82, "SNAPSHOT");
    p.textDisabled(137, 82, "SAVE SPC");
    p.textYellow(6, 93, "MISC TOGGLES:");
    p.text(9, 102, "USE PL12/34");
    p.text(9, 112, "PANIC KEY");
    p.text(9, 122, "DISPLAY FPS");
    p.text(9, 132, "BATT POWER");
    p.text(9, 142, "GAME FOCUS"); // retroZ
    p.textYellow(119, 93, "GFX TOGGLES:");
    p.textDisabled(122, 102, "NEW GFX ENG");
    p.textDisabled(122, 112, "BG WINDOW");
    p.textDisabled(122, 122, "OFFSET MODE");
    p.text(122, 132, "+ GAMMA");
    p.text(122, 142, "- GAMMA");
    for (const auto& b : kMiscBoxes) p.keyField(b.x, b.y, hotkeyName(gui, b.hotkey));
}

void MiscKeysScreen::click(Gui& gui, int x, int y) {
    for (const auto& b : kMiscBoxes) {
        if (hitsKeyBox(x, y, b) && miscKeyAvailable(b.hotkey)) {
            promptHotkey(gui, b.hotkey);
            return;
        }
    }
}

// --- SETUP PATHS ------------------------------------------------------------------------------

namespace {

struct PathField {
    std::string_view label;
    int labelX, labelY;
    int x1, y1, x2, y2; // the box
    int clickX2;        // GUITextBoxInputNach's right edge, which ZSNES set by hand
    int visible;        // characters shown (GUIOuttextwin2d's limit)
    std::string config::Settings::Paths::* value;
};

// ZSNES's SAVES and SNAPSHOTS rows, then retroZ's own folders where ZSNES had SPC dumps and
// SNES base-cart BIOSes.
const std::array<PathField, 5> kPathFields{{
    {"SAVES:", 8, 18, 75, 15, 231, 25, 230, 25, &config::Settings::Paths::saves},
    {"SNAPSHOTS:", 8, 38, 75, 35, 231, 45, 230, 25, &config::Settings::Paths::screenshots},
    {"STATES:", 8, 58, 75, 55, 231, 65, 230, 25, &config::Settings::Paths::states},
    {"BIOS:", 8, 88, 8, 95, 106, 105, 100, 15, &config::Settings::Paths::bios},
    {"CORES:", 135, 88, 135, 95, 235, 105, 235, 15, &config::Settings::Paths::cores},
}};

} // namespace

void PathsScreen::draw(Gui& gui, Painter& p) {
    auto& paths = gui.settings().paths;
    p.text(60, 78, "--BIOS AND CORES--");
    for (std::size_t i = 0; i < kPathFields.size(); ++i) {
        const PathField& f = kPathFields[i];
        p.text(f.labelX, f.labelY, GuiText::label(f.label));
        p.sunkenBox(f.x1, f.y1, f.x2, f.y2);
        const bool active = editing_ == static_cast<int>(i);
        // GUIBlinkCursor: the cursor turns on and off every 30 frames.
        p.fieldText(f.x1 + 2, f.y1 + 4, paths.*f.value, f.visible,
                    active && (blink_ / 30) % 2 == 0);
    }
    ++blink_;
}

void PathsScreen::tick(Gui&) {}

void PathsScreen::click(Gui& gui, int x, int y) {
    // GUITextBoxInputNach: clicking a box starts editing it; ZSNES's x2 is one less than the
    // drawn box.
    for (std::size_t i = 0; i < kPathFields.size(); ++i) {
        const PathField& f = kPathFields[i];
        if (inArea(x, y, f.x1, f.y1, f.clickX2, f.y2)) {
            if (editing_ >= 0 && editing_ != static_cast<int>(i)) gui.host().settingsChanged();
            editing_ = static_cast<int>(i);
            blink_ = 0;
        }
    }
}

void PathsScreen::key(Gui& gui, GuiKey key, char character, char) {
    // GUIPathKeys.
    if (editing_ < 0) return;
    std::string& value =
        gui.settings().paths.*kPathFields[static_cast<std::size_t>(editing_)].value;
    if (key == GuiKey::Backspace) {
        if (!value.empty()) value.pop_back();
    } else if (key == GuiKey::Enter) {
        editing_ = -1;
        gui.host().settingsChanged(); // init_save_paths
    } else if (key == GuiKey::Character && value.size() < 1024) {
        value += character;
    }
}

// --- SAVE OPTIONS -----------------------------------------------------------------------------

namespace {

constexpr std::array<HotkeyBox, 16> kStateBoxes{{
    {26, 129, Hotkey::Slot0},
    {71, 129, Hotkey::Slot1},
    {116, 129, Hotkey::Slot2},
    {161, 129, Hotkey::Slot3},
    {26, 138, Hotkey::Slot4},
    {71, 138, Hotkey::Slot5},
    {116, 138, Hotkey::Slot6},
    {161, 138, Hotkey::Slot7},
    {26, 147, Hotkey::Slot8},
    {71, 147, Hotkey::Slot9},
    {116, 147, Hotkey::SlotUp},
    {161, 147, Hotkey::SlotDown},
    {32, 156, Hotkey::SaveState},
    {89, 156, Hotkey::LoadState},
    {146, 156, Hotkey::PickState},
    {45, 165, Hotkey::Rewind},
}};

} // namespace

void SavesScreen::draw(Gui& gui, Painter& p) {
    const auto& s = gui.settings().saves;
    p.text(8, 19, "# OF REWIND STATES");
    p.text(8, 31, "1/5 SECONDS PER REWIND");
    p.text(9, 159, "SAVE");
    p.text(9 + 57, 159, "LOAD");
    p.text(9 + 114, 159, "PICK");
    p.text(9, 168, "REWIND");
    p.textYellow(6, 123, "STATE SHORTCUTS:");
    static constexpr std::string_view kSlots = "0123456789+-";
    for (int i = 0; i < 12; ++i) {
        p.text(9 + 45 * (i % 4), 132 + 9 * (i / 4),
               std::string("ST") + kSlots[static_cast<std::size_t>(i)]);
    }

    p.checkbox(11, 38, s.noSaveSram, "DO NOT SAVE SRAM", 0);
    if (!s.noSaveSram) p.checkbox(11, 48, s.sramCheckSave, "SRAM CHECK+SAVE", 5);
    p.checkbox(11, 58, s.loadSramWithState, "LOAD SAVESTATE W/SRAM", 0);
    p.checkbox(11, 68, s.startAtLatest, "START AT LATEST SAVE", 0);
    p.checkbox(11, 78, s.autoIncrementSlot, "AUTO INCREMENT SAVE SLOT", 5);
    p.checkbox(11, 88, s.autoState, "AUTO STATE SAVE/LOAD", 0);
    p.checkbox(11, 98, s.pauseAfterLoad, "PAUSE AFTER LOADING STATE", 0);
    p.checkbox(11, 108, s.pauseAfterRewind, "PAUSE AFTER REWIND", 12);

    p.sunkenBox(150, 17, 165, 24);
    p.textGreen(154, 19, twoDigits(s.rewindStates, false));
    p.sunkenBox(150, 29, 165, 36);
    p.textGreen(154, 31, twoDigits(s.rewindFrames, false));

    for (const auto& b : kStateBoxes) p.keyField(b.x, b.y, hotkeyName(gui, b.hotkey));

    const auto base = ButtonTone::Standard;
    const int held = gui.pressedButton();
    p.button(173, 17, 181, 25, "+", held == 70, base, -2, -1);
    p.button(184, 17, 192, 25, "-", held == 71, base, -2, -1);
    p.button(173, 29, 181, 37, "+", held == 72, base, -2, -1);
    p.button(184, 29, 192, 37, "-", held == 73, base, -2, -1);
}

void SavesScreen::click(Gui& gui, int x, int y) {
    auto& s = gui.settings().saves;
    if (hitsCheckbox(x, y, 11, 38)) toggle(s.noSaveSram);
    if (hitsCheckbox(x, y, 11, 48)) toggle(s.sramCheckSave);
    if (hitsCheckbox(x, y, 11, 58)) toggle(s.loadSramWithState);
    if (hitsCheckbox(x, y, 11, 68)) toggle(s.startAtLatest);
    if (hitsCheckbox(x, y, 11, 78)) toggle(s.autoIncrementSlot);
    if (hitsCheckbox(x, y, 11, 88)) toggle(s.autoState);
    if (hitsCheckbox(x, y, 11, 98)) toggle(s.pauseAfterLoad);
    if (hitsCheckbox(x, y, 11, 108)) toggle(s.pauseAfterRewind);
    stepButton(gui, x, y, 173, 17, 181, 24, 70, s.rewindStates, 1, 99);
    stepButton(gui, x, y, 184, 17, 192, 24, 71, s.rewindStates, -1, 0);
    stepButton(gui, x, y, 173, 29, 181, 36, 72, s.rewindFrames, 1, 99);
    stepButton(gui, x, y, 184, 29, 192, 36, 73, s.rewindFrames, -1, 1);
    for (const auto& b : kStateBoxes) {
        if (hitsKeyBox(x, y, b)) {
            promptHotkey(gui, b.hotkey);
            return;
        }
    }
    gui.host().settingsChanged();
}

void SavesScreen::key(Gui& gui, GuiKey, char, char upper) {
    // GUISaveKeys.
    auto& s = gui.settings().saves;
    switch (upper) {
    case 'I': toggle(s.autoIncrementSlot); break;
    case 'D': toggle(s.noSaveSram); break;
    case 'C': toggle(s.sramCheckSave); break;
    case 'S': toggle(s.startAtLatest); break;
    case 'A': toggle(s.autoState); break;
    case 'L': toggle(s.loadSramWithState); break;
    case 'P': toggle(s.pauseAfterLoad); break;
    case 'R': toggle(s.pauseAfterRewind); break;
    default: return;
    }
    gui.host().settingsChanged();
}

// --- SPEED OPTIONS ----------------------------------------------------------------------------

namespace {

// SpdslidText: 0..28 are slow motion ("/30" .. "/2"), 29 is "1x", above that "2x" .. "30x".
std::string speedText(int emuSpeed) {
    if (emuSpeed < 29) return std::format("/{}", 30 - emuSpeed);
    return std::format("{}x", emuSpeed - 28);
}

} // namespace

void SpeedScreen::draw(Gui& gui, Painter& p) {
    const auto& s = gui.settings().speed;
    const bool autoRate = s.frameskip == 0;
    if (autoRate) {
        p.text(6, 15, "MAX FRAME SKIP");
        p.text(40, 79, "+ EMU SPEED");
        p.text(40, 99, "- EMU SPEED");
        p.textYellow(8, 164, "EMU SPEED:");
    } else {
        p.text(6, 15, "FRAME RATE");
        p.text(40, 79, "+ FRAME RATE");
        p.text(40, 99, "- FRAME RATE");
    }
    p.text(6, 26, "FASTFWD RATIO x");
    p.text(6, 37, "SLOWDWN RATIO /");
    p.textYellow(8, 49, "SHORTCUTS:");
    p.text(40, 59, "FAST FORWARD");
    p.text(40, 69, "SLOW DOWN");
    p.text(40, 89, "RESET SPEED");
    p.text(40, 109, "PAUSE GAME");
    p.text(40, 119, "INCR FRAME");

    p.keyField(10, 76, hotkeyName(gui, autoRate ? Hotkey::SpeedUp : Hotkey::FrameRateUp));
    p.keyField(10, 96, hotkeyName(gui, autoRate ? Hotkey::SpeedDown : Hotkey::FrameRateDown));
    p.keyField(10, 56, hotkeyName(gui, Hotkey::FastForward));
    p.keyField(10, 66, hotkeyName(gui, Hotkey::SlowDown));
    p.keyField(10, 86, hotkeyName(gui, Hotkey::ResetSpeed));
    p.keyField(10, 106, hotkeyName(gui, Hotkey::Pause));
    p.keyField(10, 116, hotkeyName(gui, Hotkey::FrameAdvance));

    p.checkbox(11, 135, s.ffToggle, "TOGGLED FFWD/SLWDWN", 0);
    p.checkbox(11, 145, autoRate, "AUTO FRAME RATE", 0);

    p.sunkenBox(96, 24, 114, 31);
    p.textGreen(101, 26, twoDigits(s.ffRatio + 2, true));
    p.sunkenBox(96, 35, 114, 42);
    p.textGreen(101, 37, twoDigits(s.sdRatio + 2, true));

    const auto base = ButtonTone::Standard;
    const int held = gui.pressedButton();
    p.button(118, 24, 126, 32, "+", held == 74, base, -2, -1);
    p.button(129, 24, 137, 32, "-", held == 75, base, -2, -1);
    p.button(118, 35, 126, 43, "+", held == 76, base, -2, -1);
    p.button(129, 35, 137, 43, "-", held == 77, base, -2, -1);

    if (autoRate) p.slider(7, 116, 175, s.emuSpeed * 2, speedText(s.emuSpeed));

    p.sunkenBox(96, 13, 114, 20);
    p.textGreen(107, 15, std::to_string(autoRate ? s.maxSkip : s.frameskip - 1));
    p.button(118, 13, 126, 21, "+", held == 78, base, -2, -1);
    p.button(129, 13, 137, 21, "-", held == 79, base, -2, -1);
}

void SpeedScreen::click(Gui& gui, int x, int y) {
    auto& s = gui.settings().speed;
    if (hitsCheckbox(x, y, 11, 135)) toggle(s.ffToggle);
    if (hitsCheckbox(x, y, 11, 145)) s.frameskip = s.frameskip == 0 ? 1 : 0; // GUIClickCButtonfr

    const bool autoRate = s.frameskip == 0;
    const std::array<HotkeyBox, 7> boxes{{
        {11, 77, autoRate ? Hotkey::SpeedUp : Hotkey::FrameRateUp},
        {11, 97, autoRate ? Hotkey::SpeedDown : Hotkey::FrameRateDown},
        {11, 57, Hotkey::FastForward},
        {11, 67, Hotkey::SlowDown},
        {11, 87, Hotkey::ResetSpeed},
        {11, 107, Hotkey::Pause},
        {11, 117, Hotkey::FrameAdvance},
    }};
    for (const auto& b : boxes) {
        if (hitsKeyBox(x, y, b)) {
            promptHotkey(gui, b.hotkey);
            return;
        }
    }

    stepButton(gui, x, y, 118, 24, 126, 32, 74, s.ffRatio, 1, 28);
    stepButton(gui, x, y, 129, 24, 137, 32, 75, s.ffRatio, -1, 0);
    stepButton(gui, x, y, 118, 35, 126, 43, 76, s.sdRatio, 1, 28);
    stepButton(gui, x, y, 129, 35, 137, 43, 77, s.sdRatio, -1, 0);
    if (!autoRate) {
        stepButton(gui, x, y, 118, 13, 126, 21, 78, s.frameskip, 1, 10);
        stepButton(gui, x, y, 129, 13, 137, 21, 79, s.frameskip, -1, 1);
        return;
    }
    stepButton(gui, x, y, 118, 13, 126, 21, 78, s.maxSkip, 1, 9);
    stepButton(gui, x, y, 129, 13, 137, 21, 79, s.maxSkip, -1, 0);
    if (inArea(x, y, 7, 173, 7 + 116, 177)) {
        s.emuSpeed = (x - 7) >> 1;
        gui.holdSlider(7, 7 + 116, 175);
    }
    gui.host().settingsChanged();
}

void SpeedScreen::key(Gui& gui, GuiKey, char, char upper) {
    // GUISpeedKeys.
    auto& s = gui.settings().speed;
    if (upper == 'T') toggle(s.ffToggle);
    if (upper == 'A') s.frameskip = s.frameskip == 0 ? 1 : 0;
    gui.host().settingsChanged();
}

} // namespace retroz::gui
