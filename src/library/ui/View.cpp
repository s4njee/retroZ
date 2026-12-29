#include "library/ui/View.h"

#include "library/Names.h"
#include "platform/Platform.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <format>
#include <tuple>
#include <utility>

namespace retroz::library::ui {
namespace {

constexpr std::string_view kAll = "all";
constexpr std::string_view kFavourites = "favourites";
constexpr std::string_view kRecent = "recent";
constexpr float kWheelStep = 60;
constexpr std::array<int, 4> kInterfaceSizes{100, 125, 150, 200};

// "Shooter / TPV, Shooter" says "Shooter" on a tile.
std::string_view firstGenre(std::string_view genre) {
    genre = genre.substr(0, genre.find_first_of(",/"));
    while (genre.ends_with(' ')) genre.remove_suffix(1);
    return genre;
}

} // namespace

std::string playedText(std::int64_t when, std::int64_t now) {
    if (when <= 0) return "Never";
    constexpr std::array<std::string_view, 12> kMonths{"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const std::tm then = platform::localTime(static_cast<std::time_t>(when));
    const auto sameDay = [&](std::int64_t time) {
        const std::tm day = platform::localTime(static_cast<std::time_t>(time));
        return day.tm_year == then.tm_year && day.tm_yday == then.tm_yday;
    };
    if (sameDay(now)) return std::format("Today {:02}:{:02}", then.tm_hour, then.tm_min);
    // Noon today less a day is yesterday on days of 23 and 25 hours too.
    const std::tm today = platform::localTime(static_cast<std::time_t>(now));
    if (sameDay(now + std::int64_t{12 - today.tm_hour} * 3600 - 86400)) {
        return std::format("Yesterday {:02}:{:02}", then.tm_hour, then.tm_min);
    }
    return std::format("{} {} {}", then.tm_mday,
                       kMonths[static_cast<std::size_t>(std::clamp(then.tm_mon, 0, 11))],
                       then.tm_year + 1900);
}

Item makeItem(const Index& index, const Game& game, GameMedia media, PlayRecord record) {
    Item item{index.pathOf(game), game.console, game.local, media.details.name, {}, {}, record};
    if (item.title.empty()) item.title = game.title();
    item.key = matchKey(item.title);
    item.media = std::move(media);
    return item;
}

View::View(config::Settings::Library& settings, Actions actions)
    : settings_(settings), actions_(std::move(actions)) {
    rebuildPlaces();
    rebuildShown();
}

// --- What there is to show -----------------------------------------------------------------------

void View::setItems(std::vector<Item> items) {
    const auto path = selected() ? selected()->path : std::filesystem::path{};
    items_ = std::move(items);
    selected_.reset();
    rebuildPlaces();
    rebuildShown();
    for (std::size_t i = 0; i < shown_.size() && !path.empty(); ++i) {
        if (items_[shown_[i]].path == path) selected_ = i;
    }
    changed();
}

void View::setRecord(const GameKey& game, const PlayRecord& record) {
    for (auto& item : items_) {
        if (GameKey(item.console, item.path) == game) item.record = record;
    }
    rebuildPlaces();
    rebuildShown();
    changed();
}

void View::setScanning(bool scanning, std::size_t found) {
    if (scanning == scanning_ && found == found_) return;
    scanning_ = scanning;
    found_ = found;
    changed();
}

void View::setPaused(std::optional<Paused> game) {
    paused_ = std::move(game);
    changed();
}

void View::setScraper(bool installed) {
    if (installed == scraper_) return;
    scraper_ = installed;
    changed();
}

void View::setGetting(std::optional<Getting> getting) {
    if (getting == getting_) return;
    getting_ = std::move(getting);
    changed();
}

std::vector<const Item*> View::toGet(const GetChoice& choice, std::size_t* inCloud) const {
    std::vector<const Item*> out;
    std::size_t cloud = 0;
    for (const auto& item : items_) {
        if (item.console.empty()) continue;
        if (!choice.console.empty() && item.console != choice.console) continue;
        const auto& media = item.media;
        const bool lacks = (choice.pictures && media.screenshot.empty() && media.cover.empty()) ||
                           (choice.videos && media.video.empty());
        if (choice.onlyMissing ? !lacks : !choice.pictures && !choice.videos) continue;
        if (item.local)
            out.push_back(&item);
        else
            ++cloud;
    }
    if (inCloud) *inCloud = cloud;
    return out;
}

std::vector<const View::PlaceRow*> View::consolesToGet() const {
    std::vector<const PlaceRow*> out;
    for (const auto& place : places_) {
        if (place.group > 0 && place.count > 0) out.push_back(&place);
    }
    return out;
}

void View::setFindShortcut(std::string text) {
    findShortcut_ = std::move(text);
    changed();
}

void View::setStateShortcuts(std::string save, std::string load) {
    saveShortcut_ = std::move(save);
    loadShortcut_ = std::move(load);
    changed();
}

void View::setVideos(bool available, bool still) {
    if (available == videosAvailable_ && still == still_) return;
    videosAvailable_ = available;
    still_ = still;
    changed();
}

void View::setPlaying(std::vector<Playing> playing) {
    if (playing == playing_) return;
    playing_ = std::move(playing);
    changed();
}

void View::chooseVideos() {
    videosWanted_.clear();
    if (!videosAvailable_ || still_ || settings_.videos == config::LibraryVideos::None) return;
    std::ranges::stable_sort(videosSeen_, {}, [](const auto& seen) { return seen.first; });
    const auto want = [&](const auto& seen) {
        if (std::ranges::find(videosWanted_, seen.second, &VideoWant::file) ==
            videosWanted_.end()) {
            videosWanted_.push_back(
                {seen.second, settings_.videoSound && seen.first == Rank::Selected});
        }
    };
    if (settings_.videos == config::LibraryVideos::Visible) {
        std::ranges::for_each(videosSeen_, want);
        return;
    }
    // The one the mouse points at, or else the selected one.
    auto it = std::ranges::find(videosSeen_, Rank::Pointed, [](const auto& s) { return s.first; });
    if (it == videosSeen_.end() && !videosSeen_.empty() &&
        videosSeen_.front().first == Rank::Selected) {
        it = videosSeen_.begin();
    }
    if (it != videosSeen_.end()) want(*it);
}

bool View::inPlace(const Item& item, std::string_view place) const {
    if (place == kAll) return true;
    if (place == kFavourites) return item.record.favourite;
    if (place == kRecent) return item.record.lastPlayed > 0;
    return item.console == place;
}

void View::rebuildPlaces() {
    places_ = {{std::string(kAll), "All games", Icon::AllGames, 0, {}},
               {std::string(kFavourites), "Favourites", Icon::Star, 0, {}},
               {std::string(kRecent), "Recently played", Icon::Recent, 0, {}}};
    for (const auto& console : consoles()) {
        places_.push_back({std::string(console.key), std::string(console.name), console.icon,
                           console.handheld ? 2 : 1, console.tierLabel()});
    }
    for (auto& place : places_) {
        place.count = static_cast<std::size_t>(
            std::ranges::count_if(items_, [&](const Item& i) { return inPlace(i, place.id); }));
    }
    if (std::ranges::find(places_, settings_.place, &PlaceRow::id) == places_.end()) {
        settings_.place = kAll;
    }
    // A console without games is hidden, unless the player is in it.
    std::erase_if(places_, [&](const PlaceRow& place) {
        return place.group > 0 && place.count == 0 && place.id != settings_.place;
    });
}

void View::rebuildShown() {
    // GCC 13 takes an optional copied here for one that isn't set, so: past the end for none.
    const std::size_t keep =
        selected_ && *selected_ < shown_.size() ? shown_[*selected_] : items_.size();
    shown_.clear();
    selected_.reset();
    elsewhere_ = 0;
    std::string query = matchKey(query_);
    while (query.ends_with(' ')) query.pop_back();
    while (query.starts_with(' ')) query.erase(0, 1);
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (!query.empty() && items_[i].key.find(query) == std::string::npos) continue;
        if (inPlace(items_[i], settings_.place))
            shown_.push_back(i);
        else
            ++elsewhere_;
    }
    const auto sort = settings_.place == kRecent ? config::LibrarySort::Played : settings_.sort;
    // The first number orders the games, and their names those that have the same.
    const auto rank = [&](const Item& item) -> std::int64_t {
        switch (sort) {
        case config::LibrarySort::Played: return -item.record.lastPlayed;
        case config::LibrarySort::Year:
            return item.media.details.released > 0 ? item.media.details.released / 10000 : 9999;
        case config::LibrarySort::Rating: return -std::lround(item.media.details.rating * 1000);
        case config::LibrarySort::Name: break;
        }
        return 0;
    };
    std::ranges::sort(shown_, [&](std::size_t a, std::size_t b) {
        const Item &x = items_[a], &y = items_[b];
        const auto rx = rank(x), ry = rank(y);
        return std::tie(rx, x.key, x.path) < std::tie(ry, y.key, y.path);
    });
    if (const auto it = std::ranges::find(shown_, keep); it != shown_.end()) {
        selected_ = static_cast<std::size_t>(it - shown_.begin());
    }
}

const Item* View::selected() const {
    return selected_ && *selected_ < shown_.size() ? &items_[shown_[*selected_]] : nullptr;
}

std::vector<std::string> View::shownTitles() const {
    std::vector<std::string> out;
    for (const auto i : shown_) out.push_back(items_[i].title);
    return out;
}

std::string View::detailLine(const Item& item) const {
    if (settings_.place == kAll || settings_.place == kFavourites || settings_.place == kRecent) {
        const auto* console = ui::console(item.console);
        return console ? std::string(console->name) : "Unknown console";
    }
    const auto& details = item.media.details;
    std::string out;
    if (details.released > 0) out = std::to_string(details.released / 10000);
    if (const auto genre = firstGenre(details.genre); !genre.empty()) {
        if (!out.empty()) out += " · ";
        out += genre;
    }
    return out;
}

std::string View::statusLine() const {
    std::string out;
    if (settings_.folders.empty() && items_.empty()) {
        out = "No folders added";
    } else {
        out = shown_.size() == 1 ? "1 game" : std::format("{} games", shown_.size());
        if (const auto* item = selected()) out += std::format(" · “{}” selected", item->title);
    }
    if (scanning_) {
        out += found_ > 0 ? std::format(" · Looking for games: {} found", found_)
                          : " · Looking for games…";
    }
    return out;
}

// --- Which screen --------------------------------------------------------------------------------

void View::showLibrary() {
    const bool leftGame = std::exchange(pauseMenu_, false);
    settingsOpen_ = getOpen_ = false;
    popup_ = Popup::None;
    held_ = {};
    focusGrid();
    // Leaving a game: its tile is the selected one, if it is in the list.
    if (leftGame && paused_) {
        for (std::size_t i = 0; i < shown_.size(); ++i) {
            if (items_[shown_[i]].path == paused_->path) select(i);
        }
    }
    changed();
}

void View::showPauseMenu() {
    pauseMenu_ = true;
    settingsOpen_ = getOpen_ = false;
    popup_ = Popup::None;
    held_ = {};
    focus_ = {Act::PauseItem, 0};
    changed();
}

void View::ask(Prompt prompt) {
    if (prompt.buttons.empty()) prompt.buttons.push_back({"OK", {}});
    if (!prompt_) focusBefore_ = focus_;
    focus_ = {Act::PromptButton, prompt.stacked ? 0 : prompt.buttons.size() - 1};
    prompt_ = std::move(prompt);
    popup_ = Popup::None;
    changed();
}

void View::dismissPrompt() {
    if (!prompt_) return;
    prompt_.reset();
    focus_ = focusBefore_;
    changed();
}

bool View::modal() const {
    return prompt_ || pauseMenu_ || settingsOpen_ || getOpen_ || popup_ != Popup::None;
}

std::string_view View::screenName() const {
    if (prompt_) return "question";
    if (popup_ == Popup::Places) return "places";
    if (getOpen_) return "get media";
    if (settingsOpen_) return "settings";
    return pauseMenu_ ? "pause menu" : "games";
}

void View::escapeModal() {
    if (prompt_) {
        // Esc never picks an answer that does something.
        dismissPrompt();
        return;
    } else if (popup_ != Popup::None) {
        popup_ = Popup::None;
        focus_ = focusBefore_;
    } else if (settingsOpen_) {
        activate({Act::CloseSettings});
    } else if (getOpen_) {
        activate({Act::CancelGet});
    } else if (pauseMenu_ && actions_.resume) {
        actions_.resume();
    }
    changed();
}

void View::answerPrompt(std::size_t index) {
    if (!prompt_ || index >= prompt_->buttons.size()) return;
    const auto action = std::move(prompt_->buttons[index].action);
    dismissPrompt();
    if (action) action();
}

// --- Doing things --------------------------------------------------------------------------------

void View::focusGrid() { focus_ = {Act::Tile, 0}; }

void View::setPlace(const std::string& id) {
    settings_.place = id;
    query_.clear();
    selected_.reset();
    scroll_ = 0;
    revealSide_ = true;
    rebuildPlaces(); // the console left behind may have no games
    rebuildShown();
    changed();
}

void View::stepPlace(int by) {
    const auto it = std::ranges::find(places_, settings_.place, &PlaceRow::id);
    const auto at = static_cast<int>(it - places_.begin());
    const int to = std::clamp(at + by, 0, static_cast<int>(places_.size()) - 1);
    if (to != at) setPlace(std::string(places_[static_cast<std::size_t>(to)].id));
}

void View::select(std::optional<std::size_t> index) {
    if (index && *index >= shown_.size()) index.reset();
    if (index != selected_) detailsScroll_ = 0;
    selected_ = index;
    reveal_ = index.has_value();
    changed();
}

void View::scrollTo(std::size_t index) {
    const float top = static_cast<float>(index / columns_) * (rowHeight_ + xx::space4);
    // The first row shows the space above it too.
    if (top - scroll_ < 0) scroll_ = top;
    if (top + rowHeight_ + 2 * xx::space12 - scroll_ > content_.h) {
        scroll_ = top + rowHeight_ + 2 * xx::space12 - content_.h;
    }
    clampScroll();
}

void View::clampScroll() {
    scroll_ = std::clamp(scroll_, 0.0f, std::max(gridHeight_ - content_.h, 0.0f));
    sideScroll_ = std::clamp(sideScroll_, 0.0f, std::max(sideHeight_ - sideBody_.h, 0.0f));
    detailsScroll_ = std::clamp(detailsScroll_, 0.0f, std::max(detailsHeight_ - details_.h, 0.0f));
}

void View::play(std::size_t index) {
    if (index >= shown_.size() || !actions_.play) return;
    const Item item = items_[shown_[index]]; // a copy: playing it can change the list
    if (item.local) {
        actions_.play(item);
        return;
    }
    ask({"Download this game?",
         std::format("“{}” isn’t on this computer yet. Downloading it can take a while, and "
                     "retroZ waits until it is here.",
                     item.title),
         {{"Cancel", {}}, {"Download and play", [this, item] { actions_.play(item); }}}});
}

void View::toggleFavourite() {
    const auto* item = selected();
    if (!item || !actions_.setFavourite) return;
    const Item copy = *item;
    actions_.setFavourite(copy, !copy.record.favourite);
}

void View::jumpToLetter(std::string_view letter) {
    const std::string wanted = matchKey(letter);
    if (wanted.empty() || wanted == " ") return;
    const std::size_t from = selected_ ? *selected_ + 1 : 0;
    for (std::size_t i = 0; i < shown_.size(); ++i) {
        const std::size_t at = (from + i) % shown_.size();
        if (items_[shown_[at]].key.starts_with(wanted)) {
            select(at);
            return;
        }
    }
}

void View::openPopup(Popup popup) {
    if (popup_ == popup) {
        escapeModal();
        return;
    }
    focusBefore_ = focus_;
    popup_ = popup;
    std::size_t at = static_cast<std::size_t>(settings_.sort);
    if (popup == Popup::Videos) at = static_cast<std::size_t>(settings_.videos);
    if (popup == Popup::Places) {
        at = static_cast<std::size_t>(std::ranges::find(places_, settings_.place, &PlaceRow::id) -
                                      places_.begin());
    }
    if (popup == Popup::GetConsole) {
        const auto rows = consolesToGet();
        const auto it =
            std::ranges::find(rows, get_.console, [](const auto* row) { return row->id; });
        at = it == rows.end() ? 0 : static_cast<std::size_t>(it - rows.begin()) + 1;
    }
    focus_ = {Act::PopupItem, at};
    changed();
}

void View::choosePopupItem(std::size_t index) {
    const Popup popup = std::exchange(popup_, Popup::None);
    focus_ = focusBefore_;
    changed();
    if (popup == Popup::Sort) {
        settings_.sort = static_cast<config::LibrarySort>(index);
        rebuildShown();
        reveal_ = selected_.has_value();
    } else if (popup == Popup::Videos) {
        settings_.videos = static_cast<config::LibraryVideos>(index);
    } else if (popup == Popup::GetConsole) {
        const auto rows = consolesToGet();
        get_.console = index > 0 && index <= rows.size() ? rows[index - 1]->id : std::string();
    } else if (index < places_.size()) {
        setPlace(std::string(places_[index].id));
        focusGrid();
    } else {
        activate({index == places_.size() ? Act::Settings : Act::Classic});
    }
}

void View::choosePauseItem(std::size_t index) {
    const auto run = [](const std::function<void()>& action) {
        if (action) action();
    };
    switch (index) {
    case 0: run(actions_.resume); break;
    case 1: run(actions_.saveState); break;
    case 2: run(actions_.loadState); break;
    case 3:
        ask({"Reset the game?",
             "It starts again from the beginning. What you haven’t saved is lost.",
             {{"Cancel", {}}, {"Reset", actions_.reset}}});
        break;
    case 4: run(actions_.classicMenus); break;
    case 5: showLibrary(); break;
    default: break;
    }
}

void View::activate(Id id) {
    const auto run = [](const std::function<void()>& action) {
        if (action) action();
    };
    changed();
    switch (id.act) {
    case Act::Place:
        if (id.index < places_.size()) setPlace(std::string(places_[id.index].id));
        break;
    case Act::Settings:
        focusBefore_ = focus_;
        settingsOpen_ = true;
        focus_ = {Act::CloseSettings};
        run(actions_.checkScraper);
        break;
    case Act::CloseSettings:
        settingsOpen_ = false;
        focusGrid();
        break;
    case Act::Classic: run(actions_.classicMenus); break;
    case Act::DataFolder: run(actions_.showDataFolder); break;
    case Act::PlacePicker: openPopup(Popup::Places); break;
    case Act::Sort: openPopup(Popup::Sort); break;
    case Act::Videos: openPopup(Popup::Videos); break;
    case Act::Details:
        settings_.details = !settings_.details;
        if (!selected_ && !shown_.empty()) selected_ = 0;
        reveal_ = true;
        break;
    case Act::Search: focus_ = {Act::Search}; break;
    case Act::ClearSearch:
        query_.clear();
        rebuildShown();
        break;
    case Act::Tile: select(id.index); break;
    case Act::Play:
        if (selected_) play(*selected_);
        break;
    case Act::Favourite: toggleFavourite(); break;
    case Act::AddFolder: run(actions_.addFolder); break;
    case Act::OpenGame: run(actions_.openGame); break;
    case Act::Scan: run(actions_.scan); break;
    case Act::SearchAll: {
        const std::string query = query_;
        setPlace(std::string(kAll));
        query_ = query;
        rebuildShown();
        break;
    }
    case Act::Resume: run(actions_.resume); break;
    case Act::CloseGame:
        ask({"Close the game?",
             paused_ ? std::format("“{}” is still running. Its battery save is written, but "
                                   "anything since your last save or saved state is lost.",
                                   paused_->title)
                     : "",
             {{"Cancel", {}}, {"Close game", actions_.closeGame}}});
        break;
    case Act::PopupItem: choosePopupItem(id.index); break;
    case Act::ClosePopup: escapeModal(); break;
    case Act::PauseItem: choosePauseItem(id.index); break;
    case Act::RemoveFolder:
        if (id.index < settings_.folders.size() && actions_.removeFolder) {
            actions_.removeFolder(std::string(settings_.folders[id.index]));
            focus_ = {Act::CloseSettings};
        }
        break;
    case Act::InterfaceSize:
        if (id.index < kInterfaceSizes.size()) {
            settings_.interfaceSize = kInterfaceSizes[id.index];
            reveal_ = true;
        }
        break;
    case Act::VideosFor: settings_.videos = static_cast<config::LibraryVideos>(id.index); break;
    case Act::VideoSound: settings_.videoSound = !settings_.videoSound; break;
    case Act::PromptButton: answerPrompt(id.index); break;
    case Act::GetMedia:
        run(actions_.checkScraper);
        if (!scraper_) {
            run(actions_.howToGetScraper);
            break;
        }
        settingsOpen_ = false;
        getOpen_ = true;
        get_.console = here().group > 0 && here().count > 0 ? here().id : std::string();
        focus_ = {Act::StartGet};
        break;
    case Act::GetConsole: openPopup(Popup::GetConsole); break;
    case Act::GetPictures: get_.pictures = !get_.pictures; break;
    case Act::GetVideos: get_.videos = !get_.videos; break;
    case Act::GetMissing: get_.onlyMissing = !get_.onlyMissing; break;
    case Act::CancelGet:
        getOpen_ = false;
        focusGrid();
        break;
    case Act::StartGet:
        if (toGet(get_).empty()) break;
        getOpen_ = false;
        focusGrid();
        if (actions_.getMedia) actions_.getMedia(get_);
        break;
    case Act::StopGetting:
        focusGrid();
        if (getting_ && !getting_->ended.empty())
            getting_.reset();
        else
            run(actions_.stopGetting);
        break;
    case Act::None:
    case Act::Nothing:
    case Act::TileSize:
    case Act::Scrollbar: break;
    }
}

// --- Keys ----------------------------------------------------------------------------------------

void View::moveFocus(int by, bool sidebarOnly) {
    std::vector<Id> ids;
    for (const auto& hit : hits_) {
        const bool side =
            hit.id.act == Act::Place || hit.id.act == Act::Settings || hit.id.act == Act::Classic;
        if (hit.focusable && (!sidebarOnly || side)) ids.push_back(hit.id);
    }
    if (ids.empty()) return;
    const auto it = std::ranges::find_if(ids, [&](Id id) {
        return id == focus_ || (id.act == Act::Tile && focus_.act == Act::Tile);
    });
    const auto count = static_cast<int>(ids.size());
    const int at = it == ids.end() ? (by > 0 ? -1 : count) : static_cast<int>(it - ids.begin());
    if (sidebarOnly && (at + by < 0 || at + by >= count)) return;
    focus_ = ids[static_cast<std::size_t>((at + by + count) % count)];
    revealSide_ = true;
    if (focus_.act == Act::Tile) {
        focusGrid();
        if (!selected_) select(0);
    }
}

void View::gridKey(Key key) {
    if (shown_.empty()) return;
    const std::size_t last = shown_.size() - 1;
    if (key == Key::Enter) {
        play(selected_.value_or(0));
        return;
    }
    if (!selected_) {
        select(key == Key::End ? last : 0);
        return;
    }
    const std::size_t at = *selected_;
    const auto rows = static_cast<std::size_t>(
        std::max(content_.h / std::max(rowHeight_ + xx::space4, 1.0f), 1.0f));
    const std::size_t page = rows * columns_;
    switch (key) {
    case Key::Left: select(at > 0 ? at - 1 : 0); break;
    case Key::Right: select(std::min(at + 1, last)); break;
    case Key::Up: select(at >= columns_ ? at - columns_ : at); break;
    case Key::Down:
        // The last row may be shorter.
        if (at / columns_ < last / columns_) select(std::min(at + columns_, last));
        break;
    case Key::Home: select(0); break;
    case Key::End: select(last); break;
    case Key::PageUp: select(at >= page ? at - page : at % columns_); break;
    case Key::PageDown:
        if (at / columns_ < last / columns_) select(std::min(at + page, last));
        break;
    default: break;
    }
}

void View::key(Key key) {
    keyboard_ = true;
    pointing_ = false;
    changed();
    if (modal()) {
        switch (key) {
        case Key::Escape: escapeModal(); break;
        case Key::Up:
        case Key::Left:
        case Key::BackTab: moveFocus(-1); break;
        case Key::Down:
        case Key::Right:
        case Key::Tab: moveFocus(1); break;
        case Key::Enter:
        case Key::Space: activate(focus_); break;
        default: break;
        }
        return;
    }
    switch (key) {
    case Key::Find: focus_ = {Act::Search}; return;
    case Key::Favourite: toggleFavourite(); return;
    case Key::PreviousPlace: stepPlace(-1); return;
    case Key::NextPlace: stepPlace(1); return;
    case Key::Tab: moveFocus(1); return;
    case Key::BackTab: moveFocus(-1); return;
    default: break;
    }
    if (focus_.act == Act::Search) {
        if (key == Key::Backspace && !query_.empty()) {
            do query_.pop_back();
            while (!query_.empty() && (static_cast<unsigned char>(query_.back()) & 0xC0u) == 0x80u);
            // That took the bytes after a letter's first: take the first too.
            if (!query_.empty() && static_cast<unsigned char>(query_.back()) >= 0xC0u) {
                query_.pop_back();
            }
            scroll_ = 0;
            rebuildShown();
        } else if (key == Key::Escape) {
            query_.clear();
            rebuildShown();
            focusGrid();
        } else if ((key == Key::Down || key == Key::Enter) && !shown_.empty()) {
            focusGrid();
            select(0);
        }
        return;
    }
    if (focus_.act == Act::Tile) {
        if (key == Key::Escape && !query_.empty()) {
            query_.clear();
            rebuildShown();
            reveal_ = true;
            return;
        }
        gridKey(key);
        return;
    }
    if (key == Key::Enter || key == Key::Space) {
        activate(focus_);
        return;
    }
    const bool side =
        focus_.act == Act::Place || focus_.act == Act::Settings || focus_.act == Act::Classic;
    if (focus_.act == Act::TileSize && (key == Key::Left || key == Key::Right)) {
        settings_.tileSize =
            std::clamp(settings_.tileSize + (key == Key::Left ? -12 : 12), 140, 320);
        reveal_ = true;
    } else if (side && (key == Key::Up || key == Key::Down)) {
        moveFocus(key == Key::Up ? -1 : 1, true);
    } else if (key == Key::Escape || key == Key::Down || (side && key == Key::Right)) {
        focusGrid();
        if (!selected_) select(0);
    }
}

void View::text(std::string_view utf8) {
    if (utf8.empty() || modal()) return;
    if (focus_.act == Act::Search) {
        query_ += utf8;
        scroll_ = 0;
        rebuildShown();
        changed();
    } else if (utf8 != " " && (focus_.act == Act::Tile || focus_.act == Act::Place)) {
        keyboard_ = true;
        focusGrid();
        jumpToLetter(utf8);
    }
}

// --- The mouse -----------------------------------------------------------------------------------

View::Id View::hitAt(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (contains(it->box, x, y)) return it->id;
    }
    return {};
}

void View::mouseMoved(float x, float y) {
    mouseX_ = x / scale_;
    mouseY_ = y / scale_;
    if (!std::exchange(pointing_, true)) changed();
    if (held_.act == Act::Scrollbar || held_.act == Act::TileSize) {
        dragTo(mouseX_, mouseY_);
        return;
    }
    const Id id = hitAt(mouseX_, mouseY_);
    if (id == hover_) return;
    hover_ = id;
    // In a menu, the row under the mouse is the one Enter takes.
    if (id.act == Act::PopupItem || id.act == Act::PauseItem) focus_ = id;
    changed();
}

void View::mouseLeft() {
    if (held_.act != Act::None) return; // still dragging
    mouseX_ = mouseY_ = -1;
    if (hover_ == Id{}) return;
    hover_ = {};
    changed();
}

void View::mousePressed(int clicks) {
    keyboard_ = false;
    changed();
    held_ = hitAt(mouseX_, mouseY_);
    switch (held_.act) {
    case Act::Tile:
        focusGrid();
        // A second click on the same game plays it; on another it selects that one.
        if (clicks >= 2 && clicks % 2 == 0 && selected_ == held_.index) {
            held_ = {};
            play(*selected_);
        } else {
            select(held_.index);
        }
        break;
    case Act::Search: focus_ = held_; break;
    case Act::Scrollbar:
        grab_ = contains(scrollThumb_, scrollThumb_.x, mouseY_) ? mouseY_ - scrollThumb_.y
                                                                : scrollThumb_.h / 2;
        dragTo(mouseX_, mouseY_);
        break;
    case Act::TileSize: dragTo(mouseX_, mouseY_); break;
    case Act::None:
        // Beside everything: the keyboard goes back to the grid.
        if (!modal()) focusGrid();
        break;
    default: break;
    }
}

void View::mouseReleased() {
    const Id id = std::exchange(held_, Id{});
    hover_ = hitAt(mouseX_, mouseY_);
    changed();
    if (id.act == Act::Tile || id.act == Act::Search || id.act == Act::Scrollbar ||
        id.act == Act::TileSize) {
        return; // done when the button went down
    }
    if (id.act != Act::None && id == hover_) activate(id);
}

void View::dragTo(float x, float y) {
    if (held_.act == Act::TileSize) {
        const float t =
            std::clamp((x - slider_.x - 8) / std::max(slider_.w - 16, 1.0f), 0.0f, 1.0f);
        settings_.tileSize = 140 + static_cast<int>(std::lround(t * 180));
        reveal_ = selected_.has_value();
    } else {
        const float track = content_.h - scrollThumb_.h;
        if (track > 0) {
            scroll_ = (y - grab_ - content_.y) / track * (gridHeight_ - content_.h);
            clampScroll();
        }
    }
    changed();
}

void View::wheel(float steps) {
    if (modal()) return;
    const float by = -steps * kWheelStep;
    if (!narrow_ && mouseX_ >= 0 && mouseX_ < panel_.x)
        sideScroll_ += by;
    else if (contains(details_, mouseX_, mouseY_))
        detailsScroll_ += by;
    else
        scroll_ += by;
    clampScroll();
    changed();
}

} // namespace retroz::library::ui
