// VIDEO CONFIG (window 5): DisplayGUIVideo and DisplayGUIVideoClick, with retroZ's mode list
// in place of ZSNES's resolutions, and retroZ's CORE OPTIONS window in the same style.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/Gui.h"
#include "gui/Utf8.h"
#include "gui/screens/ConfigScreens.h"
#include "gui/screens/FileList.h"
#include "gui/screens/Screens.h"
#include "libretro/CoreOptions.h"
#include "systems/Systems.h"
#include "systems/VideoOptions.h"

#include <algorithm>
#include <array>
#include <vector>

namespace retroz::gui {
namespace {

using widgets::hitsCheckbox;
using widgets::hitsRadio;
using widgets::inArea;

constexpr int kModeRows = 20;
constexpr int kModeCount = static_cast<int>(config::kVideoModes.size());
constexpr std::array kModeOrder{0, 1, 2, 3, 4, 7, 5, 6};
using video::Filter;
using video::Scanlines;

constexpr std::array kHqModes{Filter::Hq2x, Filter::Hq3x, Filter::Hq4x};
constexpr std::array kScanlines{Scanlines::None, Scanlines::Quarter, Scanlines::Half,
                                Scanlines::Full};

// VIDEO's 3D tab (a retroZ addition): the loaded core's internal-resolution option.
constexpr int kResolutionRows = 16;
constexpr int kResolutionTop = 42; // the list's first row

CoreOptions::Option const* resolutionOption(Gui& gui) {
    const CoreOptions* options = gui.host().coreOptions();
    if (!options) return nullptr;
    for (const std::string_view key : systems::internalResolutionOptionKeys()) {
        if (const auto* o = options->find(key); o && !o->values.empty()) return o;
    }
    return nullptr;
}

// The same tab for a core with a list of video settings (systems::videoOptions).
constexpr int kSettingRows = 16;
constexpr int kSettingChars = 35;

struct Setting {
    const systems::VideoOption* about;
    const CoreOptions::Option* option;
};

// The settings the core has. Row 0 of the tab is the preset; these follow it.
std::vector<Setting> videoSettings(Gui& gui) {
    std::vector<Setting> found;
    const CoreOptions* options = gui.host().coreOptions();
    if (!options) return found;
    for (const auto& about : systems::videoOptions()) {
        if (const auto* o = options->find(about.key); o && !o->values.empty()) {
            found.push_back({&about, o});
        }
    }
    return found;
}

bool reloadWaits(Gui& gui) {
    const CoreOptions* options = gui.host().coreOptions();
    return options && std::ranges::any_of(videoSettings(gui), [&](const Setting& s) {
               return systems::waitsForReload(*options, *s.option);
           });
}

int valueIndex(const CoreOptions::Option& o) {
    const auto it = std::ranges::find(o.values, o.value);
    return it == o.values.end() ? 0 : static_cast<int>(it - o.values.begin());
}

void selectFilter(config::Settings::Video& video, Filter filter) {
    video.effects.filter = filter;
    if (filter != Filter::None) {
        video.effects.scanlines = Scanlines::None;
        video.shaderPreset.clear();
    }
    if (filter == Filter::Ntsc) video.bilinear = false;
}

void selectScanlines(config::Settings::Video& video, Scanlines strength) {
    video.effects.scanlines = strength;
    if (strength != Scanlines::None) {
        video.effects.filter = Filter::None;
        video.shaderPreset.clear();
    }
}

void toggleInterpolation(config::Settings::Video& video) {
    video.bilinear = !video.bilinear;
    if (video.bilinear) video.shaderPreset.clear();
    if (video.bilinear && video.effects.filter == Filter::Ntsc) {
        video.effects.filter = Filter::None;
    }
}

} // namespace

void VideoScreen::opened(Gui& gui) {
    // GUITryMenuItem: the cursor starts on the current mode.
    const auto current = std::ranges::find(kModeOrder, gui.settings().video.mode);
    cursor_ = static_cast<int>(current - kModeOrder.begin());
    browseShaders_ = false;
    view_ = kModeCount > kModeRows ? std::min(cursor_, kModeCount - kModeRows) : 0;
}

void VideoScreen::draw(Gui& gui, Painter& p) {
    const auto& v = gui.settings().video;
    static constexpr std::array<std::string_view, 4> kTabs{"MODES", "FILTERS", "3D", "SHADER"};
    p.tabs(kTabs, tab_);
    const auto base = ButtonTone::Standard;
    if (tab_ == 3) {
        drawShader(gui, p);
        return;
    }
    if (tab_ == 2) {
        draw3d(gui, p);
        return;
    }

    if (tab_ == 0) {
        p.button(128, 30, 164, 41, "SET", gui.pressedButton() == 4, base);
        p.textYellow(130, 50, "LEGEND:");
        p.text(130, 58, "D = ALLOW FILTERS");
        p.text(130, 66, "S = STRETCH");
        p.text(130, 74, "R = KEEP RATIO");
        p.text(130, 82, "W = WINDOWED");
        p.text(130, 90, "F = FULLSCREEN");

        p.sunkenBox(5, 26, 115, 189, false);
        p.scrollBar(117, 26, view_, kModeCount, kModeRows, 164);
        p.cursorBar(5, 115, (cursor_ - view_) * 8 + 28, 7);
        for (int row = 0; row < kModeRows; ++row) {
            const int i = view_ + row;
            if (i >= kModeCount) break;
            const auto id = static_cast<std::size_t>(kModeOrder[static_cast<std::size_t>(i)]);
            p.textGreen(11, 30 + 8 * row, config::kVideoModes[id].name);
        }
        p.textYellow(7, 194, "CURRENT:");
        p.textYellow(91, 194, config::kVideoModes[static_cast<std::size_t>(v.mode)].name);
        return;
    }

    const auto f = v.effects.filter;
    const bool hq = std::ranges::find(kHqModes, f) != kHqModes.end();
    p.textYellow(13, 30, "VIDEO FILTERS:");
    p.checkbox(18, 35, v.bilinear, "BILINEAR FILTER", 1);
    p.checkbox(128, 35, f == Filter::Ntsc, "NTSC FILTER", 0);
    p.checkbox(18, 45, f == Filter::Sai, "2XSAI ENGINE", 2);
    p.checkbox(128, 45, f == Filter::SuperEagle, "SUPER EAGLE", 6);
    p.checkbox(18, 55, f == Filter::SuperSai, "SUPER 2XSAI", 2);
    p.checkbox(128, 55, hq, "HQ FILTER", 1);
    constexpr std::array<std::string_view, 3> kHqLabels{"2X", "3X", "4X"};
    for (std::size_t i = 0; i < kHqModes.size(); ++i) {
        p.radio(128 + 30 * static_cast<int>(i), 68, f == kHqModes[i], GuiText::label(kHqLabels[i]),
                -1, hq);
    }
    p.textYellow(13, 80, "SCANLINES:");
    constexpr std::array<std::string_view, 4> kLineLabels{"NONE", "25%", "50%", "FULL"};
    for (std::size_t i = 0; i < kScanlines.size(); ++i) {
        p.radio(18 + 50 * static_cast<int>(i), 87, v.effects.scanlines == kScanlines[i],
                GuiText::label(kLineLabels[i]), -1);
    }
    p.textYellow(13, 110, "MISC FILTERS:");
    p.checkbox(18, 115, v.effects.grayscale, "GRAYSCALE MODE", 0);
    // ZSNES's SDL build had no VSync switch; its Windows build did, and retroZ has one.
    p.textYellow(13, 140, "MONITOR SYNC:");
    p.checkbox(18, 145, v.vsync, "VSYNC", 0);
    p.checkbox(128, 145, v.adaptiveSync, "ADAPTIVE SYNC", 0, v.vsync);
    p.textYellow(13, 170, "DISPLAY OPTIONS:");
    p.checkbox(18, 175, v.keep43, "USE 4:3 RATIO", 8);
    p.checkbox(128, 175, v.integerScale, "INTEGER SCALE", 0);
    p.checkbox(18, 185, v.arcadePortraitWindow, "ARCADE PORTRAIT WINDOW", 0);
}

void VideoScreen::click(Gui& gui, int x, int y) {
    auto& v = gui.settings().video;
    // GUIPTabClick 0,39 and 40,91.
    if (inArea(x, y, 1, 11, 38, 22)) tab_ = 0;
    if (inArea(x, y, 41, 11, 90, 22)) tab_ = 1;
    if (inArea(x, y, 93, 11, 112, 22)) tab_ = 2; // retroZ's 3D tab, after FILTERS
    if (inArea(x, y, 115, 11, 157, 22)) tab_ = 3;
    if (tab_ == 3) {
        clickShader(gui, x, y);
        return;
    }
    if (tab_ == 2) {
        click3d(gui, x, y);
        return;
    }
    if (tab_ == 0) {
        // GUIWinControl 5,27,115,187: 8 pixels per mode from row 27.
        if (inArea(x, y, 5, 27, 115, 27 + kModeRows * 8)) {
            const int index = (y - 27) / 8 + view_;
            if (index <= kModeCount - 1) cursor_ = index;
            gui.holdBox(5, 26, 115, 28 + kModeRows * 8);
            return;
        }
        if (inArea(x, y, 130, 31, 166, 41)) gui.holdButton(130, 31, 166, 41, 4);
        return;
    }
    const auto toggle = [&](Filter filter) {
        selectFilter(v, v.effects.filter == filter ? Filter::None : filter);
    };
    if (hitsCheckbox(x, y, 18, 35)) toggleInterpolation(v);
    if (hitsCheckbox(x, y, 128, 35)) toggle(Filter::Ntsc);
    if (hitsCheckbox(x, y, 18, 45)) toggle(Filter::Sai);
    if (hitsCheckbox(x, y, 128, 45)) toggle(Filter::SuperEagle);
    if (hitsCheckbox(x, y, 18, 55)) toggle(Filter::SuperSai);
    const bool hq = std::ranges::find(kHqModes, v.effects.filter) != kHqModes.end();
    if (hitsCheckbox(x, y, 128, 55)) {
        selectFilter(v, hq ? Filter::None : Filter::Hq2x);
    }
    if (hq) {
        for (std::size_t i = 0; i < kHqModes.size(); ++i) {
            if (hitsRadio(x, y, 128 + 30 * static_cast<int>(i), 68)) selectFilter(v, kHqModes[i]);
        }
    }
    for (std::size_t i = 0; i < kScanlines.size(); ++i) {
        if (hitsRadio(x, y, 18 + 50 * static_cast<int>(i), 87)) selectScanlines(v, kScanlines[i]);
    }
    if (hitsCheckbox(x, y, 18, 115)) {
        v.effects.grayscale = !v.effects.grayscale;
        if (v.effects.grayscale) v.shaderPreset.clear();
    }
    if (hitsCheckbox(x, y, 18, 145)) v.vsync = !v.vsync;
    if (v.vsync && hitsCheckbox(x, y, 128, 145)) v.adaptiveSync = !v.adaptiveSync;
    if (hitsCheckbox(x, y, 18, 175)) v.keep43 = !v.keep43;
    if (hitsCheckbox(x, y, 128, 175)) v.integerScale = !v.integerScale;
    if (hitsCheckbox(x, y, 18, 185)) v.arcadePortraitWindow = !v.arcadePortraitWindow;
    gui.host().settingsChanged();
}

void VideoScreen::drag(Gui& gui, int x, int y) { click(gui, x, y); }

void VideoScreen::buttonReleased(Gui& gui, int button) {
    if (button >= 20 && button <= 24) {
        shaderButton(gui, button);
        return;
    }
    if (button == 25) step3d(gui, -1);
    if (button == 26) step3d(gui, 1);
    if (button == 27 && reloadWaits(gui)) gui.host().reloadGame();
    if (button != 4) return;
    // GUIProcVideo: switch to the highlighted mode.
    auto& v = gui.settings().video;
    v.mode = kModeOrder[static_cast<std::size_t>(cursor_)];
    if (config::kVideoModes[static_cast<std::size_t>(v.mode)].scale == 0) {
        v.previousFullscreen = v.mode;
    } else {
        v.previousWindowed = v.mode;
    }
    gui.host().videoModeChanged();
}

void VideoScreen::key(Gui& gui, GuiKey key, char, char upper) {
    if (key == GuiKey::Tab) {
        tab_ = (tab_ + 1) % 4;
        browseShaders_ = false;
        return;
    }
    if (tab_ == 3) {
        keyShader(gui, key, upper);
        return;
    }
    if (tab_ == 2) {
        key3d(gui, key);
        return;
    }
    if (tab_ == 0) {
        if (key == GuiKey::Up && cursor_ > 0) --cursor_;
        if (key == GuiKey::Down && cursor_ < kModeCount - 1) ++cursor_;
        if (key == GuiKey::Enter) buttonReleased(gui, 4);
        return;
    }
    auto& v = gui.settings().video;
    switch (upper) {
    case 'I': toggleInterpolation(v); break;
    case 'V': v.vsync = !v.vsync; break;
    case '4': v.keep43 = !v.keep43; break;
    case 'N':
        selectFilter(v, v.effects.filter == Filter::Ntsc ? Filter::None : Filter::Ntsc);
        break;
    case 'G':
        v.effects.grayscale = !v.effects.grayscale;
        if (v.effects.grayscale) v.shaderPreset.clear();
        break;
    default: return;
    }
    gui.host().settingsChanged();
}

void VideoScreen::draw3d(Gui& gui, Painter& p) {
    const auto settings = videoSettings(gui);
    if (settings.empty()) {
        drawResolution(gui, p);
        return;
    }
    const int count = static_cast<int>(settings.size()) + 1;
    cursor3d_ = std::clamp(cursor3d_, 0, count - 1);
    view3d_ = std::clamp(view3d_, std::max(0, cursor3d_ - kSettingRows + 1), cursor3d_);
    p.sunkenBox(5, 26, 218, 26 + kSettingRows * 8 + 2, false);
    p.scrollBar(220, 26, view3d_, count, kSettingRows, kSettingRows * 8 + 3);
    p.cursorBar(5, 218, (cursor3d_ - view3d_) * 8 + 28, 7);
    const auto row = [&](int y, std::string_view label, std::string_view value, bool waits) {
        p.text(8, y, label);
        value = utf8Substr(value, 0, 19);
        const int x = 8 + 6 * (kSettingChars - static_cast<int>(utf8Length(value)));
        if (waits) p.textYellow(x - 12, y, "*");
        p.textGreen(x, y, value);
    };
    const auto presets = systems::videoPresets();
    const int preset = systems::currentPreset(*gui.host().coreOptions());
    std::string_view help = "SETS SEVERAL OF THESE AT ONCE.";
    if (preset >= 0) help = presets[static_cast<std::size_t>(preset)].help;
    for (int line = 0; line < kSettingRows; ++line) {
        const int i = view3d_ + line;
        if (i >= count) break;
        const int y = 30 + 8 * line;
        if (i == 0) {
            row(y, "PRESET",
                preset < 0 ? "YOUR OWN" : presets[static_cast<std::size_t>(preset)].name, false);
            continue;
        }
        const auto& s = settings[static_cast<std::size_t>(i - 1)];
        row(y, s.about->label, systems::videoValue(*s.option),
            systems::waitsForReload(*gui.host().coreOptions(), *s.option));
    }
    if (cursor3d_ > 0) help = settings[static_cast<std::size_t>(cursor3d_ - 1)].about->help;
    // Two lines, broken between words.
    std::string_view rest;
    if (help.size() > 38) {
        const auto space = help.rfind(' ', 38);
        rest = help.substr(space + 1);
        help = help.substr(0, space);
    }
    p.text(6, 162, help);
    p.text(6, 170, rest);
    const bool waits = reloadWaits(gui);
    if (waits) {
        p.textYellow(6, 184, "* NEEDS APPLY");
    }
    const auto base = ButtonTone::Standard;
    p.button(110, 184, 140, 195, "<", gui.pressedButton() == 25, base);
    p.button(145, 184, 175, 195, ">", gui.pressedButton() == 26, base);
    if (waits) p.button(180, 184, 236, 195, "APPLY", gui.pressedButton() == 27, base);
}

// Changes the setting under the cursor to its next or previous value.
void VideoScreen::step3d(Gui& gui, int direction) {
    const auto settings = videoSettings(gui);
    if (settings.empty() || cursor3d_ > static_cast<int>(settings.size())) return;
    const auto next = [&](int from, std::size_t count) {
        const int n = static_cast<int>(count);
        return static_cast<std::size_t>(((from + direction) % n + n) % n);
    };
    if (cursor3d_ == 0) {
        const auto presets = systems::videoPresets();
        const int current = systems::currentPreset(*gui.host().coreOptions());
        // From settings of the player's own, either way starts at an end of the list.
        const int from = current < 0 && direction < 0 ? 0 : current;
        for (const auto& [key, value] : presets[next(from, presets.size())].values) {
            const auto* o = gui.host().coreOptions()->find(key);
            if (o && o->value != value) {
                gui.host().setCoreOption(std::string(key), std::string(value));
            }
        }
        return;
    }
    const auto& o = *settings[static_cast<std::size_t>(cursor3d_ - 1)].option;
    const std::string key = o.key;
    gui.host().setCoreOption(key, std::string(o.values[next(valueIndex(o), o.values.size())]));
}

void VideoScreen::click3d(Gui& gui, int x, int y) {
    const auto settings = videoSettings(gui);
    if (settings.empty()) {
        clickResolution(gui, x, y);
        return;
    }
    const int count = static_cast<int>(settings.size()) + 1;
    if (inArea(x, y, 5, 27, 218, 26 + kSettingRows * 8)) {
        const int index = (y - 27) / 8 + view3d_;
        if (index < count) {
            // As in CORE OPTIONS, a second click on the same row steps its value.
            if (!gui.holding() && index == cursor3d_ && gui.doubleClickTicks() != 0) {
                gui.doubleClickTicks() = 0;
                step3d(gui, 1);
            } else if (!gui.holding()) {
                gui.doubleClickTicks() = 30;
            }
            cursor3d_ = index;
        }
        gui.holdBox(5, 26, 218, 27 + kSettingRows * 8);
        return;
    }
    // The view follows the cursor, so the scroll bar's arrows move both.
    if (inArea(x, y, 220, 26, 227, 33) && view3d_ > 0) {
        --view3d_;
        cursor3d_ = std::min(cursor3d_, view3d_ + kSettingRows - 1);
    }
    if (inArea(x, y, 220, 26 + kSettingRows * 8 - 5, 227, 26 + kSettingRows * 8 + 2) &&
        view3d_ + kSettingRows < count) {
        ++view3d_;
        cursor3d_ = std::max(cursor3d_, view3d_);
    }
    if (inArea(x, y, 110, 184, 140, 195)) gui.holdButton(110, 184, 140, 195, 25);
    if (inArea(x, y, 145, 184, 175, 195)) gui.holdButton(145, 184, 175, 195, 26);
    if (reloadWaits(gui) && inArea(x, y, 180, 184, 236, 195)) {
        gui.holdButton(180, 184, 236, 195, 27);
    }
}

void VideoScreen::key3d(Gui& gui, GuiKey key) {
    const auto settings = videoSettings(gui);
    if (settings.empty()) {
        if (key == GuiKey::Up) stepResolution(gui, -1);
        if (key == GuiKey::Down) stepResolution(gui, 1);
        return;
    }
    const int last = static_cast<int>(settings.size());
    switch (key) {
    case GuiKey::Up: cursor3d_ = std::max(cursor3d_ - 1, 0); break;
    case GuiKey::Down: cursor3d_ = std::min(cursor3d_ + 1, last); break;
    case GuiKey::PageUp: cursor3d_ = std::max(cursor3d_ - kSettingRows, 0); break;
    case GuiKey::PageDown: cursor3d_ = std::min(cursor3d_ + kSettingRows, last); break;
    case GuiKey::Home: cursor3d_ = 0; break;
    case GuiKey::End: cursor3d_ = last; break;
    case GuiKey::Left: step3d(gui, -1); break;
    case GuiKey::Right: step3d(gui, 1); break;
    case GuiKey::Enter: buttonReleased(gui, 27); break; // APPLY
    default: break;
    }
}

void VideoScreen::drawResolution(Gui& gui, Painter& p) {
    const CoreOptions::Option* o = resolutionOption(gui);
    p.textYellow(13, 30, "INTERNAL RESOLUTION:");
    p.sunkenBox(5, kResolutionTop - 2, 218, kResolutionTop + kResolutionRows * 8, false);
    const int count = o ? static_cast<int>(o->values.size()) : 0;
    p.scrollBar(220, kResolutionTop - 2, resView_, count, kResolutionRows,
                kResolutionRows * 8 + 3 + 16);
    if (!o) {
        p.textDisabled(11, kResolutionTop + 2, "NO 3D CORE LOADED.");
        return;
    }
    const int current = valueIndex(*o);
    resView_ = std::clamp(resView_, std::max(0, current - kResolutionRows + 1), current);
    p.cursorBar(5, 218, (current - resView_) * 8 + kResolutionTop, 7);
    for (int row = 0; row < kResolutionRows; ++row) {
        const int i = resView_ + row;
        if (i >= count) break;
        p.textGreen(11, kResolutionTop + 2 + 8 * row,
                    utf8Substr(o->label(o->values[static_cast<std::size_t>(i)]), 0, 34));
    }
    p.text(13, kResolutionTop + kResolutionRows * 8 + 8, "ALSO IN CONFIG > CORE OPTS.");
}

void VideoScreen::clickResolution(Gui& gui, int x, int y) {
    const CoreOptions::Option* o = resolutionOption(gui);
    if (!o) return;
    const int count = static_cast<int>(o->values.size());
    const int bottom = kResolutionTop + kResolutionRows * 8;
    if (inArea(x, y, 5, kResolutionTop, 218, bottom - 1)) {
        const int index = (y - kResolutionTop) / 8 + resView_;
        if (index < count && index != valueIndex(*o)) {
            gui.host().setCoreOption(o->key, o->values[static_cast<std::size_t>(index)]);
        }
        return;
    }
    if (inArea(x, y, 220, kResolutionTop - 2, 227, kResolutionTop + 5) && resView_ > 0) {
        --resView_;
    }
    if (inArea(x, y, 220, bottom + 1, 227, bottom + 8) && resView_ + kResolutionRows < count) {
        ++resView_;
    }
}

void VideoScreen::stepResolution(Gui& gui, int direction) {
    const CoreOptions::Option* o = resolutionOption(gui);
    if (!o) return;
    const int index = valueIndex(*o) + direction;
    if (index < 0 || index >= static_cast<int>(o->values.size())) return;
    gui.host().setCoreOption(o->key, o->values[static_cast<std::size_t>(index)]);
}

// --- CORE OPTIONS (retroZ) --------------------------------------------------------------------

namespace {

constexpr int kOptionRows = 17;

// A line of the list: an option, or the heading of a v2 category (Dolphin groups its ~120
// options this way). Options without a category come first.
struct ListRow {
    int option = -1; // index into CoreOptions::all(), or -1 for a heading
    std::string_view heading;
};

std::vector<ListRow> listRows(const CoreOptions& options) {
    const auto& all = options.all();
    const auto& categories = options.categories();
    const auto known = [&](std::string_view key) {
        return std::ranges::any_of(categories, [&](const auto& c) { return c.key == key; });
    };
    std::vector<ListRow> rows;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (!known(all[i].category)) rows.push_back({static_cast<int>(i), {}});
    }
    for (const auto& c : categories) {
        bool first = true;
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (all[i].category != c.key) continue;
            if (first) rows.push_back({-1, c.description.empty() ? c.key : c.description});
            first = false;
            rows.push_back({static_cast<int>(i), {}});
        }
    }
    return rows;
}

// The nearest option row from `row` in `direction` (or the other way at the ends).
int optionRowNear(const std::vector<ListRow>& rows, int row, int direction) {
    const int n = static_cast<int>(rows.size());
    row = std::clamp(row, 0, std::max(n - 1, 0));
    for (int dir : {direction, -direction}) {
        for (int r = row; r >= 0 && r < n; r += dir) {
            if (rows[static_cast<std::size_t>(r)].option >= 0) return r;
        }
    }
    return row;
}

// One row: the description, then the value right-aligned in a 35-character line.
void optionRow(Painter& p, int x, int y, const CoreOptions::Option& o) {
    const std::string_view value = utf8Substr(o.label(o.value), 0, 12);
    const auto valueChars = static_cast<int>(utf8Length(value));
    const int room = 35 - valueChars;
    p.text(x, y, o.description.empty() ? o.key : o.description, Ink::Value, {.maxChars = room - 1});
    p.textGreen(x + 6 * room, y, value);
}

} // namespace

void CoreOptionsScreen::draw(Gui& gui, Painter& p) {
    CoreOptions* options = gui.host().coreOptions();
    const auto rows = options ? listRows(*options) : std::vector<ListRow>{};
    const int count = static_cast<int>(rows.size());
    cursor_ = optionRowNear(rows, cursor_, 1);

    if (count > 0) {
        p.textYellow(6, 16, "CORE: " + gui.host().coreName());
    } else {
        p.textYellow(6, 16, "LOAD A GAME TO SEE ITS CORE'S OPTIONS.");
    }
    p.sunkenBox(5, 26, 218, 26 + kOptionRows * 8 + 2, false);
    p.scrollBar(220, 26, view_, count, kOptionRows, kOptionRows * 8 + 3 + 16);
    if (options && count > 0) {
        p.cursorBar(5, 218, (cursor_ - view_) * 8 + 28, 7);
        for (int row = 0; row < kOptionRows; ++row) {
            const int i = view_ + row;
            if (i >= count) break;
            const ListRow& r = rows[static_cast<std::size_t>(i)];
            if (r.option < 0) {
                p.text(8, 30 + 8 * row, r.heading, Ink::Heading, {.maxChars = 35});
            } else {
                optionRow(p, 8, 30 + 8 * row, options->all()[static_cast<std::size_t>(r.option)]);
            }
        }
        const int option = rows[static_cast<std::size_t>(cursor_)].option;
        if (option >= 0) {
            const auto& o = options->all()[static_cast<std::size_t>(option)];
            const std::string& info = o.info.empty() ? o.description : o.info;
            p.text(6, 170, utf8Substr(info, 0, 39));
            if (utf8Length(info) > 39) p.text(6, 178, utf8Substr(info, 39, 39));
        }
    }
    const auto base = ButtonTone::Standard;
    p.button(110, 184, 140, 195, "<", gui.pressedButton() == 90, base);
    p.button(145, 184, 175, 195, ">", gui.pressedButton() == 91, base);
    p.button(180, 184, 236, 195, "DEFAULT", gui.pressedButton() == 92, base);
}

void CoreOptionsScreen::step(Gui& gui, int direction) const {
    CoreOptions* options = gui.host().coreOptions();
    if (!options) return;
    const auto rows = listRows(*options);
    if (cursor_ >= static_cast<int>(rows.size())) return;
    const int option = rows[static_cast<std::size_t>(cursor_)].option;
    if (option < 0) return;
    const auto& o = options->all()[static_cast<std::size_t>(option)];
    if (o.values.empty()) return;
    const auto it = std::ranges::find(o.values, o.value);
    const auto n = static_cast<std::ptrdiff_t>(o.values.size());
    const std::ptrdiff_t i = it == o.values.end() ? 0 : it - o.values.begin();
    const std::string value =
        direction == 0 ? o.defaultValue
                       : o.values[static_cast<std::size_t>(((i + direction) % n + n) % n)];
    if (value == o.value) return;
    gui.host().setCoreOption(o.key, value);
    if (systems::needsReload(*gui.host().coreOptions(), o))
        gui.showMessage("LOAD THE GAME AGAIN FOR THIS TO TAKE EFFECT.");
}

void CoreOptionsScreen::click(Gui& gui, int x, int y) {
    CoreOptions* options = gui.host().coreOptions();
    const auto rows = options ? listRows(*options) : std::vector<ListRow>{};
    const int count = static_cast<int>(rows.size());
    if (count > 0 && inArea(x, y, 5, 27, 218, 26 + kOptionRows * 8)) {
        const int index = (y - 27) / 8 + view_;
        if (index <= count - 1 && rows[static_cast<std::size_t>(index)].option >= 0) {
            // A second click on the same row steps its value, like a double click.
            if (!gui.holding() && index == cursor_ && gui.doubleClickTicks() != 0) {
                gui.doubleClickTicks() = 0;
                step(gui, 1);
            } else if (!gui.holding()) {
                gui.doubleClickTicks() = 30;
            }
            cursor_ = index;
        }
        gui.holdBox(5, 26, 218, 27 + kOptionRows * 8);
        return;
    }
    if (inArea(x, y, 220, 26, 227, 33) && view_ > 0) --view_;
    if (inArea(x, y, 220, 26 + kOptionRows * 8 + 3, 227, 26 + kOptionRows * 8 + 10) &&
        view_ + kOptionRows < count) {
        ++view_;
    }
    if (inArea(x, y, 110, 184, 140, 195)) gui.holdButton(110, 184, 140, 195, 90);
    if (inArea(x, y, 145, 184, 175, 195)) gui.holdButton(145, 184, 175, 195, 91);
    if (inArea(x, y, 180, 184, 236, 195)) gui.holdButton(180, 184, 236, 195, 92);
}

void CoreOptionsScreen::drag(Gui& gui, int x, int y) { click(gui, x, y); }

void CoreOptionsScreen::buttonReleased(Gui& gui, int button) {
    if (button == 90) step(gui, -1);
    if (button == 91) step(gui, 1);
    if (button == 92) step(gui, 0);
}

void CoreOptionsScreen::key(Gui& gui, GuiKey key, char, char) {
    CoreOptions* options = gui.host().coreOptions();
    const auto rows = options ? listRows(*options) : std::vector<ListRow>{};
    const int count = static_cast<int>(rows.size());
    if (count == 0) return;
    switch (key) {
    case GuiKey::Up: cursor_ = optionRowNear(rows, std::max(cursor_ - 1, 0), -1); break;
    case GuiKey::Down: cursor_ = optionRowNear(rows, std::min(cursor_ + 1, count - 1), 1); break;
    case GuiKey::PageUp:
        cursor_ = optionRowNear(rows, std::max(cursor_ - kOptionRows, 0), -1);
        break;
    case GuiKey::PageDown:
        cursor_ = optionRowNear(rows, std::min(cursor_ + kOptionRows, count - 1), 1);
        break;
    case GuiKey::Home: cursor_ = optionRowNear(rows, 0, 1); break;
    case GuiKey::End: cursor_ = optionRowNear(rows, count - 1, -1); break;
    case GuiKey::Left: step(gui, -1); break;
    case GuiKey::Right:
    case GuiKey::Enter: step(gui, 1); break;
    default: break;
    }
    // Keep the cursor in view, with its category's heading where there's room.
    if (cursor_ < view_) view_ = cursor_;
    if (cursor_ > 0 && cursor_ - 1 < view_ &&
        rows[static_cast<std::size_t>(cursor_ - 1)].option < 0) {
        view_ = cursor_ - 1;
    }
    if (cursor_ >= view_ + kOptionRows) view_ = cursor_ - kOptionRows + 1;
}

} // namespace retroz::gui
