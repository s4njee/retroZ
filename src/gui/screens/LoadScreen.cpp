// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/LoadScreen.h"

#include "gui/Gui.h"
#include "gui/screens/Screens.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <random>

namespace fs = std::filesystem;

namespace retroz::gui {
namespace {

using widgets::hitsCheckbox;
using widgets::hitsRadio;
using widgets::inArea;

constexpr int kVisibleRows = 15; // visible list rows
constexpr int kListTop = 27;     // first row of the lists
constexpr int kRowHeight = 7;    // pixels per row

// Sniffing reads up to 66 KB of a file, so the list only sniffs the generic extensions dumps
// often have; with any other name, a folder of large non-ROM files would stall the window.
// Loading a file by name still sniffs whatever it is.
bool isGameFile(const fs::path& path) {
    const auto ext = file::extensionLower(path);
    if (ext == "zip" || systems::forExtension(ext)) return true;
    return (ext == "bin" || ext == "rom") && !systems::sniffFileExtension(path).empty();
}

std::string withSlash(const fs::path& dir) {
    std::string s = platform::pathToUtf8(dir);
    const char sep = static_cast<char>(fs::path::preferred_separator);
    if (s.empty() || (s.back() != '/' && s.back() != sep)) s += sep;
    return s;
}

std::size_t at(int i) { return static_cast<std::size_t>(i); }

} // namespace

void LoadScreen::opened(Gui& gui) {
    // GUITryMenuItem's GetLoadData: always reread, starting in the file list.
    dirPane_ = false;
    refresh(gui);
}

void LoadScreen::refresh(Gui& gui) {
    auto& load = gui.settings().load;
    fs::path dir = platform::pathFromUtf8(load.dir);
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) {
        dir = platform::homeDir();
        if (dir.empty()) dir = fs::current_path(ec);
    }
    dir = fs::absolute(dir, ec).lexically_normal();
    if (dir.has_relative_path() && !dir.has_filename()) dir = dir.parent_path(); // drop the slash
    load.dir = platform::pathToUtf8(dir);

    ListOptions options;
    options.showAllExtensions = load.showAllExtensions;
    options.headerNames = load.nameType == 1;
    options.isGame = isGameFile;
    options.volumes = gui.host().volumeRoots();
    const auto start = std::chrono::steady_clock::now();
    list_ = listDirectory(dir, options);
    log::debug("Listed {} files and {} directories in {} ({:.1f} ms)", list_.names.size(),
               list_.dirs.size(), load.dir,
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                   .count());
    view_ = cursor_ = dirView_ = dirCursor_ = 0;
}

// --- Drawing ----------------------------------------------------------------------------------

void LoadScreen::draw(Gui& gui, WindowPainter& p) {
    const auto& load = gui.settings().load;
    if (!gui.holding()) arrowHeld_ = 0;

    p.text(21, 166, "LONG FILENAME");
    p.text(21, 174, "SNES HEADER NAME");
    p.text(6, 16, "FILENAME");
    p.text(161, 16, "DIRECTORY");
    p.text(146, 172, "FORCE");

    // The current directory, its last 39 characters if longer.
    std::string path = toGuiText(withSlash(list_.dir));
    if (path.size() >= 39) path = path.substr(path.size() - 39);
    p.text(6, 138, path);

    // The highlighted entry's full name under the lists.
    {
        const std::uint8_t color = p.front() ? 202 : 196;
        std::string name;
        if (dirPane_) {
            if (dirCursor_ >= 0 && dirCursor_ < static_cast<int>(list_.dirs.size())) {
                name = list_.dirs[at(dirCursor_)].label;
            }
        } else if (cursor_ >= 0 && cursor_ < static_cast<int>(list_.shown.size())) {
            name = list_.shown[at(cursor_)];
        }
        name = toGuiText(name);
        p.textColor(6, 158, name, color, 39);
        p.textColor(5, 157, name, static_cast<std::uint8_t>(color + 15), 39);
    }

    p.button(186, 165, 228, 176, "LOAD", gui.pressedButton() == 1, p.front() ? 217 : 111);

    // The three boxes.
    p.sunkenBox(5, 25, 144, 134, 167, false);
    p.sunkenBox(160, 25, 228, 134, 167, false);
    p.sunkenBox(5, 145, 228, 152, 167);

    // The cursor bar.
    if (dirPane_) {
        p.listHighlight(160, 228, (dirCursor_ - dirView_) * kRowHeight + kListTop, 7, 224);
    } else {
        p.listHighlight(5, 144, (cursor_ - view_) * kRowHeight + kListTop, 7, 224);
    }

    // The typed text, with a blinking cursor.
    std::string typed = toGuiText(typed_);
    if ((gui.flash() & 8) == 0) typed += '_';
    p.textColor(8, 148, typed, 223);

    if (list_.names.empty()) dirPane_ = true;

    const std::uint8_t green = p.front() ? 221 : 222;
    for (int row = 0; row < kVisibleRows; ++row) {
        const int i = view_ + row;
        if (i < 0 || i >= static_cast<int>(list_.shown.size())) break;
        const std::string name = toGuiText(list_.shown[at(i)]);
        p.textColor(8, 29 + row * kRowHeight, name, 223, 23);
        p.textColor(7, 28 + row * kRowHeight, name, green, 23);
    }
    for (int row = 0; row < kVisibleRows; ++row) {
        const int i = dirView_ + row;
        if (i < 0 || i >= static_cast<int>(list_.dirs.size())) break;
        const std::string name = toGuiText(list_.dirs[at(i)].label);
        p.textColor(164, 29 + row * kRowHeight, name, 223, 11);
        p.textColor(163, 28 + row * kRowHeight, name, green, 11);
    }
    p.textColor(7, 147, typed, green);

    p.radio(9, 163, load.nameType == 0, "", -1);
    p.radio(9, 171, load.nameType == 1, "", -1);
    p.checkbox(10, 187, load.showAllExtensions, "SHOW ALL EXTENSIONS");
    // ZSNES's FORCE switches; retroZ hands them to the SNES core as region and mapping
    // options where it has them.
    p.checkbox(144, 177, load.forceTiming == 1, "NTSC");
    p.checkbox(144, 187, load.forceTiming == 2, "PAL");
    p.checkbox(184, 177, load.forceMapping == 1, "LOROM");
    p.checkbox(184, 187, load.forceMapping == 2, "HIROM");

    fileBar_ = p.scrollBar(146, 25, view_, static_cast<int>(list_.names.size()), kVisibleRows, 110,
                           arrowHeld_ == 1, arrowHeld_ == 2);
    dirBar_ = p.scrollBar(230, 25, dirView_, static_cast<int>(list_.dirs.size()), kVisibleRows, 110,
                          arrowHeld_ == 3, arrowHeld_ == 4);
}

// --- Mouse ------------------------------------------------------------------------------------

void LoadScreen::scrollTimers(Gui& gui) {
    unsigned& t1 = gui.scrollTimer1();
    unsigned& t2 = gui.scrollTimer2();
    t1 = 1;
    if (t2 >= 4) ++t1;
    if (t2 != 0) {
        ++t1;
        --t2;
    }
}

void LoadScreen::scrollUp(Gui& gui, Pane pane) {
    if (gui.scrollTimer1() != 0) return;
    if (pane.cursor != 0) {
        --pane.cursor;
        if (pane.view != 0) --pane.view;
    }
    scrollTimers(gui);
}

void LoadScreen::scrollDown(Gui& gui, Pane pane) {
    if (gui.scrollTimer1() != 0) return;
    if (pane.entries - 1 <= pane.cursor) {
        scrollTimers(gui);
        return;
    }
    ++pane.cursor;
    if (pane.entries <= kVisibleRows) return; // ZSNES skips the timer update here
    ++pane.view;
    if (pane.entries - kVisibleRows <= pane.view) pane.view = pane.entries - kVisibleRows;
    scrollTimers(gui);
}

bool LoadScreen::slideBarPress(Gui& gui, int x, int y, int barX, Pane pane,
                               const WindowPainter::ScrollMetrics& m) {
    // GUISlidebarImpl barX,33,barX+7,126.
    const int x2 = barX + 7;
    thumbDrag_ = false;
    if (inArea(x, y, barX, 33, x2, 126)) {
        const int rel = y - 33;
        if (m.startY > rel) { // above the thumb: a page up
            pane.view -= kVisibleRows;
            pane.cursor -= kVisibleRows;
            if (pane.view < 0) pane.view = pane.cursor = 0;
            return true;
        }
        if (m.endY < rel) { // below: a page down
            pane.view += kVisibleRows;
            pane.cursor += kVisibleRows;
            if (pane.cursor >= pane.entries - 1) {
                pane.cursor = pane.entries - 1;
                pane.view = pane.entries - kVisibleRows;
            }
            if (pane.entries >= kVisibleRows && pane.view >= pane.entries - kVisibleRows) {
                pane.view = pane.entries - kVisibleRows;
            }
            return true;
        }
        // On the thumb: drag it.
        lastY_ = y;
        thumbDrag_ = true;
        lastBelow_ = m.below;
        lastCursor_ = pane.cursor;
        lastView_ = pane.view;
        gui.holdBox(barX, 33, x2, 126);
        return true;
    }
    if (inArea(x, y, barX, 26, x2, 32)) {
        gui.holdBox(barX, 26, x2, 32);
        return true;
    }
    if (inArea(x, y, barX, 127, x2, 133)) {
        gui.holdBox(barX, 127, x2, 133);
        return true;
    }
    return false;
}

bool LoadScreen::slideBarDrag(Gui& gui, int x, int y, int barX, Pane pane, bool dirPane,
                              int holdBase) {
    // GUISlidebarPostImpl barX,33,barX+7,126.
    if (pane.entries == 0) return false;
    const int x2 = barX + 7;
    if (thumbDrag_) {
        if (!inArea(x, y, barX, 33, x2, 126)) return false;
        dirPane_ = dirPane;
        if (lastBelow_ <= 0) return true;
        const long d = static_cast<long>(pane.entries - kVisibleRows) * (y - lastY_) / lastBelow_;
        pane.view = lastView_ + static_cast<int>(d);
        pane.cursor = lastCursor_ + static_cast<int>(d);
        pane.view = std::max(pane.view, 0);
        pane.cursor = std::max(pane.cursor, 0);
        if (pane.cursor >= pane.entries - 1) pane.cursor = pane.entries - 1;
        if (pane.entries >= kVisibleRows && pane.view >= pane.entries - kVisibleRows) {
            pane.view = pane.entries - kVisibleRows;
        }
        return true;
    }
    if (inArea(x, y, barX, 26, x2, 32)) {
        dirPane_ = dirPane;
        arrowHeld_ = holdBase;
        scrollUp(gui, pane);
        return true;
    }
    if (inArea(x, y, barX, 127, x2, 133)) {
        dirPane_ = dirPane;
        arrowHeld_ = holdBase + 1;
        scrollDown(gui, pane);
        return true;
    }
    return false;
}

bool LoadScreen::listDrag(Gui& gui, int x, int y, int x1, int x2, Pane pane) {
    // GUIPostWinBoxMove x1,26,x2,132: dragging past the top or bottom edge scrolls.
    if (x < x1 || x > x2) return false;
    if (y == kListTop - 1) {
        pane.cursor = pane.view;
        scrollUp(gui, pane);
        return true;
    }
    if (y == kListTop + kVisibleRows * kRowHeight) {
        if (pane.entries > kVisibleRows) pane.cursor = pane.view + kVisibleRows - 1;
        scrollDown(gui, pane);
        return true;
    }
    return false;
}

bool LoadScreen::listPress(Gui& gui, int x, int y, int x1, int x2, Pane pane, bool dirPane) {
    // GUIWinControl x1,27,x2,131 (7 pixels per entry, double click within 30 ticks).
    if (!inArea(x, y, x1, kListTop, x2, kListTop - 1 + kVisibleRows * kRowHeight) ||
        pane.entries == 0) {
        return false;
    }
    dirPane_ = dirPane;
    const int index = (y - kListTop) / kRowHeight + pane.view;
    if (index <= pane.entries - 1) pane.cursor = index;
    if (!gui.holding()) {
        if (gui.doubleClickTicks() != 0 && lastClickDirPane_ == dirPane &&
            lastClickEntry_ == index) {
            gui.doubleClickTicks() = 0;
            chooseEntry(gui);
            return true;
        }
        gui.doubleClickTicks() = 30;
        lastClickDirPane_ = dirPane;
        lastClickEntry_ = index;
    }
    gui.holdBox(x1, kListTop - 1, x2, kListTop + kVisibleRows * kRowHeight);
    return true;
}

void LoadScreen::click(Gui& gui, int x, int y) {
    if (slideBarPress(gui, x, y, 146, files(), fileBar_)) return;
    if (slideBarPress(gui, x, y, 230, dirs(), dirBar_)) return;
    gui.scrollTimer1() = 0;
    gui.scrollTimer2() = 6;

    auto& load = gui.settings().load;
    if (hitsCheckbox(x, y, 10, 187)) {
        load.showAllExtensions = !load.showAllExtensions;
        dirPane_ = false;
        refresh(gui);
        return;
    }
    if (listPress(gui, x, y, 5, 144, files(), false)) return;
    if (listPress(gui, x, y, 160, 228, dirs(), true)) return;
    if (inArea(x, y, 186, 165, 228, 176)) gui.holdButton(186, 165, 228, 176, 1);
    if (hitsRadio(x, y, 9, 163)) {
        load.nameType = 0;
        refresh(gui);
    }
    if (hitsRadio(x, y, 9, 171)) {
        load.nameType = 1;
        refresh(gui);
    }
    if (hitsCheckbox(x, y, 144, 177)) return widgets::toggleValue(load.forceTiming, 1);
    if (hitsCheckbox(x, y, 144, 187)) return widgets::toggleValue(load.forceTiming, 2);
    if (hitsCheckbox(x, y, 184, 177)) return widgets::toggleValue(load.forceMapping, 1);
    if (hitsCheckbox(x, y, 184, 187)) return widgets::toggleValue(load.forceMapping, 2);
}

void LoadScreen::drag(Gui& gui, int x, int y) {
    // DisplayGUIConfirmClick2, which falls through into the press handler.
    if (list_.names.size() > 1) {
        if (slideBarDrag(gui, x, y, 146, files(), false, 1)) return;
        if (listDrag(gui, x, y, 5, 144, files())) return;
    }
    if (list_.dirs.size() > 1) {
        if (slideBarDrag(gui, x, y, 230, dirs(), true, 3)) return;
        if (listDrag(gui, x, y, 160, 228, dirs())) return;
    }
    click(gui, x, y);
}

void LoadScreen::buttonReleased(Gui& gui, int id) {
    if (id == 1) chooseEntry(gui);
}

// --- Loading ----------------------------------------------------------------------------------

void LoadScreen::changeDir(Gui& gui, const fs::path& dir) {
    gui.settings().load.dir = platform::pathToUtf8(dir);
    refresh(gui);
}

void LoadScreen::loadFile(Gui& gui, std::size_t index) {
    const std::string name = list_.names[index];
    const std::string dir = platform::pathToUtf8(list_.dir);
    const std::string shown = list_.shown[index].substr(0, 27);
    if (!gui.host().loadGame(platform::pathFromUtf8(dir) / platform::pathFromUtf8(name))) return;
    auto& recent = gui.settings().recent;
    if (!recent.freeze) {
        // Update or add the recent-games entry, then move it to the top.
        std::size_t slot = recent.games.size() - 1;
        const auto it = std::ranges::find_if(recent.games, [&](const config::RecentGame& g) {
            return g.file == name && g.dir == dir;
        });
        if (it != recent.games.end()) {
            it->name = shown;
            slot = static_cast<std::size_t>(it - recent.games.begin());
        } else {
            recent.games.back() = {shown, dir, name};
        }
        std::rotate(recent.games.begin(), recent.games.begin() + static_cast<long>(slot),
                    recent.games.begin() + static_cast<long>(slot) + 1);
    }
    gui.closeWindow(WindowId::Load);
}

void LoadScreen::chooseEntry(Gui& gui) {
    if (dirPane_) {
        if (dirCursor_ >= 0 && dirCursor_ < static_cast<int>(list_.dirs.size())) {
            changeDir(gui, list_.dirs[at(dirCursor_)].target);
        }
    } else if (cursor_ >= 0 && cursor_ < static_cast<int>(list_.names.size())) {
        loadFile(gui, at(cursor_));
    }
}

void LoadScreen::enterTyped(Gui& gui) {
    std::string text = std::exchange(typed_, {});
    if (!text.empty()) {
        if (text.size() > 1 && (text.back() == '/' || text.back() == '\\')) text.pop_back();
        fs::path p = platform::pathFromUtf8(text);
        if (p.is_relative()) p = list_.dir / p;
        std::error_code ec;
        const fs::path real = fs::canonical(p, ec);
        if (!ec) {
            if (fs::is_directory(real, ec)) {
                changeDir(gui, real);
            } else {
                // A typed file name loads directly, without touching the recent list.
                gui.host().loadGame(real);
            }
            return;
        }
    }
    chooseEntry(gui);
}

// --- Keys -------------------------------------------------------------------------------------

bool LoadScreen::navigate(GuiKey key) {
    Pane p = dirPane_ ? dirs() : files();
    switch (key) {
    case GuiKey::Left:
    case GuiKey::Right:
        if (list_.names.empty() || list_.dirs.empty()) return false;
        typed_.clear();
        dirPane_ = !dirPane_;
        return true;
    case GuiKey::Home:
        typed_.clear();
        p.cursor = p.view = 0;
        return true;
    case GuiKey::End:
        typed_.clear();
        p.cursor = p.entries - 1;
        p.view = std::max(p.entries - kVisibleRows, 0);
        return true;
    case GuiKey::Up:
        typed_.clear();
        if (p.cursor != 0) {
            if (p.view == p.cursor) --p.view;
            --p.cursor;
        }
        return true;
    case GuiKey::Down:
        typed_.clear();
        if (p.cursor + 1 != p.entries) {
            ++p.cursor;
            if (p.cursor - kVisibleRows == p.view) ++p.view;
        }
        return true;
    case GuiKey::PageUp:
        typed_.clear();
        p.view = std::max(p.view - kVisibleRows, 0);
        p.cursor = std::max(p.cursor - kVisibleRows, 0);
        return true;
    case GuiKey::PageDown:
        typed_.clear();
        p.view += kVisibleRows;
        p.cursor += kVisibleRows;
        if (p.cursor >= p.entries - 1) p.cursor = p.entries - 1;
        if (p.view >= p.entries - kVisibleRows) p.view = std::max(p.entries - kVisibleRows, 0);
        return true;
    default: return false;
    }
}

void LoadScreen::jump() {
    // GUILoadKeysJumpTo. In the directory list, ".." and the drives don't take part.
    std::vector<std::string> labels;
    const std::vector<std::string>* base = &list_.shown;
    int skipped = 0;
    if (dirPane_) {
        const bool hasParent = !list_.dirs.empty() && list_.dirs.front().label == "..";
        const auto volumes = static_cast<int>(std::ranges::count_if(
            list_.dirs, [](const DirEntry& d) { return d.label.starts_with('['); }));
        const int first = hasParent ? 1 : 0;
        for (int i = first; i < static_cast<int>(list_.dirs.size()) - volumes; ++i) {
            labels.push_back(list_.dirs[at(i)].label);
        }
        base = &labels;
        skipped = first;
    }
    const int entries = static_cast<int>(base->size());
    std::optional<int> offset;
    if (typed_ == " ") {
        // Exactly a space picks a game at random.
        static std::minstd_rand rng(std::random_device{}());
        if (entries > 0) offset = static_cast<int>(rng() % static_cast<unsigned>(entries));
    } else {
        offset = jumpTo(*base, typed_);
    }
    if (!offset) return;
    Pane p = dirPane_ ? dirs() : files();
    const int target = *offset + skipped;
    p.view = centeredView(target, p.entries, kVisibleRows);
    p.cursor = target;
}

void LoadScreen::key(Gui& gui, GuiKey key, char character, char) {
    if (key == GuiKey::Enter) {
        enterTyped(gui);
        return;
    }
    if (navigate(key)) return;
    if (key == GuiKey::Backspace) {
        if (!typed_.empty()) {
            gui.resetFlash();
            typed_.pop_back();
        }
        return;
    }
    if (key == GuiKey::Character && typed_.size() < 36) {
        gui.resetFlash();
        typed_ += character;
        jump();
    }
}

} // namespace retroz::gui
