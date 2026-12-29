// The library in the application's window: turns SDL's events into the view's, keeps the shelf
// going, asks for folders and files with the system's dialogs, and draws.
#pragma once

#include "config/Settings.h"
#include "library/History.h"
#include "library/Scraper.h"
#include "library/Shelf.h"
#include "library/Videos.h"
#include "library/ui/View.h"
#include "video/PlanarPresenter.h"
#include "video/Presenter.h"
#include "video/VulkanPresenter.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace retroz {

class LibraryScreen {
public:
    // What only the application can do.
    struct Actions {
        std::function<void(const std::filesystem::path&)> play;
        std::function<void()> classicMenus;
        std::function<void()> resume;
        std::function<void()> saveState;
        std::function<void()> loadState;
        std::function<void()> reset;
        std::function<void()> closeGame;
        std::function<void()> showDataFolder;
    };
    // `indexFile` is where the list of games is kept (empty: nowhere).
    LibraryScreen(config::Settings& settings, library::History& history,
                  std::filesystem::path indexFile, Actions actions,
                  std::filesystem::path portableRoot = {});
    ~LibraryScreen();

    void scan() { shelf_.scan(); }
    // The history changed: a game was started or left.
    void recordsChanged() { showItems(); }
    // The paused game, or none.
    void setPaused(const std::filesystem::path& game, std::string_view consoleKey,
                   std::string_view consoleName);
    void clearPaused() { view_.setPaused(std::nullopt); }

    // An event while the library or the pause menu is shown.
    void handleEvent(const SDL_Event& event, SDL_Window* window);
    // Call for every frame while it is shown: takes in what threads and dialogs came up with.
    void update();
    // Draws over what is in the window, which is black unless the pause menu is shown.
    void draw(SDL_Window* window, video::Presenter& presenter, int width, int height,
              video::VulkanPresenter* vulkan = nullptr);
    // Uploads the whole picture next time (the presenter showed something else).
    void redraw() {
        uploaded_ = false;
        displayedView_ = {};
    }
    // The library isn't shown any more: nothing plays. Call for every frame that it isn't.
    void hidden();
    // While a game is played, no further games are looked up.
    void setPlaying(bool playing) { scraper_.hold(playing); }

    void say(std::string title, std::string message);
    library::ui::View& view() { return view_; }
    library::Shelf& shelf() { return shelf_; }

private:
    struct Chosen; // by a system dialog
    void showItems();
    void openDialog(bool folder);
    void playVideos(SDL_Window* window);
    void drawVideos(int height, video::VulkanPresenter* vulkan);
    void getMedia(const library::ui::GetChoice& choice);
    void howToGetScraper();
    void updateGetting();

    config::Settings& settings_;
    library::Shelf shelf_;
    Actions actions_;
    SDL_Window* window_ = nullptr; // the dialogs' parent
    std::shared_ptr<Chosen> chosen_;
    library::ui::View view_;
    bool uploaded_ = false;
    std::string_view displayedView_;

    std::filesystem::path scraped_; // the folder for what Skyscraper finds
    library::Scraper scraper_;
    bool getting_ = false;
    bool replacing_ = false; // pictures that are there already are written again
    std::optional<library::ScrapeProgress> explain_; // how it ended, still to be explained

    std::unique_ptr<library::VideoSound> sound_;
    library::Videos videos_;
    std::optional<video::PlanarPresenter> planar_;
    struct Image {
        video::PlanarImage image;
        video::VulkanPresenter::Image vulkanImage;
        std::uint64_t revision = 0;
    };
    std::map<std::filesystem::path, Image> images_;
    bool still_ = false;
    std::uint64_t askedNs_ = 0; // when the system was last asked about motion
};

// The library's key for a key press, if it has one.
std::optional<library::ui::Key> libraryKeyFor(const SDL_KeyboardEvent& key);

} // namespace retroz
