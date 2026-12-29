#include "app/LibraryScreen.h"

#include "platform/Platform.h"
#include "platform/Program.h"
#include "systems/Systems.h"
#include "util/Log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <mutex>
#include <span>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
namespace ui = retroz::library::ui;

namespace retroz {
namespace {

// The pad's buttons do what they do in the classic menus.
std::optional<ui::Key> libraryKeyFor(SDL_GamepadButton button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return ui::Key::Up;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return ui::Key::Down;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return ui::Key::Left;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return ui::Key::Right;
    case SDL_GAMEPAD_BUTTON_EAST: return ui::Key::Enter;
    case SDL_GAMEPAD_BUTTON_SOUTH: return ui::Key::Escape;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ui::Key::PreviousPlace;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ui::Key::NextPlace;
    default: return std::nullopt;
    }
}

fs::path scrapedFolder(const fs::path& indexFile) {
    return indexFile.empty() ? fs::path() : indexFile.parent_path() / "skyscraper";
}

// How a shortcut is called in the pause menu.
std::string shortcutName(const input::Binding& binding) {
    if (binding.kind == input::Binding::Kind::None) return {};
    if (binding.kind == input::Binding::Kind::Key) {
        const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(binding.code));
        return name ? name : "";
    }
    return binding.shortName();
}

// The sound of the selected game's video, on the default device while there is any.
class VideoSpeaker final : public library::VideoSound {
public:
    explicit VideoSpeaker(const config::Settings& settings) : settings_(settings) {}
    ~VideoSpeaker() override { stop(); }
    double queued() override {
        if (!stream_) return 0;
        return SDL_GetAudioStreamQueued(stream_) / (2.0 * sizeof(float) * rate_);
    }
    void play(std::span<const float> samples, int rate) override {
        if (failed_ || rate <= 0) return;
        if (stream_ && rate != rate_) stop();
        if (!stream_) {
            const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, rate};
            stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr,
                                                nullptr);
            if (!stream_) {
                log::warn("Videos: no sound: {}", SDL_GetError());
                failed_ = true;
                return;
            }
            rate_ = rate;
            SDL_ResumeAudioStreamDevice(stream_);
        }
        const auto& sound = settings_.sound;
        SDL_SetAudioStreamGain(stream_,
                               sound.enabled ? static_cast<float>(sound.volume) / 100.0f : 0.0f);
        SDL_PutAudioStreamData(stream_, samples.data(), static_cast<int>(samples.size_bytes()));
    }
    void stop() override {
        if (stream_) SDL_DestroyAudioStream(std::exchange(stream_, nullptr));
    }

private:
    const config::Settings& settings_;
    SDL_AudioStream* stream_ = nullptr;
    int rate_ = 1;
    bool failed_ = false;
};

} // namespace

// Filled in by the dialogs' callback, which may come from another thread, and after the library
// is gone.
struct LibraryScreen::Chosen {
    std::mutex mutex;
    std::optional<fs::path> folder, game;
    std::string error;
};

std::optional<ui::Key> libraryKeyFor(const SDL_KeyboardEvent& key) {
    const bool command =
        (key.mod & (platform::currentOs() == platform::Os::MacOS ? SDL_KMOD_GUI : SDL_KMOD_CTRL)) !=
        0;
    if (command) {
        switch (key.key) {
        case SDLK_F: return ui::Key::Find;
        case SDLK_D: return ui::Key::Favourite;
        case SDLK_UP: return ui::Key::PreviousPlace;
        case SDLK_DOWN: return ui::Key::NextPlace;
        default: return std::nullopt;
        }
    }
    if ((key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT)) != 0) return std::nullopt;
    const bool digits = (key.mod & SDL_KMOD_NUM) != 0; // the keypad types them
    switch (key.key) {
    case SDLK_UP: return ui::Key::Up;
    case SDLK_DOWN: return ui::Key::Down;
    case SDLK_LEFT: return ui::Key::Left;
    case SDLK_RIGHT: return ui::Key::Right;
    case SDLK_HOME: return ui::Key::Home;
    case SDLK_END: return ui::Key::End;
    case SDLK_PAGEUP: return ui::Key::PageUp;
    case SDLK_PAGEDOWN: return ui::Key::PageDown;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return ui::Key::Enter;
    case SDLK_SPACE: return ui::Key::Space;
    case SDLK_ESCAPE: return ui::Key::Escape;
    case SDLK_BACKSPACE: return ui::Key::Backspace;
    case SDLK_TAB: return (key.mod & SDL_KMOD_SHIFT) != 0 ? ui::Key::BackTab : ui::Key::Tab;
    default: break;
    }
    if (digits) return std::nullopt;
    switch (key.key) {
    case SDLK_KP_8: return ui::Key::Up;
    case SDLK_KP_2: return ui::Key::Down;
    case SDLK_KP_4: return ui::Key::Left;
    case SDLK_KP_6: return ui::Key::Right;
    case SDLK_KP_7: return ui::Key::Home;
    case SDLK_KP_1: return ui::Key::End;
    case SDLK_KP_9: return ui::Key::PageUp;
    case SDLK_KP_3: return ui::Key::PageDown;
    default: return std::nullopt;
    }
}

LibraryScreen::LibraryScreen(config::Settings& settings, library::History& history,
                             fs::path indexFile, Actions actions, fs::path portableRoot)
    : settings_(settings),
      shelf_(settings.library.folders, history, indexFile, library::defaultEsDeFolder(),
             scrapedFolder(indexFile), std::move(portableRoot)),
      actions_(std::move(actions)), chosen_(std::make_shared<Chosen>()),
      view_(settings.library,
            [this] {
                ui::Actions a;
                a.play = [this](const ui::Item& item) {
                    hidden(); // starting a game takes all there is
                    actions_.play(item.path);
                };
                a.setFavourite = [this](const ui::Item& item, bool on) {
                    auto& records = shelf_.history();
                    const library::GameKey key(item.console, item.path);
                    records.setFavourite(key, on);
                    if (const auto error = records.save(); !error.empty()) log::warn("{}", error);
                    view_.setRecord(key, records.get(key));
                };
                a.addFolder = [this] { openDialog(true); };
                a.openGame = [this] { openDialog(false); };
                a.removeFolder = [this](const std::string& folder) {
                    shelf_.remove(folder);
                    showItems();
                };
                a.scan = [this] { shelf_.scan(); };
                a.classicMenus = [this] { actions_.classicMenus(); };
                a.showDataFolder = actions_.showDataFolder;
                a.checkScraper = [this] {
                    view_.setScraper(!scraped_.empty() &&
                                     !platform::findSkyscraper(
                                          platform::pathFromUtf8(settings_.paths.skyscraper))
                                          .empty());
                };
                a.howToGetScraper = [this] { howToGetScraper(); };
                a.getMedia = [this](const ui::GetChoice& choice) { getMedia(choice); };
                a.stopGetting = [this] { scraper_.stop(); };
                a.resume = [this] { actions_.resume(); };
                a.saveState = [this] { actions_.saveState(); };
                a.loadState = [this] { actions_.loadState(); };
                a.reset = [this] { actions_.reset(); };
                a.closeGame = [this] { actions_.closeGame(); };
                return a;
            }()),
      scraped_(scrapedFolder(indexFile)), sound_(std::make_unique<VideoSpeaker>(settings)),
      videos_(library::videoLibraries(), sound_.get()) {
    if constexpr (platform::currentOs() == platform::Os::MacOS) {
        view_.setFindShortcut("Cmd+F");
    }
    showItems();
}

LibraryScreen::~LibraryScreen() = default;

void LibraryScreen::showItems() {
    const auto& index = shelf_.index();
    std::vector<ui::Item> items;
    items.reserve(index.games.size());
    for (std::size_t i = 0; i < index.games.size(); ++i) {
        const auto& game = index.games[i];
        items.push_back(ui::makeItem(index, game, shelf_.media()[i],
                                     shelf_.history().get(library::GameKey(game))));
    }
    view_.setItems(std::move(items));
}

void LibraryScreen::setPaused(const fs::path& game, std::string_view consoleKey,
                              std::string_view consoleName) {
    std::string title = platform::pathToUtf8(systems::gameName(game));
    const auto& index = shelf_.index();
    for (std::size_t i = 0; i < index.games.size(); ++i) {
        if (index.pathOf(index.games[i]) != game) continue;
        const auto& name = shelf_.media()[i].details.name;
        title = name.empty() ? index.games[i].title() : name;
        break;
    }
    const auto* console = ui::console(consoleKey);
    view_.setPaused(ui::View::Paused{
        game, title, console ? std::string(console->name) : std::string(consoleName)});
    const auto shortcut = [&](config::Hotkey hotkey) {
        return shortcutName(settings_.hotkeys[static_cast<std::size_t>(hotkey)]);
    };
    view_.setStateShortcuts(shortcut(config::Hotkey::SaveState),
                            shortcut(config::Hotkey::LoadState));
}

void LibraryScreen::say(std::string title, std::string message) {
    view_.ask({std::move(title), std::move(message), {}});
}

void LibraryScreen::handleEvent(const SDL_Event& event, SDL_Window* window) {
    window_ = window;
    // The mouse is in points, and the view in pixels.
    float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
    if (density <= 0) density = 1;
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        view_.mouseMoved(event.motion.x * density, event.motion.y * density);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: view_.mouseLeft(); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button != SDL_BUTTON_LEFT) break;
        view_.mouseMoved(event.button.x * density, event.button.y * density);
        if (event.button.down)
            view_.mousePressed(event.button.clicks);
        else
            view_.mouseReleased();
        break;
    case SDL_EVENT_MOUSE_WHEEL: view_.wheel(event.wheel.y); break;
    case SDL_EVENT_KEY_DOWN:
        if (const auto key = libraryKeyFor(event.key)) {
            const bool moves = *key <= ui::Key::PageDown || *key == ui::Key::Backspace ||
                               *key == ui::Key::Tab || *key == ui::Key::BackTab ||
                               *key == ui::Key::PreviousPlace || *key == ui::Key::NextPlace;
            // Holding Enter must not play a game again and again.
            if (moves || !event.key.repeat) view_.key(*key);
        }
        break;
    case SDL_EVENT_TEXT_INPUT:
        if (event.text.text) view_.text(event.text.text);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (!settings_.gui.gamepadControlsGui) break;
        if (const auto key = libraryKeyFor(static_cast<SDL_GamepadButton>(event.gbutton.button))) {
            view_.key(*key);
        }
        break;
    default: break;
    }
}

void LibraryScreen::openDialog(bool folder) {
    struct Request {
        std::shared_ptr<Chosen> chosen;
        bool folder;
    };
    const auto answer = [](void* data, const char* const* files, int) {
        const std::unique_ptr<Request> request(static_cast<Request*>(data));
        const std::lock_guard lock(request->chosen->mutex);
        if (!files) {
            request->chosen->error = SDL_GetError();
        } else if (*files) { // null: cancelled
            auto& to = request->folder ? request->chosen->folder : request->chosen->game;
            to = platform::pathFromUtf8(*files);
        }
    };
    auto request = std::make_unique<Request>(Request{chosen_, folder});
    const std::string start = settings_.load.dir;
    const char* where = start.empty() ? nullptr : start.c_str();
    if (folder)
        SDL_ShowOpenFolderDialog(answer, request.release(), window_, where, false);
    else
        SDL_ShowOpenFileDialog(answer, request.release(), window_, nullptr, 0, where, false);
}

// --- Pictures and videos -------------------------------------------------------------------------

void LibraryScreen::howToGetScraper() {
    constexpr std::string_view kPage =
        "https://github.com/Gemba/skyscraper#-how-to-install-skyscraper";
    std::string how = "Skyscraper is a free program that looks games up at ScreenScraper, a "
                      "database made by players. It is a separate program, so retroZ doesn’t come "
                      "with it. ";
    if (!settings_.paths.skyscraper.empty()) {
        how = std::format("retroz.cfg says it is at {}, where there is no program. ",
                          settings_.paths.skyscraper);
    } else if constexpr (platform::currentOs() == platform::Os::Linux) {
        how += "Download its AppImage, allow it to run, and put it in the folder .local/bin in "
               "your home folder. ";
    } else {
        how += "Its page says how to build it, as there is nothing ready to download for this "
               "system. ";
    }
    how += "If it is somewhere retroZ doesn’t look, write its path as skyscraper under [paths] in "
           "retroz.cfg.";
    view_.ask({"Skyscraper isn’t installed",
               how,
               {{"Close", {}}, {"Open its page", [kPage] {
                                    if (!SDL_OpenURL(kPage.data())) {
                                        log::warn("Could not open {}: {}", kPage, SDL_GetError());
                                    }
                                }}}});
}

void LibraryScreen::getMedia(const ui::GetChoice& choice) {
    library::ScrapeOrder order;
    order.program = platform::findSkyscraper(platform::pathFromUtf8(settings_.paths.skyscraper));
    if (order.program.empty() || scraped_.empty()) {
        howToGetScraper();
        return;
    }
    order.folder = scraped_;
    order.pictures = choice.pictures;
    order.videos = choice.videos;
    for (const auto* item : view_.toGet(choice)) {
        order.games.push_back({item->console, item->path, item->title});
    }
    scraper_.start(std::move(order));
    getting_ = true;
    replacing_ = !choice.onlyMissing;
    explain_.reset();
    updateGetting();
}

void LibraryScreen::updateGetting() {
    if (scraper_.takeResults()) {
        shelf_.findPictures();
        if (replacing_) view_.pictures().forget();
    }
    if (getting_) {
        const auto now = scraper_.progress();
        const auto* console = ui::console(now.console);
        ui::View::Getting shown{
            now.done,  now.total,    console ? std::string(console->name) : std::string(),
            now.title, now.stopping, {}};
        if (!now.running) {
            getting_ = false;
            shown.ended = library::describe(now).line;
            explain_ = now;
        }
        view_.setGetting(std::move(shown));
    }
    // What needs an explanation waits until nothing else is asked.
    if (explain_ && !view_.modal()) {
        auto report = library::describe(*explain_);
        explain_.reset();
        if (!report.message.empty()) say(std::move(report.title), std::move(report.message));
    }
}

void LibraryScreen::update() {
    std::optional<fs::path> folder, game;
    std::string error;
    {
        const std::lock_guard lock(chosen_->mutex);
        folder = std::exchange(chosen_->folder, std::nullopt);
        game = std::exchange(chosen_->game, std::nullopt);
        error = std::exchange(chosen_->error, {});
    }
    if (!error.empty()) {
        log::warn("File dialog: {}", error);
        say("The file dialog didn’t open",
            std::format("{}. You can drop a game on the window, or add the folder to retroz.cfg.",
                        error));
    }
    if (folder) {
        log::info("Library: added {}", platform::pathToUtf8(*folder));
        shelf_.add(*folder);
        showItems();
    }
    if (game) actions_.play(*game);
    if (shelf_.poll()) showItems();
    view_.setScanning(shelf_.scanning(), shelf_.found());
    updateGetting();
}

void LibraryScreen::draw(SDL_Window* window, video::Presenter& presenter, int width, int height,
                         video::VulkanPresenter* vulkan) {
    window_ = window;
    float scale = SDL_GetWindowDisplayScale(window);
    if (scale <= 0) scale = 1;
    bool drawn = view_.render(width, height, scale);
    // What to play follows from the drawing, and whether it has a picture yet changes it.
    playVideos(window);
    drawn = view_.render(width, height, scale) || drawn;
    if (drawn || !uploaded_) {
        if (vulkan)
            vulkan->upload(video::VulkanPresenter::Layer::Library, view_.frame());
        else
            presenter.upload(view_.frame());
        uploaded_ = true;
    }
    drawVideos(height, vulkan);
    if (vulkan)
        vulkan->draw(video::VulkanPresenter::Layer::Library, {0, 0, width, height}, true);
    else
        presenter.overlay(height, {0, 0, width, height});
    const auto screen = view_.screenName();
    if (drawn && screen != displayedView_) {
        displayedView_ = screen;
        log::debug("Library: drew {}", screen);
    }
}

void LibraryScreen::playVideos(SDL_Window* window) {
    const std::uint64_t now = SDL_GetTicksNS();
    if (askedNs_ == 0 || now - askedNs_ > 1'000'000'000) {
        askedNs_ = now;
        still_ = platform::reducedMotion();
    }
    view_.setVideos(videos_.available(), still_);
    constexpr auto kUnseen = SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED;
    std::vector<library::Videos::Want> wants;
    if ((SDL_GetWindowFlags(window) & kUnseen) == 0) {
        for (const auto& want : view_.videosWanted()) wants.push_back({want.file, want.sound});
    }
    videos_.update(wants, now);
    std::vector<ui::View::Playing> playing;
    for (const auto& video : videos_.playing()) {
        const auto& picture = *video.picture;
        playing.push_back(
            {video.file,
             {std::max(static_cast<int>(std::lround(picture.width * picture.pixelAspect)), 1),
              picture.height}});
    }
    view_.setPlaying(std::move(playing));
}

void LibraryScreen::drawVideos(int height, video::VulkanPresenter* vulkan) {
    const auto& playing = videos_.playing();
    std::erase_if(images_, [&](const auto& entry) {
        return std::ranges::find(playing, entry.first, &library::Videos::Playing::file) ==
               playing.end();
    });
    if (playing.empty()) return;
    if (!vulkan && !planar_) planar_.emplace();
    for (const auto& video : playing) {
        auto& to = images_[video.file];
        if (std::exchange(to.revision, video.revision) == video.revision) continue;
        const auto& p = *video.picture;
        if (vulkan) {
            vulkan->uploadVideo(to.vulkanImage, p.width, p.height, p.planes[0].data(),
                                p.planes[1].data(), p.planes[2].data(), p.fullRange, p.bt709);
        } else {
            to.image.upload({p.width,
                             p.height,
                             {p.planes[0].data(), p.planes[1].data(), p.planes[2].data()},
                             p.fullRange,
                             p.bt709});
        }
    }
    for (const auto& spot : view_.videoSpots()) {
        const auto it = images_.find(spot.file);
        if (it == images_.end()) continue;
        const video::Rect rect{static_cast<int>(spot.box.x), static_cast<int>(spot.box.y),
                               static_cast<int>(spot.box.w), static_cast<int>(spot.box.h)};
        if (vulkan)
            vulkan->drawVideo(it->second.vulkanImage, rect);
        else
            planar_->draw(height, rect, it->second.image);
    }
}

void LibraryScreen::hidden() {
    displayedView_ = {};
    if (videos_.open() == 0 && images_.empty()) return;
    videos_.update({}, SDL_GetTicksNS());
    images_.clear();
}

} // namespace retroz
