#include "gui/screens/MovieScreen.h"

#include "gui/Gui.h"
#include "gui/screens/Screens.h"

#include <array>

namespace retroz::gui {
namespace {

enum Button { Play = 16, Record, Stop, Yes, No, Dump, InsertChapter, PreviousChapter, NextChapter };
constexpr std::array<std::string_view, 2> kTabs{"CONTROLS", "DUMPING"};
constexpr std::array kStarts{emu::MovieStart::Now, emu::MovieStart::Power, emu::MovieStart::Reset};
constexpr std::array<std::string_view, 3> kStartLabels{"NOW", "POWER", "RESET"};
constexpr std::array kStartX{8, 43, 89};
struct ChapterControl {
    int left, right, field, button;
    std::string_view label;
    config::Hotkey hotkey;
};
constexpr std::array kChapters{
    ChapterControl{7, 50, 57, InsertChapter, "INSERT", config::Hotkey::ChapterInsert},
    ChapterControl{85, 138, 145, PreviousChapter, "PREVIOUS", config::Hotkey::ChapterPrevious},
    ChapterControl{173, 203, 210, NextChapter, "NEXT", config::Hotkey::ChapterNext}};

} // namespace

void MovieScreen::draw(Gui& gui, Painter& p) {
    p.tabs(kTabs, tab_);
    if (confirmOverwrite_) {
        p.text(9, 26, "A MOVIE ALREADY EXISTS.");
        p.text(9, 51, "OVERWRITE IT?");
        p.button(17, 65, 59, 76, "YES", gui.pressedButton() == Yes);
        p.button(70, 65, 112, 76, "NO", gui.pressedButton() == No);
        return;
    }
    p.textYellow(8, 31, "SELECT MOVIE:");
    for (int slot = 0; slot < 10; ++slot) {
        const auto x = 8 + slot * 20;
        p.text(x + 12, 42, std::to_string(slot));
        p.radio(x, 39, slot_ == slot, "");
    }

    if (tab_ == 0) {
        p.textYellow(8, 56, "RECORD FROM:");
        for (std::size_t i = 0; i < kStarts.size(); ++i) {
            p.radio(kStartX[i], 64, start_ == kStarts[i], GuiText::label(kStartLabels[i]), 0);
        }
        p.button(7, 80, 49, 91, "PLAY", gui.pressedButton() == Play);
        p.button(55, 80, 97, 91, "RECORD", gui.pressedButton() == Record);
        p.button(103, 80, 145, 91, "STOP", gui.pressedButton() == Stop);
        p.textYellow(8, 100, "CHAPTERS:");
        for (const auto& control : kChapters) {
            p.button(control.left, 108, control.right, 119, GuiText::label(control.label),
                     gui.pressedButton() == control.button);
            const auto& binding = gui.settings().hotkeys[static_cast<std::size_t>(control.hotkey)];
            p.keyField(control.field, 109, binding.shortName());
        }
        p.checkbox(8, 163, counter_, "DISPLAY FRAME COUNTER", 0);
    } else {
        p.textYellow(8, 56, "DUMP FROM:");
        p.radio(8, 64, !dumpMovie_, "LIVE PLAY", 0);
        p.radio(83, 64, dumpMovie_, "MOVIE", 0);
        p.checkbox(8, 77, includeEffects_, "INCLUDE VIDEO FILTERS", 0);
        p.button(7, 96, 49, 107, "DUMP", gui.pressedButton() == Dump);
        p.button(55, 96, 97, 107, "STOP", gui.pressedButton() == Stop);
    }
    if (gui.host().dumpingVideo())
        p.textYellow(6, 192, "STATUS: DUMPING");
    else if (gui.host().movieMode() == emu::MovieMode::Recording) {
        p.textYellow(6, 192, "STATUS: RECORDING");
    } else if (gui.host().movieMode() == emu::MovieMode::Playing) {
        p.textYellow(6, 192, "STATUS: PLAYING");
    } else {
        p.textYellow(6, 192, "STATUS: INACTIVE");
    }
}

void MovieScreen::click(Gui& gui, int x, int y) {
    using widgets::hitsCheckbox;
    using widgets::hitsRadio;
    const auto button = [&](int left, int top, int right, int bottom, int id) {
        if (widgets::inArea(x, y, left, top, right, bottom)) {
            gui.holdButton(left, top, right, bottom, id);
        }
    };
    if (confirmOverwrite_) {
        button(17, 65, 59, 76, Yes);
        button(70, 65, 112, 76, No);
        return;
    }
    if (y >= 11 && y <= 21 && x >= 0 && x <= 109) tab_ = x < 58 ? 0 : 1;
    for (int slot = 0; slot < 10; ++slot) {
        if (hitsRadio(x, y, 8 + slot * 20, 39)) slot_ = slot;
    }
    if (tab_ == 0) {
        for (std::size_t i = 0; i < kStarts.size(); ++i) {
            if (hitsRadio(x, y, kStartX[i], 64)) start_ = kStarts[i];
        }
        if (hitsCheckbox(x, y, 8, 163)) {
            counter_ = !counter_;
            gui.host().movieCounter(counter_);
        }
        button(7, 80, 49, 91, Play);
        button(55, 80, 97, 91, Record);
        button(103, 80, 145, 91, Stop);
        for (const auto& control : kChapters) {
            if (widgets::inArea(x, y, control.field, 109, control.field + 26, 119)) {
                gui.promptBinding({"ENTER THE KEY", "OR BUTTON TO USE", "(ESC TO CLEAR)"},
                                  [key = control.hotkey](Gui& g, std::optional<input::Binding> b) {
                                      g.settings().hotkeys[static_cast<std::size_t>(key)] =
                                          b.value_or(input::Binding{});
                                  });
                return;
            }
            button(control.left, 108, control.right, 119, control.button);
        }
    } else {
        if (hitsRadio(x, y, 8, 64)) dumpMovie_ = false;
        if (hitsRadio(x, y, 83, 64)) dumpMovie_ = true;
        if (hitsCheckbox(x, y, 8, 77)) includeEffects_ = !includeEffects_;
        button(7, 96, 49, 107, Dump);
        button(55, 96, 97, 107, Stop);
    }
}

void MovieScreen::buttonReleased(Gui& gui, int button) {
    auto& host = gui.host();
    if (button >= InsertChapter && button <= NextChapter) {
        const auto action = static_cast<emu::MovieChapter>(button - InsertChapter);
        gui.showMessage(host.movieChapter(action));
        return;
    }
    if (button == No) {
        confirmOverwrite_ = false;
        return;
    }
    if (button == Record && host.movieMode() == emu::MovieMode::Inactive &&
        host.movieExists(slot_)) {
        confirmOverwrite_ = true;
        return;
    }
    MovieAction action;
    switch (button) {
    case Play: action = MovieAction::Play; break;
    case Yes:
    case Record: action = MovieAction::Record; break;
    case Stop: action = MovieAction::Stop; break;
    case Dump: action = dumpMovie_ ? MovieAction::DumpMovie : MovieAction::DumpLive; break;
    default: return;
    }
    confirmOverwrite_ = false;
    if (host.movieAction(action, slot_, start_, includeEffects_) && action != MovieAction::Stop) {
        host.resumeGame();
    }
}

void MovieScreen::key(Gui& gui, GuiKey key, char, char upper) {
    if (confirmOverwrite_) {
        if (upper == 'Y') buttonReleased(gui, Yes);
        if (upper == 'N' || key == GuiKey::Escape) buttonReleased(gui, No);
        return;
    }
    if (key == GuiKey::Tab) tab_ = 1 - tab_;
    if (upper >= '0' && upper <= '9') slot_ = upper - '0';
    if (tab_ == 0) {
        if (upper == 'N') start_ = emu::MovieStart::Now;
        if (upper == 'P') start_ = emu::MovieStart::Power;
        if (upper == 'R') start_ = emu::MovieStart::Reset;
        if (upper == 'D') {
            counter_ = !counter_;
            gui.host().movieCounter(counter_);
        }
    } else {
        if (upper == 'L') dumpMovie_ = false;
        if (upper == 'M') dumpMovie_ = true;
        if (upper == 'I') includeEffects_ = !includeEffects_;
    }
    if (key == GuiKey::Enter) buttonReleased(gui, tab_ == 0 ? Play : Dump);
}

} // namespace retroz::gui
