// The library's screens: consoles in a sidebar and a grid of games, the pause menu, and the
// dialogs over them, in the look of the xxplorer design system (docs/library-plan.md).
//
// The view keeps what is shown and selected, takes keys and the mouse, and draws into a frame of
// its own. It doesn't know about windows, cores or threads: it asks for what it needs through
// Actions, so tests can drive it like the app does.
#pragma once

#include "config/Settings.h"
#include "library/History.h"
#include "library/Library.h"
#include "library/Media.h"
#include "library/ui/Consoles.h"
#include "library/ui/Pen.h"
#include "library/ui/Pictures.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::library::ui {

constexpr float kSidebarMinWidth = 720;

// A game in the library, with everything known about it.
struct Item {
    std::filesystem::path path;
    std::string console;
    bool local = true;
    std::string title;
    std::string key; // the title for sorting and searching (matchKey)
    GameMedia media;
    PlayRecord record;
};
Item makeItem(const Index& index, const Game& game, GameMedia media, PlayRecord record);

// Which pictures and videos the player wants looked up.
struct GetChoice {
    std::string console; // empty: every console
    bool pictures = true;
    bool videos = true;
    bool onlyMissing = true; // only games that don't have them
};

struct Actions {
    std::function<void(const Item&)> play;
    std::function<void(const Item&, bool)> setFavourite;
    std::function<void()> addFolder; // asks which
    std::function<void(const std::string&)> removeFolder;
    std::function<void()> scan;
    std::function<void()> openGame; // asks which
    std::function<void()> classicMenus;
    std::function<void()> showDataFolder;
    // For pictures and videos (library/Scraper.h). The view asks whether Skyscraper is there
    // whenever that matters; the answer is setScraper().
    std::function<void()> checkScraper;
    std::function<void()> howToGetScraper;
    std::function<void(const GetChoice&)> getMedia; // toGet() has the games
    std::function<void()> stopGetting;
    // For the paused game.
    std::function<void()> resume;
    std::function<void()> saveState;
    std::function<void()> loadState;
    std::function<void()> reset;
    std::function<void()> closeGame;
};

// A question or a message over the screen.
struct Prompt {
    struct Button {
        std::string label;
        std::function<void()> action; // may be empty: only closes the prompt
    };
    std::string title;
    std::string message;
    std::vector<Button> buttons; // the last is the main one
    bool stacked = false;        // buttons under each other, for a list of choices
};

enum class Key {
    Up,
    Down,
    Left,
    Right,
    Home,
    End,
    PageUp,
    PageDown,
    Enter,
    Space,
    Escape,
    Tab,
    BackTab,
    Backspace,
    // With Ctrl, or Cmd on a Mac
    Find,
    Favourite,
    PreviousPlace,
    NextPlace
};

class View {
public:
    View(config::Settings::Library& settings, Actions actions);

    // --- What there is to show ---
    void setItems(std::vector<Item> items); // keeps the place, selection and scroll position
    void setRecord(const GameKey& game, const PlayRecord& record);
    void setScanning(bool scanning, std::size_t found = 0);
    struct Paused {
        std::filesystem::path path;
        std::string title;
        std::string console; // its name
    };
    void setPaused(std::optional<Paused> game);
    // Whether Skyscraper is installed, and how far it is. Nothing: it isn't running.
    void setScraper(bool installed);
    struct Getting {
        std::size_t done = 0, total = 0;
        std::string console; // its name
        std::string title;   // of the game being looked up
        bool stopping = false;
        std::string ended; // how it ended, to be read and closed; empty while it runs
        bool operator==(const Getting&) const = default;
    };
    void setGetting(std::optional<Getting> getting);
    // The games `choice` is about. Those that are only in the cloud can't be looked up without
    // downloading them, and are left out.
    std::vector<const Item*> toGet(const GetChoice& choice, std::size_t* inCloud = nullptr) const;
    // How this system writes Ctrl+F.
    void setFindShortcut(std::string text);
    // The shortcuts the pause menu shows for its states.
    void setStateShortcuts(std::string save, std::string load);

    // --- Videos. They are drawn below the frame, which is see-through where one plays. ---
    // Whether they can play, and whether the system asks for less motion, which stops them.
    void setVideos(bool available, bool still);
    struct VideoWant {
        std::filesystem::path file;
        bool sound = false;
        bool operator==(const VideoWant&) const = default;
    };
    // What should play, as of the last drawing: the most important first.
    const std::vector<VideoWant>& videosWanted() const { return videosWanted_; }
    struct Playing {
        std::filesystem::path file;
        Size shape; // only its proportions matter
        bool operator==(const Playing&) const = default;
    };
    // What has a picture to show.
    void setPlaying(std::vector<Playing> playing);
    struct VideoSpot {
        std::filesystem::path file;
        RectF box; // in the frame's pixels
    };
    // Where the last drawing left room for them.
    const std::vector<VideoSpot>& videoSpots() const { return videoSpots_; }

    // --- Which screen ---
    void showLibrary();
    void showPauseMenu(); // over the game: the frame is see-through around it
    bool pauseMenu() const { return pauseMenu_; }
    void ask(Prompt prompt);
    bool asking() const { return prompt_.has_value(); }
    bool asking(std::string_view title) const { return prompt_ && prompt_->title == title; }
    void dismissPrompt();
    bool modal() const; // a dialog or menu is open
    std::string_view screenName() const;

    // --- Input. Positions are in the frame's pixels. ---
    void key(Key key);
    void text(std::string_view utf8);
    void mouseMoved(float x, float y);
    void mouseLeft();
    void mousePressed(int clicks);
    void mouseReleased();
    void wheel(float steps);

    // Draws if anything changed since the last call; returns whether it did. `scale` is the
    // screen's pixels per point; the interface size is applied to it.
    bool render(int width, int height, float scale);
    const video::Frame& frame() const { return frame_; }

    // --- For tests ---
    Pictures& pictures() { return pictures_; }
    std::string_view place() const { return settings_.place; }
    const Item* selected() const;
    std::vector<std::string> shownTitles() const;
    const std::string& query() const { return query_; }
    float scrollPosition() const { return scroll_; }
    // The middle of a control, in the frame's pixels: nullopt if it isn't on screen.
    enum class Act : std::uint8_t {
        None,
        Nothing, // takes the mouse and does nothing
        Place,
        Settings,
        Classic,
        PlacePicker,
        Sort,
        Videos,
        Details,
        Search,
        ClearSearch,
        Tile,
        Play,
        Favourite,
        AddFolder,
        OpenGame,
        Scan,
        SearchAll,
        TileSize,
        Scrollbar,
        Resume,
        CloseGame,
        PopupItem,
        ClosePopup,
        PauseItem,
        RemoveFolder,
        InterfaceSize,
        VideosFor,
        VideoSound,
        CloseSettings,
        DataFolder,
        PromptButton,
        GetMedia, // opens the dialog of the next ones
        GetConsole,
        GetPictures,
        GetVideos,
        GetMissing,
        CancelGet,
        StartGet,
        StopGetting // or closes what it says at the end
    };
    std::optional<std::pair<float, float>> find(Act act, std::size_t index = 0) const;

private:
    struct Id {
        Act act = Act::None;
        std::size_t index = 0;
        bool operator==(const Id&) const = default;
    };
    struct Hit {
        Id id;
        RectF box;
        bool focusable = false;
    };
    struct PlaceRow {
        std::string id;
        std::string name;
        Icon icon;
        int group; // 0 above the consoles, 1 consoles, 2 handhelds
        std::string_view tier;
        std::size_t count = 0;

        std::string summary() const;
    };
    enum class Popup { None, Sort, Videos, Places, GetConsole };
    enum class ButtonLook { Primary, Secondary, Outline, Ghost };

    void changed() { dirty_ = true; }

    // State (View.cpp)
    void rebuildPlaces();
    void rebuildShown(); // keeps the selection if it is still there
    bool inPlace(const Item& item, std::string_view place) const;
    void setPlace(const std::string& id);
    void stepPlace(int by);
    void select(std::optional<std::size_t> index);
    void scrollTo(std::size_t index);
    void clampScroll();
    void play(std::size_t index);
    void toggleFavourite();
    void jumpToLetter(std::string_view letter);
    void openPopup(Popup popup);
    void activate(Id id);
    void choosePopupItem(std::size_t index);
    void choosePauseItem(std::size_t index);
    void answerPrompt(std::size_t index);
    void escapeModal();
    void moveFocus(int by, bool sidebarOnly = false);
    void gridKey(Key key);
    void focusGrid();
    void dragTo(float x, float y);
    Id hitAt(float x, float y) const;
    std::string detailLine(const Item& item) const;
    std::string statusLine() const;

    // Drawing (ViewDraw.cpp)
    void layOut(float width, float height);
    void drawSidebar(Pen& pen);
    void drawHeader(Pen& pen);
    void drawGrid(Pen& pen);
    void drawTile(Pen& pen, std::size_t index, const RectF& box);
    // Which videos matter most.
    enum class Rank { Selected, Pointed, Other };
    void drawWell(Pen& pen, const Item& item, const RectF& box, bool badge, Rank rank);
    void chooseVideos();
    void drawPage(Pen& pen, const Item& item, const RectF& well);
    void drawEmpty(Pen& pen);
    void drawDetails(Pen& pen);
    void drawPausedBar(Pen& pen);
    void drawGettingBar(Pen& pen);
    void drawStatus(Pen& pen);
    void drawPopup(Pen& pen);
    void drawPauseMenu(Pen& pen);
    void drawSettings(Pen& pen);
    void drawGetMedia(Pen& pen);
    void drawPrompt(Pen& pen);
    RectF drawDialog(Pen& pen, float width, float height, bool dim = true);
    const PlaceRow& here() const;
    float snap(float v) const; // to the screen's pixels
    void hit(Id id, const RectF& box, bool focusable = true, const RectF* within = nullptr);
    bool hovered(Id id) const;
    bool focused(Id id) const;
    // Draws a button and returns its width.
    float button(Pen& pen, Id id, float x, float y, std::string_view label, ButtonLook look,
                 bool small = false);
    float buttonWidth(const Pen& pen, std::string_view label, bool small = false) const;
    void iconButton(Pen& pen, Id id, float x, float y, Icon icon, bool on = false);
    void selectBox(Pen& pen, Id id, const RectF& box, std::string_view label);
    void sideRow(Pen& pen, Id id, float y, Icon icon, std::string_view name, std::string_view count,
                 bool on, const RectF* within = nullptr);
    // One of a few choices, side by side. `chosen` is the index of the current one.
    float segments(Pen& pen, float x, float y, Act act, std::span<const std::string_view> labels,
                   std::size_t chosen);
    float segmentsWidth(const Pen& pen, std::span<const std::string_view> labels) const;
    void toggle(Pen& pen, Id id, float x, float y, std::string_view label, bool on);
    void checkbox(Pen& pen, Id id, float x, float y, std::string_view label, bool on);
    // The consoles that have games, for the dialog: "All consoles" and then their rows.
    std::vector<const PlaceRow*> consolesToGet() const;

    config::Settings::Library& settings_;
    Actions actions_;
    std::vector<Item> items_;
    std::vector<PlaceRow> places_;
    std::vector<std::size_t> shown_;      // of items_
    std::optional<std::size_t> selected_; // of shown_
    std::string query_;
    std::size_t elsewhere_ = 0; // matches in other places
    std::optional<Paused> paused_;
    std::optional<Prompt> prompt_;
    std::string findShortcut_ = "Ctrl+F";
    std::string saveShortcut_, loadShortcut_;
    bool scanning_ = false;
    std::size_t found_ = 0;
    bool videosAvailable_ = false, still_ = false;
    std::vector<Playing> playing_;
    std::vector<std::pair<Rank, std::filesystem::path>> videosSeen_; // in this drawing
    std::vector<VideoWant> videosWanted_;
    std::vector<VideoSpot> videoSpots_;
    bool pauseMenu_ = false;
    bool settingsOpen_ = false;
    bool getOpen_ = false;
    GetChoice get_;
    bool scraper_ = false;
    std::optional<Getting> getting_;
    Popup popup_ = Popup::None;

    Id focus_{Act::Tile, 0};       // Tile: the grid, whichever game is selected
    Id focusBefore_{Act::Tile, 0}; // a dialog or menu gives it back
    bool keyboard_ = false;        // the last input was a key: show the focus
    bool pointing_ = false;        // the mouse moved since the last key
    Id hover_;
    Id held_;        // under the mouse since its button went down
    float grab_ = 0; // where the scroll bar was grabbed
    float mouseX_ = -1, mouseY_ = -1;

    // The layout, in the design's pixels
    float scale_ = 1;
    float width_ = 0, height_ = 0;
    bool narrow_ = false;
    RectF panel_, header_, content_, details_, pausedBar_, gettingBar_, status_, scrollThumb_,
        slider_, popupBox_, sideBody_;
    std::size_t columns_ = 1;
    float tileWidth_ = 0, rowHeight_ = 0, gridHeight_ = 0;
    float scroll_ = 0, sideScroll_ = 0, sideHeight_ = 0, detailsScroll_ = 0, detailsHeight_ = 0;
    bool reveal_ = false;     // scroll to the selected game at the next layout
    bool revealSide_ = false; // and the sidebar to the focused or chosen console

    std::vector<Hit> hits_; // back to front
    Fonts fonts_;
    Pictures pictures_;
    video::Frame frame_;
    bool dirty_ = true;
};

// "Today 09:14", "Yesterday 21:40", "18 Dec 2026", or "Never" for 0.
std::string playedText(std::int64_t when, std::int64_t now);

} // namespace retroz::library::ui
