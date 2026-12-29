// The ZSNES GUI controller. Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ.
// GPL-2.0-only (see assets/zsnes/PROVENANCE.md).
#include "gui/Gui.h"

#include "gui/Background.h"
#include "gui/Themes.h"
#include "gui/screens/Screens.h"
#include "platform/Platform.h"
#include "util/Log.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <utility>

namespace retroz::gui {
namespace {

// GUIwinposxo, GUIwinposyo, GUIwinsizex, GUIwinsizey (index 0 unused). The last entries are
// retroZ's core options window, sized like ZSNES's larger windows, and its BIOS, DISC and
// DISC SYSTEM windows. GUI OPTIONS (10) is 12 rows taller than ZSNES's 150, for retroZ's THEME
// choice. BIOS (23) starts at row 20 to fit the GameCube's IPL files. DEVICES (17) is retroZ's own
// window, 250x188 rather than ZSNES's 200x120, to list Dolphin's twelve Wii devices.
constexpr std::array<int, kWindowCount> kPosX{0,  6, 65, 33, 42, 5, 34, 6,  8, 8, 5,  33, 56, 64,
                                              56, 5, 3,  3,  48, 6, 28, 53, 6, 6, 28, 28, 6};
constexpr std::array<int, kWindowCount> kPosY{0,  20, 70, 20, 20, 20, 20, 20, 30,
                                              30, 20, 20, 60, 30, 60, 20, 20, 20,
                                              60, 20, 30, 20, 20, 20, 40, 50, 20};
constexpr std::array<int, kWindowCount> kSizeX{0,   244, 126, 205, 180, 245, 188, 244, 236,
                                               240, 245, 190, 144, 128, 144, 246, 250, 250,
                                               160, 244, 200, 150, 244, 244, 200, 200, 244};
constexpr std::array<int, kWindowCount> kSizeY{0,   190, 68,  192, 190, 190, 188, 191, 92,
                                               170, 162, 190, 42,  40,  42,  190, 190, 188,
                                               100, 190, 168, 180, 190, 188, 150, 114, 188};

std::size_t index(WindowId id) { return static_cast<std::size_t>(id); }

bool isChristmas() {
    const std::tm local = platform::localTime(std::time(nullptr));
    return local.tm_mon == 11 && local.tm_mday == 25;
}

} // namespace

WindowGeometry defaultWindowGeometry(WindowId id) {
    const auto i = index(id);
    return {kPosX[i], kPosY[i], kSizeX[i], kSizeY[i]};
}

int Screen::width() const { return kSizeX[index(id())]; }
int Screen::height() const { return kSizeY[index(id())]; }

static_assert(std::tuple_size_v<decltype(config::Settings::Gui::windowX)> == kWindowCount);

Gui::Gui(GuiHost& host, config::Settings& settings, WindowButtons buttons)
    : host_(host), settings_(settings),
      theme_(makeTheme(settings.gui, canvas_, host.systemDarkMode())), buttons_(buttons) {
    frame_.width = kGuiWidth;
    frame_.height = kGuiHeight;
    frame_.pixels.assign(static_cast<std::size_t>(kGuiWidth) * kGuiHeight, 0xFF000000u);
    for (std::size_t i = 1; i < windowPos_.size(); ++i) windowPos_[i] = {kPosX[i], kPosY[i]};
    for (std::size_t i = 1; i < screens_.size(); ++i) {
        screens_[i] = createScreen(static_cast<WindowId>(i));
    }
    if (settings_.gui.saveWindowPositions) {
        for (std::size_t i = 1; i < windowPos_.size(); ++i) {
            if (settings_.gui.windowX[i] != 0 || settings_.gui.windowY[i] != 0) {
                windowPos_[i] = {settings_.gui.windowX[i], settings_.gui.windowY[i]};
            }
        }
    }
    paletteChanged();
    refreshRecentMenu();
    buildBackground(background_, nullptr);
}

Gui::~Gui() = default;

void Gui::paletteChanged() {
    palette_ = toXrgb8888(buildPalette565(settings_.gui.colors));
    theme_->backdropPalette(palette_, backdropGame_);
    chromeDirty_ = true;
}

Screen& Gui::screen(WindowId id) { return *screens_[index(id)]; }

std::pair<int, int> Gui::windowPosition(WindowId id) const {
    const WindowState& p = windowPos_[index(id)];
    return {p.x, p.y};
}

void Gui::updateBackdrop(const video::Frame* game) {
    buildBackground(background_, game, backdropMode_);
    backdropGame_ = game != nullptr && !game->pixels.empty();
    paletteChanged();
}

void Gui::open(const video::Frame* game, bool gameLoaded,
               std::optional<video::ScaleMode> backdropMode) {
    gameLoaded_ = gameLoaded;
    menuBar_.setGameLoaded(gameLoaded);
    menuBar_.menu(MenuId::NetPlay).items[0].state =
        host_.netplayAvailable() ? ItemState::Normal : ItemState::Disabled;
    // DISC (retroZ): only for a game whose core can change discs.
    menuBar_.menu(MenuId::Game).items[7].state =
        gameLoaded && host_.discCount() > 0 ? ItemState::Normal : ItemState::Disabled;
    const bool nonSnes =
        gameLoaded && gameInfo_.systemId && gameInfo_.systemId != systems::SystemId::SNES;
    menuBar_.menu(MenuId::Config).items[3].state =
        nonSnes ? ItemState::Disabled : ItemState::Normal; // CHIP CFG
    refreshRecentMenu();
    backdropMode_ = backdropMode;
    updateBackdrop(game);
    if (isChristmas()) snow_.setChristmas(true); // OkaySC stays set, as in ZSNES

    messageTicks_ = 0;
    hold_ = Hold::None;
    pressedButtonId_ = 0;
    windowButtonPressed_ = 0;
    mouseDown_ = false;
    clickHandled_ = false;

    // StartGUI: with no window open, esctomenu opens the GAME menu; otherwise the menu stays
    // as it was.
    if (!windowOrder_.empty()) {
        menu_ = MenuId::None;
    } else if (settings_.gui.escToMenu) {
        menu_ = MenuId::Game;
        row_ = 0;
    }
    // An open Load window rereads its directory (GetLoadData).
    if (isOpen(WindowId::Load)) screen(WindowId::Load).opened(*this);
    // CheatSearchStatus = 0: a search can be made again after playing.
    if (auto* search = host_.cheatSearch()) search->guiOpened();
    for (const WindowId id : windowOrder_) screen(id).guiReopened(*this);
}

void Gui::showMessage(GuiText text, unsigned ticks) {
    message_ = OwnedText(text);
    messageTicks_ = ticks;
}

void Gui::notAvailable(std::string_view what) {
    showMessage(GuiText::label(std::string(what) + " ISN'T AVAILABLE YET."));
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
    if (waitingForBinding()) return;
    mouseDown_ = down;
    processMouse(false);
}

void Gui::holdButton(int x1, int y1, int x2, int y2, int id) {
    hold_ = Hold::Button;
    holdX1_ = x1;
    holdY1_ = y1;
    holdX2_ = x2;
    holdY2_ = y2;
    holdId_ = id;
}

void Gui::holdBox(int x1, int y1, int x2, int y2) {
    hold_ = Hold::Box;
    holdX1_ = x1;
    holdY1_ = y1;
    holdX2_ = x2;
    holdY2_ = y2;
}

void Gui::holdSlider(int x1, int x2, int y) {
    hold_ = Hold::Slider;
    holdX1_ = x1;
    holdX2_ = x2;
    holdY1_ = holdY2_ = y;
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
        hold_ = Hold::None;
        const bool inButtonRow = mouseY_ >= 3 && mouseY_ <= 13;
        if (windowButtonPressed_ == 1) {
            windowButtonPressed_ = 0;
            const int bottom = buttons_ == WindowButtons::Sdl ? 13 : 7;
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
            windowButtonPressed_ = buttons_ == WindowButtons::Sdl || mouseY_ <= 8 ? 1 : 3;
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
                return p.x < mouseX_ && p.y < mouseY_ && p.x + screen(id).width() > mouseX_ &&
                       p.y + screen(id).height() + 10 > mouseY_;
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
    runHolds();
}

void Gui::runHolds() {
    if (hold_ == Hold::None || windowOrder_.empty()) return;
    const WindowId top = windowOrder_.back();
    WindowState& p = windowPos_[index(top)];
    switch (hold_) {
    case Hold::Move:
        if (mouseY_ < 16) mouseY_ = 16;
        p.x = mouseX_ - holdStartX_ + holdWinX_;
        p.y = mouseY_ - holdStartY_ + holdWinY_;
        break;
    case Hold::Slider:
        // The pointer sticks to the slider row, within the track.
        mouseY_ = p.y + holdY1_;
        mouseX_ = std::clamp(mouseX_, p.x + holdX1_, p.x + holdX2_);
        screen(top).click(*this, mouseX_ - p.x, mouseY_ - p.y);
        break;
    case Hold::Box:
        mouseX_ = std::clamp(mouseX_, p.x + holdX1_, p.x + holdX2_);
        mouseY_ = std::clamp(mouseY_, p.y + holdY1_, p.y + holdY2_);
        screen(top).drag(*this, mouseX_ - p.x, mouseY_ - p.y);
        break;
    case Hold::Button: {
        const int rx = mouseX_ - p.x;
        const int ry = mouseY_ - p.y;
        const bool inside = rx >= holdX1_ && ry >= holdY1_ && rx <= holdX2_ && ry <= holdY2_;
        pressedButtonId_ = inside ? holdId_ : 0;
        break;
    }
    case Hold::None: break;
    }
}

void Gui::clickTopWindow(int relX, int relY) {
    const WindowId top = windowOrder_.back();
    if (hitsCloseIcon(relX, relY, screen(top).width())) {
        closeWindow(top);
        return;
    }
    if (hitsTitleBar(relY)) {
        hold_ = Hold::Move;
        holdWinX_ = windowPos_[index(top)].x;
        holdWinY_ = windowPos_[index(top)].y;
        holdStartX_ = mouseX_;
        holdStartY_ = mouseY_;
        return;
    }
    screen(top).click(*this, relX, relY);
}

void Gui::releaseButton() {
    const int id = std::exchange(pressedButtonId_, 0);
    if (id != 0 && !windowOrder_.empty()) screen(windowOrder_.back()).buttonReleased(*this, id);
}

// --- Windows ----------------------------------------------------------------------------------

bool Gui::isOpen(WindowId id) const {
    return std::find(windowOrder_.begin(), windowOrder_.end(), id) != windowOrder_.end();
}

void Gui::openWindow(WindowId id) {
    if (host_.netplayActive() &&
        (id == WindowId::Cheat || id == WindowId::CheatSearch || id == WindowId::Speed ||
         id == WindowId::CoreOptions || id == WindowId::Disc || id == WindowId::Movie)) {
        showMessage("DISCONNECT NETPLAY TO USE THIS WINDOW.");
        return;
    }
    if (!screens_[index(id)]) return; // not in retroZ yet
    // CheckMenuItemHelp: close the menu, then open the window or bring it to the front.
    previousMenu_ = menu_;
    menu_ = MenuId::None;
    if (const auto it = std::find(windowOrder_.begin(), windowOrder_.end(), id);
        it != windowOrder_.end()) {
        windowOrder_.erase(it);
        windowOrder_.push_back(id);
    } else {
        windowOrder_.push_back(id);
        if (!settings_.gui.saveWindowPositions) {
            windowPos_[index(id)] = {kPosX[index(id)], kPosY[index(id)]};
        }
    }
    screen(id).opened(*this);
}

void Gui::closeWindow(WindowId id, bool restoreMenu) {
    const auto it = std::find(windowOrder_.begin(), windowOrder_.end(), id);
    if (it == windowOrder_.end()) return;
    windowOrder_.erase(it);
    screen(id).closed(*this);
    hold_ = Hold::None;
    pressedButtonId_ = 0;
    if (restoreMenu && windowOrder_.empty()) menu_ = previousMenu_;
    saveWindowPositions();
}

void Gui::saveWindowPositions() {
    if (!settings_.gui.saveWindowPositions) return;
    for (std::size_t i = 1; i < windowPos_.size(); ++i) {
        settings_.gui.windowX[i] = windowPos_[i].x;
        settings_.gui.windowY[i] = windowPos_[i].y;
    }
}

// --- Menus ------------------------------------------------------------------------------------

void Gui::refreshRecentMenu() {
    std::vector<std::string> names;
    names.reserve(settings_.recent.games.size());
    for (const auto& g : settings_.recent.games) names.push_back(g.name);
    menuBar_.setRecent(names, settings_.recent.freeze);
}

void Gui::rememberGame(const std::filesystem::path& path, std::string_view displayName) {
    auto& recent = settings_.recent;
    if (recent.freeze) return;
    const std::string dir = platform::pathToUtf8(path.parent_path());
    const std::string file = platform::pathToUtf8(path.filename());
    auto it = std::ranges::find_if(
        recent.games, [&](const config::RecentGame& g) { return g.dir == dir && g.file == file; });
    if (it == recent.games.end()) {
        it = recent.games.end() - 1;
        *it = {file.substr(0, 27), dir, file};
    }
    if (!displayName.empty()) it->name = displayName.substr(0, 27);
    std::rotate(recent.games.begin(), it, it + 1);
    refreshRecentMenu();
}

void Gui::askDiscSystem(const std::filesystem::path& path,
                        std::vector<const systems::System*> choices) {
    discQuestion_ = {path, std::move(choices)};
    openWindow(WindowId::DiscSystem);
}

void Gui::loadRecent(int slot) {
    // loadquickfname.
    const config::RecentGame game = settings_.recent.games[static_cast<std::size_t>(slot)];
    if (game.empty()) return;
    const auto path = platform::pathFromUtf8(game.dir) / platform::pathFromUtf8(game.file);
    if constexpr (platform::currentOs() != platform::Os::Windows) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) {
            showMessage("FILE NOT FOUND.");
            return;
        }
    }
    if (!windowOrder_.empty()) menu_ = previousMenu_;
    host_.requestGame(path, [this, game] {
        auto& recent = settings_.recent;
        if (recent.freeze) return;
        const auto entry = std::ranges::find(recent.games, game);
        if (entry == recent.games.begin() || entry == recent.games.end()) return;
        std::rotate(recent.games.begin(), entry, entry + 1);
        refreshRecentMenu();
    });
}

void Gui::tryMenuItem() {
    switch (menu_) {
    case MenuId::Recent:
        if (row_ <= 9) {
            loadRecent(row_);
        } else if (row_ == 11) {
            settings_.recent.freeze = !settings_.recent.freeze;
            refreshRecentMenu();
        } else if (row_ == 12 && !settings_.recent.freeze) {
            settings_.recent.games = {};
            refreshRecentMenu();
        }
        break;
    case MenuId::Game:
        if (row_ == 0) {
            openWindow(WindowId::Load);
        } else if (row_ == 9) {
            host_.quit();
        } else if (gameLoaded_) {
            if (row_ == 1) {
                host_.resumeGame();
            } else if (row_ == 2) {
                openWindow(WindowId::Reset);
            } else if (row_ == 4 || row_ == 5) {
                stateConfirmLoads_ = row_ == 5; // GUIStatesText5
                openWindow(WindowId::StateConfirm);
            } else if (row_ == 6) {
                openWindow(WindowId::ChooseSave);
            } else if (row_ == 7 && host_.discCount() > 0) {
                openWindow(WindowId::Disc);
            }
        }
        break;
    case MenuId::Config: {
        // Row -> window, as GUICheckMenuItem; retroZ's CORE OPTS follows SPEED.
        static constexpr std::array<WindowId, 15> kWindows{
            WindowId::Input,       WindowId::None,    WindowId::AddOns, WindowId::ChipConfig,
            WindowId::None,        WindowId::Options, WindowId::Video,  WindowId::Sound,
            WindowId::Paths,       WindowId::Saves,   WindowId::Speed,  WindowId::None,
            WindowId::CoreOptions, WindowId::Bios,    WindowId::Cores};
        if (row_ < 0 || row_ >= static_cast<int>(kWindows.size())) break;
        if (menuBar_.menu(MenuId::Config).items[static_cast<std::size_t>(row_)].state ==
            ItemState::Disabled)
            break;
        const WindowId id = kWindows[static_cast<std::size_t>(row_)];
        if (id == WindowId::None) break;
        if (screens_[index(id)]) {
            openWindow(id);
        } else {
            notAvailable(trimmedItem(menuBar_.menu(MenuId::Config), row_));
        }
        break;
    }
    case MenuId::Cheat:
        if (!gameLoaded_) break;
        if (row_ == 0 || row_ == 1) {
            cheatFocus_ = row_ == 0 ? 1 : 0; // ADD CODE: the code box; BROWSE: the list
            if (isOpen(WindowId::Cheat)) screen(WindowId::Cheat).opened(*this);
            openWindow(WindowId::Cheat);
        } else if (row_ == 2) {
            // retroZ: a core that shows no RAM can't be searched.
            if (host_.cheatMemory().empty())
                showMessage("CHEAT SEARCH ISN'T AVAILABLE FOR THIS CORE.");
            else
                openWindow(WindowId::CheatSearch);
        }
        break;
    case MenuId::NetPlay:
        if (host_.netplayAvailable()) openWindow(WindowId::NetPlay);
        break;
    case MenuId::Misc: {
        static constexpr std::array<WindowId, 7> kWindows{
            WindowId::GameKeys, WindowId::GuiOptions, WindowId::Movie, WindowId::Combo,
            WindowId::None,     WindowId::None,       WindowId::About};
        if (row_ == 2 && !gameLoaded_) break;
        if (row_ == 4) {
            host_.saveConfig();
            showMessage("CONFIGURATION FILES SAVED.");
            break;
        }
        if (row_ < 0 || row_ >= static_cast<int>(kWindows.size())) break;
        const WindowId id = kWindows[static_cast<std::size_t>(row_)];
        if (id == WindowId::None) break;
        if (screens_[index(id)]) {
            openWindow(id);
        } else {
            notAvailable(trimmedItem(menuBar_.menu(MenuId::Misc), row_));
        }
        break;
    }
    case MenuId::None: break;
    }
}

// --- Key prompt -------------------------------------------------------------------------------

void Gui::promptBinding(std::vector<OwnedText> lines, BindingAnswer answer, bool large) {
    promptLines_ = std::move(lines);
    promptAnswer_ = std::move(answer);
    promptLarge_ = large;
    mouseDown_ = false;
    hold_ = Hold::None;
    pressedButtonId_ = 0;
}

void Gui::bindingPressed(std::optional<input::Binding> binding) {
    if (!promptAnswer_) return;
    BindingAnswer answer = std::exchange(promptAnswer_, {});
    promptLines_.clear();
    answer(*this, binding); // may open the next prompt
}

// --- Keyboard ---------------------------------------------------------------------------------

void Gui::key(GuiKey key, char character) {
    if (waitingForBinding()) return;
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    if (menu_ != MenuId::None) {
        menuKey(key, key == GuiKey::Character ? upper : '\0');
        return;
    }
    if (windowOrder_.empty()) {
        if (key == GuiKey::Escape && gameLoaded_) host_.resumeGame();
        return;
    }
    Screen& top = screen(windowOrder_.back());
    if (key == GuiKey::Escape && !top.wantsEscape()) {
        closeWindow(top.id(), true);
        return;
    }
    top.key(*this, key, key == GuiKey::Character ? character : '\0',
            key == GuiKey::Character ? upper : '\0');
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
    case MenuId::Game:
        select({{'L', 0}, {'E', 2}, {'S', 4}, {'O', 5}, {'P', 6}, {'D', 7}, {'Q', 9}});
        break;
    case MenuId::Config:
        select({{'I', 0},
                {'D', 2},
                {'F', 3},
                {'O', 5},
                {'V', 6},
                {'S', 7},
                {'P', 8},
                {'A', 9},
                {'E', 10},
                {'T', 12},
                {'B', 13}});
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

// --- Drawing ----------------------------------------------------------------------------------

void Gui::setTheme(std::unique_ptr<Theme> theme) {
    theme_ = std::move(theme);
    paletteChanged();
}

void Gui::themeChanged() { setTheme(makeTheme(settings_.gui, canvas_, host_.systemDarkMode())); }

void Gui::systemAppearanceChanged() {
    if (effectiveTheme(settings_.gui.theme) == config::GuiTheme::Blackbird &&
        settings_.gui.blackbirdMode == config::ThemeMode::System) {
        themeChanged();
    }
}

void Gui::setChromeSize(int width, int height) {
    const auto w = static_cast<unsigned>(std::max(width, 0));
    const auto h = static_cast<unsigned>(std::max(height, 0));
    if (w == chrome_.width && h == chrome_.height) return;
    chrome_.width = w;
    chrome_.height = h;
    chrome_.pixels.assign(static_cast<std::size_t>(w) * h, 0);
    chromeDirty_ = true;
}

void Gui::render() {
    canvas_ = background_; // GUIUnBuffer

    for (; pendingTicks_ > 0; --pendingTicks_) {
        ++snowMover_;
        if (messageTicks_ > 0) --messageTicks_;
        if (doubleClickTicks_ > 0) --doubleClickTicks_;
        if (scrollTimer1_ > 0) --scrollTimer1_;
        flash_ = (flash_ + 1) & 0x0F;
        // A completed file check can close its window while a screen ticks.
        const auto openWindows = windowOrder_;
        for (const WindowId id : openWindows) {
            if (isOpen(id)) screen(id).tick(*this);
        }
    }
    // ZSNES polls the mouse once per frame, so holds (auto-scrolling, sliders) keep going
    // while the pointer is still.
    if (mouseDown_) runHolds();

    if (settings_.gui.effect == config::GuiEffect::Snow) {
        // DrawSnow draws, then catches up on SnowMover, which counts ticks even while another
        // effect is chosen.
        snow_.draw(canvas_);
        for (; snowMover_ > 0; --snowMover_) snow_.tick();
    } else {
        effects_.draw(canvas_, settings_.gui.effect);
    }

    // A high-resolution theme gets a recording of the calls below, and draws only when it
    // changed. The system cursor needs no drawing, so the pointer isn't recorded for it.
    const bool highRes = theme_->highResolution() && !chrome_.pixels.empty();
    DisplayList list;
    RecordingTheme recorder(list);
    Theme& theme = highRes ? static_cast<Theme&>(recorder) : *theme_;

    // DisplayBoxes: back to front; the front window has depth 0.
    const int count = static_cast<int>(windowOrder_.size());
    for (int i = 0; i < count; ++i) {
        const WindowId id = windowOrder_[static_cast<std::size_t>(i)];
        Screen& s = screen(id);
        const WindowState& pos = windowPos_[index(id)];
        const auto painter =
            theme.window(pos.x, pos.y, s.width(), s.height(), count - 1 - i, s.title());
        s.draw(*this, *painter);
    }

    theme.menuBar(menuBar_, menu_, row_, windowButtonPressed_, buttons_);
    if (waitingForBinding()) {
        // The prompt covers everything, and there's no pointer.
        theme.bindingPrompt(promptLines_, promptLarge_);
    } else if (mouseVisible_ && !theme_->systemCursor()) {
        theme.pointer(mouseX_, mouseY_, settings_.gui.mouseShadow);
    }
    if (messageTicks_ > 0) theme.message(message_.view());

    if (highRes && (chromeDirty_ || list != chromeList_)) {
        theme_->beginFrame(chrome_, static_cast<float>(chrome_.width) / kGuiWidth);
        replay(list, *theme_);
        theme_->endFrame();
        chromeList_ = std::move(list);
        chromeDirty_ = false;
        chromeChanged_ = true;
    }

    // vidpastecopyscr: rows 1..224 through the palette.
    auto out = frame_.pixels.begin();
    for (int y = 0; y < kGuiHeight; ++y) {
        for (int x = 0; x < kGuiWidth; ++x) *out++ = palette_[canvas_.at(x, y + kFirstVisibleRow)];
    }
}

} // namespace retroz::gui
