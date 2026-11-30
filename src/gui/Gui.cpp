// The ZSNES GUI controller. Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ.
// GPL-2.0-only (see assets/zsnes/PROVENANCE.md).
#include "gui/Gui.h"

#include "gui/Background.h"
#include "util/Log.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <utility>

namespace retroz::gui {
namespace {

// GUIwinposxo, GUIwinposyo, GUIwinsizex, GUIwinsizey (index 0 unused).
constexpr std::array<int, 22> kPosX{0,  6,  65, 33, 42, 5, 34, 6,  64, 8,  5,
                                    33, 56, 64, 56, 5,  3, 28, 48, 6,  28, 53};
constexpr std::array<int, 22> kPosY{0,  20, 70, 20, 20, 20, 20, 20, 30, 30, 20,
                                    20, 60, 30, 60, 20, 20, 60, 60, 20, 30, 20};
constexpr std::array<int, 22> kSizeX{0,   244, 126, 205, 180, 245, 188, 244, 128, 240, 245,
                                     190, 144, 128, 144, 246, 250, 200, 160, 244, 200, 150};
constexpr std::array<int, 22> kSizeY{0,   190, 68, 192, 190, 190, 188, 191, 40,  170, 150,
                                     190, 42,  40, 42,  190, 190, 120, 100, 190, 168, 180};

std::size_t index(WindowId id) { return static_cast<std::size_t>(id); }

bool isChristmas() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    return local.tm_mon == 11 && local.tm_mday == 25;
}

} // namespace

WindowGeometry defaultWindowGeometry(WindowId id) {
    const auto i = index(id);
    return {kPosX[i], kPosY[i], kSizeX[i], kSizeY[i]};
}

Gui::Gui(GuiHost& host, GuiOptions options) : host_(host) {
    frame_.width = kGuiWidth;
    frame_.height = kGuiHeight;
    frame_.pixels.assign(static_cast<std::size_t>(kGuiWidth) * kGuiHeight, 0xFF000000u);
    for (std::size_t i = 1; i < windowPos_.size(); ++i) windowPos_[i] = {kPosX[i], kPosY[i]};
    setOptions(options);
    buildBackground(background_, nullptr);
}

void Gui::setOptions(const GuiOptions& options) {
    options_ = options;
    palette_ = toXrgb8888(buildPalette565(options_.colors));
}

void Gui::open(const video::Frame* game, bool gameLoaded) {
    gameLoaded_ = gameLoaded;
    menuBar_.setGameLoaded(gameLoaded);
    buildBackground(background_, game);
    if (isChristmas()) snow_.setChristmas(true); // OkaySC stays set, as in ZSNES

    messageTicks_ = 0;
    hold_ = 0;
    pressedButtonId_ = 0;
    windowButtonPressed_ = 0;
    mouseDown_ = false;
    clickHandled_ = false;

    if (!windowOrder_.empty() || options_.escToMenu == 2) {
        menu_ = MenuId::None;
    } else if (options_.escToMenu == 1) {
        menu_ = MenuId::Game;
        row_ = 0;
    }
}

void Gui::showMessage(std::string_view text, unsigned ticks) {
    message_ = toGuiText(text);
    messageTicks_ = ticks;
}

void Gui::notAvailable(std::string_view what) {
    showMessage(std::string(what) + " ISN'T AVAILABLE YET.");
}

// --- Mouse ------------------------------------------------------------------------------------

void Gui::mouseMoved(int x, int y) {
    x = std::clamp(x, 0, 255);
    y = std::clamp(y, 0, 223);
    const bool moved = x != mouseX_ || y != mouseY_;
    mouseX_ = x;
    mouseY_ = y;
    processMouse(moved);
}

void Gui::mouseButton(bool down) {
    mouseDown_ = down;
    processMouse(false);
}

void Gui::processMouse(bool moved) {
    // Hovering over an open drop-down selects the row under the pointer.
    if (moved) {
        onMenuItem_ = 0;
        if (menu_ != MenuId::None) {
            const MenuDef& m = menuBar_.menu(menu_);
            if (mouseX_ > m.left() && mouseX_ < m.right() && mouseY_ > 18 && mouseY_ < m.bottom()) {
                const int r = (mouseY_ - 18) / 10;
                onMenuItem_ = 2;
                if (m.rowFlags[static_cast<std::size_t>(r)] != 0) {
                    row_ = r;
                    onMenuItem_ = 1;
                }
            }
        }
    }

    if (!mouseDown_) {
        // Button released.
        clickHandled_ = false;
        hold_ = 0;
        const bool inButtonRow = mouseY_ >= 3 && mouseY_ <= 13;
        if (windowButtonPressed_ == 1) {
            windowButtonPressed_ = 0;
            const int bottom = options_.buttons == WindowButtons::Sdl ? 13 : 7;
            if (mouseY_ >= 3 && mouseY_ <= bottom && mouseX_ >= 233 && mouseX_ <= 242) {
                host_.toggleFullscreen();
            }
            return;
        }
        if (windowButtonPressed_ == 2) {
            windowButtonPressed_ = 0;
            if (inButtonRow && mouseX_ >= 244 && mouseX_ <= 253) host_.quit();
            return;
        }
        if (windowButtonPressed_ == 3) {
            windowButtonPressed_ = 0;
            if (mouseY_ >= 9 && mouseY_ <= 13 && mouseX_ >= 233 && mouseX_ <= 242) {
                host_.minimize();
            }
            return;
        }
        if (pressedButtonId_ != 0) releaseButton();
        return;
    }

    if (!clickHandled_) {
        clickHandled_ = true;
        if (onMenuItem_ == 2) {
            // A separator: swallow the click.
        } else if (onMenuItem_ == 1) {
            tryMenuItem();
        } else if (mouseY_ >= 3 && mouseY_ <= 14 && mouseX_ >= 233 && mouseX_ <= 242) {
            windowButtonPressed_ = options_.buttons == WindowButtons::Sdl || mouseY_ <= 8 ? 1 : 3;
        } else if (mouseY_ >= 3 && mouseY_ <= 14 && mouseX_ >= 244 && mouseX_ <= 253) {
            windowButtonPressed_ = 2;
        } else if (mouseY_ <= 15) {
            if (const MenuId id = menuAtBar(mouseX_, mouseY_); id != MenuId::None) {
                menu_ = id;
                row_ = 0;
            }
            // ZSNES let you drag the emulator window by the empty parts of its menu bar; with
            // a native title bar retroZ leaves that to the OS.
        } else if (menu_ != MenuId::None) {
            // Clicking anywhere else closes the open menu.
            previousMenu_ = menu_;
            menu_ = MenuId::None;
        } else if (!windowOrder_.empty()) {
            const auto hit = [this](WindowId id) {
                const WindowState& p = windowPos_[index(id)];
                const WindowGeometry g = defaultWindowGeometry(id);
                return p.x < mouseX_ && p.y < mouseY_ && p.x + g.width > mouseX_ &&
                       p.y + g.height + 10 > mouseY_;
            };
            const WindowId top = windowOrder_.back();
            if (hit(top)) {
                const WindowState& p = windowPos_[index(top)];
                clickTopWindow(mouseX_ - p.x, mouseY_ - p.y);
            } else {
                for (auto it = windowOrder_.rbegin() + 1; it != windowOrder_.rend(); ++it) {
                    if (!hit(*it)) continue;
                    // Bring it to the front, then let the same click act on it.
                    const WindowId id = *it;
                    windowOrder_.erase(std::next(it).base());
                    windowOrder_.push_back(id);
                    clickHandled_ = false;
                    processMouse(false);
                    return;
                }
            }
        }
    }

    // Holds continue while the button is down.
    if (hold_ == 1 && !windowOrder_.empty()) {
        if (mouseY_ < 16) mouseY_ = 16;
        WindowState& p = windowPos_[index(windowOrder_.back())];
        p.x = mouseX_ - holdStartX_ + holdWinX_;
        p.y = mouseY_ - holdStartY_ + holdWinY_;
    } else if (hold_ == 4 && !windowOrder_.empty()) {
        const WindowState& p = windowPos_[index(windowOrder_.back())];
        const int rx = mouseX_ - p.x;
        const int ry = mouseY_ - p.y;
        const bool inside = rx >= buttonHold_.x1 && ry >= buttonHold_.y1 && rx <= buttonHold_.x2 &&
                            ry <= buttonHold_.y2;
        pressedButtonId_ = inside ? buttonHold_.id : 0;
    }
}

void Gui::clickTopWindow(int relX, int relY) {
    const WindowId top = windowOrder_.back();
    const WindowGeometry g = defaultWindowGeometry(top);
    if (hitsCloseIcon(relX, relY, g.width)) {
        closeTopWindow(false);
        return;
    }
    if (hitsTitleBar(relY)) {
        hold_ = 1;
        holdWinX_ = windowPos_[index(top)].x;
        holdWinY_ = windowPos_[index(top)].y;
        holdStartX_ = mouseX_;
        holdStartY_ = mouseY_;
        return;
    }
    if (top == WindowId::Reset) {
        // DisplayGUIResetClick: GUIPHoldbutton for YES (2) and NO (3).
        for (const ButtonHold& b :
             {ButtonHold{20, 30, 56, 41, 2}, ButtonHold{80, 30, 116, 41, 3}}) {
            if (relX >= b.x1 && relY >= b.y1 && relX <= b.x2 && relY <= b.y2) {
                buttonHold_ = b;
                hold_ = 4;
            }
        }
    }
}

void Gui::releaseButton() {
    const int id = std::exchange(pressedButtonId_, 0);
    buttonHold_ = {};
    switch (id) {
    case 2: // GUIProcReset, YES
        closeTopWindow(false);
        host_.resetGame();
        break;
    case 3: // GUIProcReset, NO
        closeTopWindow(false);
        break;
    default: break;
    }
}

// --- Windows ----------------------------------------------------------------------------------

void Gui::openWindow(WindowId id) {
    // CheckMenuItemHelp: close the menu, then open the window or bring it to the front.
    previousMenu_ = menu_;
    menu_ = MenuId::None;
    if (const auto it = std::find(windowOrder_.begin(), windowOrder_.end(), id);
        it != windowOrder_.end()) {
        windowOrder_.erase(it);
        windowOrder_.push_back(id);
        return;
    }
    windowOrder_.push_back(id);
    windowPos_[index(id)] = {kPosX[index(id)], kPosY[index(id)]}; // savewinpos = 0
}

void Gui::closeTopWindow(bool restoreMenu) {
    if (windowOrder_.empty()) return;
    windowOrder_.pop_back();
    hold_ = 0;
    if (restoreMenu && windowOrder_.empty()) menu_ = previousMenu_;
}

// --- Menus ------------------------------------------------------------------------------------

void Gui::tryMenuItem() {
    switch (menu_) {
    case MenuId::Recent:
        if (row_ <= 9) {
            notAvailable("RECENT GAMES");
        } else if (row_ == 11) {
            auto& item = menuBar_.menu(MenuId::Recent).items[11];
            const bool frozen = item.text.substr(12, 4) == " ON ";
            item.text.replace(12, 4, frozen ? " OFF" : " ON ");
        } else if (row_ == 12) {
            notAvailable("CLEAR ALL DATA");
        }
        break;
    case MenuId::Game:
        if (row_ == 0) {
            showMessage("DRAG A GAME ONTO THE WINDOW TO LOAD IT.");
        } else if (row_ == 8) {
            host_.quit();
        } else if (gameLoaded_) {
            if (row_ == 1) {
                host_.resumeGame();
            } else if (row_ == 2) {
                openWindow(WindowId::Reset);
                resetChoice_ = 1;
            } else if (row_ == 4 || row_ == 5 || row_ == 6) {
                notAvailable("SAVE STATES");
            }
        }
        break;
    case MenuId::Config: {
        static constexpr std::array<const char*, 11> kNames{
            "INPUT", "",      "DEVICES", "CHIP CFG", "",     "OPTIONS",
            "VIDEO", "SOUND", "PATHS",   "SAVES",    "SPEED"};
        if (row_ >= 0 && row_ < 11 && kNames[static_cast<std::size_t>(row_)][0] != '\0') {
            notAvailable(kNames[static_cast<std::size_t>(row_)]);
        }
        break;
    }
    case MenuId::Cheat:
        if (gameLoaded_) notAvailable("CHEATS");
        break;
    case MenuId::NetPlay: break; // greyed out, as in ZSNES 1.51
    case MenuId::Misc: {
        static constexpr std::array<const char*, 7> kNames{
            "MISC KEYS", "GUI OPTS", "MOVIE OPT", "KEY COMB.", "SAVE CFG", "", "ABOUT"};
        if (row_ == 2 && !gameLoaded_) break;
        if (row_ >= 0 && row_ < 7 && kNames[static_cast<std::size_t>(row_)][0] != '\0') {
            notAvailable(kNames[static_cast<std::size_t>(row_)]);
        }
        break;
    }
    case MenuId::None: break;
    }
}

// --- Keyboard ---------------------------------------------------------------------------------

void Gui::key(GuiKey key, char character) {
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    if (menu_ != MenuId::None) {
        menuKey(key, key == GuiKey::Character ? upper : '\0');
        return;
    }
    if (key == GuiKey::Escape) {
        if (windowOrder_.empty()) {
            if (gameLoaded_) host_.resumeGame();
        } else {
            closeTopWindow(true);
        }
        return;
    }
    if (!windowOrder_.empty()) {
        windowKey(windowOrder_.back(), key, key == GuiKey::Character ? upper : '\0');
    }
}

void Gui::menuKey(GuiKey key, char upper) {
    // Main menu hotkeys.
    switch (upper) {
    case 'X':
        menu_ = MenuId::None;
        row_ = 0;
        break;
    case 'R':
        menu_ = MenuId::Recent;
        row_ = 0;
        break;
    case 'G':
        menu_ = MenuId::Game;
        row_ = 0;
        break;
    case 'C':
        menu_ = MenuId::Config;
        row_ = 0;
        break;
    case 'H':
        menu_ = MenuId::Cheat;
        row_ = 0;
        break;
    case 'N':
        menu_ = MenuId::NetPlay;
        row_ = 0;
        break;
    case 'M':
        menu_ = MenuId::Misc;
        row_ = 0;
        break;
    default: break;
    }

    // Item hotkeys select (but don't activate) an item.
    auto select = [&](std::initializer_list<std::pair<char, int>> keys) {
        for (const auto& [k, r] : keys) {
            if (upper == k) row_ = r;
        }
    };
    switch (menu_) {
    case MenuId::Recent:
        select({{'1', 0},
                {'2', 1},
                {'3', 2},
                {'4', 3},
                {'5', 4},
                {'6', 5},
                {'7', 6},
                {'8', 7},
                {'9', 8},
                {'0', 9},
                {'F', 11},
                {'L', 12}});
        break;
    case MenuId::Game: select({{'L', 0}, {'E', 2}, {'S', 4}, {'O', 5}, {'P', 6}, {'Q', 8}}); break;
    case MenuId::Config:
        select({{'I', 0},
                {'D', 2},
                {'F', 3},
                {'O', 5},
                {'V', 6},
                {'S', 7},
                {'P', 8},
                {'A', 9},
                {'E', 10}});
        break;
    case MenuId::Cheat: select({{'A', 0}, {'B', 1}, {'S', 2}}); break;
    case MenuId::Misc: select({{'K', 0}, {'U', 1}, {'O', 2}, {'E', 3}, {'S', 4}, {'A', 6}}); break;
    default: break;
    }

    if (gameLoaded_ && key == GuiKey::Escape) {
        host_.resumeGame();
        return;
    }
    if (key == GuiKey::Enter) {
        tryMenuItem();
        return;
    }
    if (key == GuiKey::Left) {
        row_ = 0;
        const auto m = static_cast<int>(menu_);
        menu_ = m <= 1 ? MenuId::Misc : static_cast<MenuId>(m - 1);
    } else if (key == GuiKey::Right) {
        row_ = 0;
        const int m = static_cast<int>(menu_) + 1;
        menu_ = m == 7 ? MenuId::Recent : static_cast<MenuId>(m);
    }
    if (menu_ == MenuId::None) return;

    const MenuDef& def = menuBar_.menu(menu_);
    const auto& flags = def.rowFlags;
    const int rows = def.rows();
    auto flag = [&](int r) { return flags[static_cast<std::size_t>(r)]; };
    if (key == GuiKey::Down) {
        if (flag(row_) == 2) {
            row_ = 0;
        } else {
            int r = row_ + 1;
            while (r < rows && flag(r) == 0) ++r;
            if (r < rows) row_ = r;
        }
    } else if (key == GuiKey::Up) {
        if (row_ == 0 || flag(row_) == 3) {
            row_ = def.wrapToRow;
        } else {
            int r = row_ - 1;
            while (r > 0 && flag(r) == 0) --r;
            row_ = r;
        }
    }
}

void Gui::windowKey(WindowId id, GuiKey key, char upper) {
    if (id != WindowId::Reset) return;
    // GUIResetKeys.
    if (key == GuiKey::Left) resetChoice_ = 0;
    if (key == GuiKey::Right) resetChoice_ = 1;
    bool yes = upper == 'Y';
    bool no = upper == 'N';
    if (key == GuiKey::Enter) (resetChoice_ == 0 ? yes : no) = true;
    if (yes) {
        closeTopWindow(false);
        host_.resetGame();
    } else if (no) {
        closeTopWindow(true); // the keyboard path reopens the menu; the mouse path doesn't
    }
}

// --- Drawing ----------------------------------------------------------------------------------

void Gui::drawResetWindow(const WindowStyle& style) {
    WindowPainter p(canvas_, style);
    // The red box marks the keyboard choice.
    const std::uint8_t red = style.colorAdd == 0 ? 224 : 225;
    if (resetChoice_ != 0) {
        p.fill(79, 29, 118, 42, red);
    } else {
        p.fill(19, 29, 58, 42, red);
    }
    const std::uint8_t base = p.buttonTextBase();
    p.button(20, 30, 56, 41, "YES", pressedButtonId_ == 2, base);
    p.button(80, 30, 116, 41, "NO", pressedButtonId_ == 3, base);
    p.textYellow(6, 16, "RESET: ARE YOU SURE ?");
}

void Gui::drawWindow(WindowId id, int depth) {
    const WindowState& pos = windowPos_[index(id)];
    const WindowGeometry g = defaultWindowGeometry(id);
    switch (id) {
    case WindowId::Reset:
        drawResetWindow(
            drawWindowFrame(canvas_, pos.x, pos.y, g.width, g.height, depth, "RESET GAME"));
        break;
    default: drawWindowFrame(canvas_, pos.x, pos.y, g.width, g.height, depth, ""); break;
    }
}

void Gui::render() {
    canvas_ = background_; // GUIUnBuffer

    if (options_.snow) snow_.draw(canvas_);
    for (; pendingTicks_ > 0; --pendingTicks_) {
        snow_.tick();
        if (messageTicks_ > 0) --messageTicks_;
    }

    // DisplayBoxes: back to front; the front window has depth 0.
    const int count = static_cast<int>(windowOrder_.size());
    for (int i = 0; i < count; ++i)
        drawWindow(windowOrder_[static_cast<std::size_t>(i)], count - 1 - i);

    menuBar_.draw(canvas_, menu_, row_, windowButtonPressed_, options_.buttons);
    if (mouseVisible_) canvas_.mousePointer(mouseX_, mouseY_, options_.mouseShadow);
    if (messageTicks_ > 0) {
        canvas_.menuText(21, 211, message_, 50);
        canvas_.menuText(20, 210, message_, 63);
    }

    // vidpastecopyscr: rows 1..224 through the palette.
    auto out = frame_.pixels.begin();
    for (int y = 0; y < kGuiHeight; ++y) {
        for (int x = 0; x < kGuiWidth; ++x) *out++ = palette_[canvas_.at(x, y + kFirstVisibleRow)];
    }
}

} // namespace retroz::gui
