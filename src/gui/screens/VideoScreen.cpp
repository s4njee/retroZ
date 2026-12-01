// VIDEO CONFIG (window 5): DisplayGUIVideo and DisplayGUIVideoClick, with retroZ's mode list
// in place of ZSNES's resolutions, and retroZ's CORE OPTIONS window in the same style.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/Gui.h"
#include "gui/screens/ConfigScreens.h"
#include "gui/screens/FileList.h"
#include "gui/screens/Screens.h"
#include "libretro/CoreOptions.h"

#include <algorithm>
#include <array>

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

void selectFilter(config::Settings::Video& video, Filter filter) {
    video.effects.filter = filter;
    if (filter != Filter::None) {
        video.effects.scanlines = Scanlines::None;
    }
    if (filter == Filter::Ntsc) video.bilinear = false;
}

void selectScanlines(config::Settings::Video& video, Scanlines strength) {
    video.effects.scanlines = strength;
    if (strength != Scanlines::None) video.effects.filter = Filter::None;
}

void toggleInterpolation(config::Settings::Video& video) {
    video.bilinear = !video.bilinear;
    if (video.bilinear && video.effects.filter == Filter::Ntsc) {
        video.effects.filter = Filter::None;
    }
}

} // namespace

void VideoScreen::opened(Gui& gui) {
    // GUITryMenuItem: the cursor starts on the current mode.
    const auto current = std::ranges::find(kModeOrder, gui.settings().video.mode);
    cursor_ = static_cast<int>(current - kModeOrder.begin());
    view_ = kModeCount > kModeRows ? std::min(cursor_, kModeCount - kModeRows) : 0;
}

void VideoScreen::draw(Gui& gui, WindowPainter& p) {
    const auto& v = gui.settings().video;
    static constexpr std::array<std::string_view, 2> kTabs{"MODES", "FILTERS"};
    p.tabs(kTabs, tab_);
    const std::uint8_t base = p.front() ? 217 : 211;

    if (tab_ == 0) {
        p.button(128, 30, 164, 41, "SET", gui.pressedButton() == 4, base);
        p.textYellow(130, 50, "LEGEND:");
        p.text(130, 58, "D = ALLOW FILTERS");
        p.text(130, 66, "S = STRETCH");
        p.text(130, 74, "R = KEEP RATIO");
        p.text(130, 82, "W = WINDOWED");
        p.text(130, 90, "F = FULLSCREEN");

        p.sunkenBox(5, 26, 115, 189, 167, false);
        p.scrollBar(117, 26, view_, kModeCount, kModeRows, 164);
        p.listHighlight(5, 115, (cursor_ - view_) * 8 + 28, 7, 224);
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
        p.radio(128 + 30 * static_cast<int>(i), 68, f == kHqModes[i], kHqLabels[i], -1, hq);
    }
    p.textYellow(13, 80, "SCANLINES:");
    constexpr std::array<std::string_view, 4> kLineLabels{"NONE", "25%", "50%", "FULL"};
    for (std::size_t i = 0; i < kScanlines.size(); ++i) {
        p.radio(18 + 50 * static_cast<int>(i), 87, v.effects.scanlines == kScanlines[i],
                kLineLabels[i], -1);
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
}

void VideoScreen::click(Gui& gui, int x, int y) {
    auto& v = gui.settings().video;
    // GUIPTabClick 0,39 and 40,91.
    if (inArea(x, y, 1, 11, 38, 22)) tab_ = 0;
    if (inArea(x, y, 41, 11, 90, 22)) tab_ = 1;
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
    if (hitsCheckbox(x, y, 18, 115)) v.effects.grayscale = !v.effects.grayscale;
    if (hitsCheckbox(x, y, 18, 145)) v.vsync = !v.vsync;
    if (v.vsync && hitsCheckbox(x, y, 128, 145)) v.adaptiveSync = !v.adaptiveSync;
    if (hitsCheckbox(x, y, 18, 175)) v.keep43 = !v.keep43;
    if (hitsCheckbox(x, y, 128, 175)) v.integerScale = !v.integerScale;
    gui.host().settingsChanged();
}

void VideoScreen::drag(Gui& gui, int x, int y) { click(gui, x, y); }

void VideoScreen::buttonReleased(Gui& gui, int button) {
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
        tab_ ^= 1;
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
    case 'G': v.effects.grayscale = !v.effects.grayscale; break;
    default: return;
    }
    gui.host().settingsChanged();
}

// --- CORE OPTIONS (retroZ) --------------------------------------------------------------------

namespace {

constexpr int kOptionRows = 17;

// One row: the description, then the value right-aligned.
std::string optionRow(const CoreOptions::Option& o) {
    std::string name = toGuiText(o.description.empty() ? o.key : o.description);
    std::string value = toGuiText(o.value);
    if (value.size() > 12) value = value.substr(0, 12);
    const std::size_t room = 35 - value.size();
    if (name.size() > room - 1) name = name.substr(0, room - 1);
    name.resize(room, ' ');
    return name + value;
}

} // namespace

void CoreOptionsScreen::draw(Gui& gui, WindowPainter& p) {
    CoreOptions* options = gui.host().coreOptions();
    const int count = options ? static_cast<int>(options->all().size()) : 0;
    cursor_ = std::clamp(cursor_, 0, std::max(count - 1, 0));

    p.textYellow(6, 16,
                 count > 0 ? std::string("CORE: ") + toGuiText(gui.host().coreName())
                           : std::string("LOAD A GAME TO SEE ITS CORE'S OPTIONS."));
    p.sunkenBox(5, 26, 218, 26 + kOptionRows * 8 + 2, 167, false);
    p.scrollBar(220, 26, view_, count, kOptionRows, kOptionRows * 8 + 3 + 16);
    if (count > 0) {
        p.listHighlight(5, 218, (cursor_ - view_) * 8 + 28, 7, 224);
        for (int row = 0; row < kOptionRows; ++row) {
            const int i = view_ + row;
            if (i >= count) break;
            p.textGreen(8, 30 + 8 * row, optionRow(options->all()[static_cast<std::size_t>(i)]));
        }
        const auto& o = options->all()[static_cast<std::size_t>(cursor_)];
        std::string info = toGuiText(o.info.empty() ? o.description : o.info);
        p.text(6, 170, info.substr(0, 39));
        if (info.size() > 39) p.text(6, 178, info.substr(39, 39));
    }
    const std::uint8_t base = p.front() ? 217 : 211;
    p.button(110, 184, 140, 195, "<", gui.pressedButton() == 90, base);
    p.button(145, 184, 175, 195, ">", gui.pressedButton() == 91, base);
    p.button(180, 184, 236, 195, "DEFAULT", gui.pressedButton() == 92, base);
}

void CoreOptionsScreen::step(Gui& gui, int direction) const {
    CoreOptions* options = gui.host().coreOptions();
    if (!options || cursor_ >= static_cast<int>(options->all().size())) return;
    const auto& o = options->all()[static_cast<std::size_t>(cursor_)];
    if (o.values.empty()) return;
    const auto it = std::ranges::find(o.values, o.value);
    const auto n = static_cast<std::ptrdiff_t>(o.values.size());
    const std::ptrdiff_t i = it == o.values.end() ? 0 : it - o.values.begin();
    const std::string value =
        direction == 0 ? o.defaultValue
                       : o.values[static_cast<std::size_t>(((i + direction) % n + n) % n)];
    gui.host().setCoreOption(o.key, value);
}

void CoreOptionsScreen::click(Gui& gui, int x, int y) {
    CoreOptions* options = gui.host().coreOptions();
    const int count = options ? static_cast<int>(options->all().size()) : 0;
    if (count > 0 && inArea(x, y, 5, 27, 218, 26 + kOptionRows * 8)) {
        const int index = (y - 27) / 8 + view_;
        if (index <= count - 1) {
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
    const int count = options ? static_cast<int>(options->all().size()) : 0;
    if (count == 0) return;
    switch (key) {
    case GuiKey::Up: cursor_ = std::max(cursor_ - 1, 0); break;
    case GuiKey::Down: cursor_ = std::min(cursor_ + 1, count - 1); break;
    case GuiKey::PageUp: cursor_ = std::max(cursor_ - kOptionRows, 0); break;
    case GuiKey::PageDown: cursor_ = std::min(cursor_ + kOptionRows, count - 1); break;
    case GuiKey::Home: cursor_ = 0; break;
    case GuiKey::End: cursor_ = count - 1; break;
    case GuiKey::Left: step(gui, -1); break;
    case GuiKey::Right:
    case GuiKey::Enter: step(gui, 1); break;
    default: break;
    }
    if (cursor_ < view_) view_ = cursor_;
    if (cursor_ >= view_ + kOptionRows) view_ = cursor_ - kOptionRows + 1;
}

} // namespace retroz::gui
