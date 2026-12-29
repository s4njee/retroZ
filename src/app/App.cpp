#include "app/App.h"

#include "app/GameOpen.h"
#include "app/InGame.h"
#include "app/LibraryScreen.h"
#include "app/Lifecycle.h"
#include "app/Pacing.h"
#include "app/Version.h"
#include "audio/AudioOutput.h"
#include "audio/MicrophoneCapture.h"
#include "config/Settings.h"
#include "emu/CoreCatalog.h"
#include "emu/Netplay.h"
#include "emu/Session.h"
#include "gui/Gui.h"
#include "gui/Screen.h"
#include "gui/screens/SimpleScreens.h"
#include "input/InputManager.h"
#include "library/History.h"
#include "libretro/CoreOptions.h"
#include "platform/CrashReport.h"
#include "platform/ExternalLauncher.h"
#include "platform/Platform.h"
#include "platform/PowerEvents.h"
#include "platform/SharedSurface.h"
#include "systems/Bios.h"
#include "systems/DiscImage.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"
#include "video/AviWriter.h"
#include "video/Filters.h"
#include "video/HwRenderer.h"
#include "video/Presenter.h"
#include "video/ShaderPreset.h"
#include "video/Viewport.h"
#include "video/VulkanPost.h"
#include "video/VulkanPresenter.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace retroz {
namespace {

// ZSNES's GUI is 256x224; the default window is 3x that.
constexpr int kBaseWidth = 256;
constexpr int kTitleBarAllowance = 48; // points kept free for window decorations
constexpr int kBaseHeight = 224;

void showError(const Options& options, const std::string& message) {
    log::error("{}", message);
    if (options.frames == 0 && !options.headless) {
        // Players who double-clicked a ROM have no terminal to read; show a dialog too.
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppName, message.c_str(), nullptr);
    }
}

bool usesEden(const Options& options, const fs::path& path) {
    return !options.corePath && systems::isSwitchExtension(file::extensionLower(path));
}

std::optional<platform::EmulatorId> externalFallback(const Options& options,
                                                     const emu::ContentSelection& selection) {
    if (options.corePath || !selection.system) return std::nullopt;
    if (selection.system->id == systems::SystemId::PS2) return platform::EmulatorId::PCSX2;
    if (selection.system->id == systems::SystemId::N3DS) return platform::EmulatorId::Azahar;
    return std::nullopt;
}

std::string externalWindowOnly(platform::EmulatorId id) {
    return std::format("{} runs in its own window and does not support retroZ's "
                       "--headless, --frames or --hash options.",
                       platform::emulator(id).name);
}

const std::string& externalPath(platform::EmulatorId id, const config::Settings::Paths& paths) {
    if (id == platform::EmulatorId::PCSX2) return paths.pcsx2;
    if (id == platform::EmulatorId::Azahar) return paths.azahar;
    return paths.eden;
}

// SDL subsystems, window and GL context, released in reverse order.
struct SdlSession {
    bool sdlInitialized = false;
    SDL_Window* window = nullptr;
    SDL_Window* auxiliaryGl = nullptr;
    SDL_GLContext glContext = nullptr;

    SdlSession() = default;
    SdlSession(const SdlSession&) = delete;
    SdlSession& operator=(const SdlSession&) = delete;

    ~SdlSession() {
        if (glContext) SDL_GL_DestroyContext(glContext);
        if (auxiliaryGl) SDL_DestroyWindow(auxiliaryGl);
        if (window) SDL_DestroyWindow(window);
        if (sdlInitialized) SDL_Quit();
    }
};

void setGlAttributes() {
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    if constexpr (platform::currentOs() == platform::Os::MacOS) {
        // macOS only hands out 3.2+ core contexts as forward-compatible; 4.1 is its maximum.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    } else {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    }
}

const char* glString(GLenum name) {
    const auto* s = reinterpret_cast<const char*>(glGetString(name));
    return s ? s : "?";
}

void logStartupInfo(const fs::path& dataDir) {
    const int sdlVersion = SDL_GetVersion();
    log::info("{} {} on {}", kAppName, kVersion, platform::osName(platform::currentOs()));
    log::info("SDL {}.{}.{}", SDL_VERSIONNUM_MAJOR(sdlVersion), SDL_VERSIONNUM_MINOR(sdlVersion),
              SDL_VERSIONNUM_MICRO(sdlVersion));
    log::debug("Executable dir: {}", platform::pathToUtf8(platform::executableDir()));
    log::debug("User data dir:  {}", platform::pathToUtf8(dataDir));
    for (const auto& dir :
         platform::coreSearchPaths(platform::currentOs(), platform::executableDir(), dataDir)) {
        log::debug("Core search path: {}", platform::pathToUtf8(dir));
    }
}

double displayRefreshRate(SDL_Window* window) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    if (!mode) return 0.0;
    if (mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0) {
        return static_cast<double>(mode->refresh_rate_numerator) / mode->refresh_rate_denominator;
    }
    return mode->refresh_rate;
}

void fitWindowToDisplay(SDL_Window* window) {
    if constexpr (platform::currentOs() != platform::Os::Windows) return;
    if (SDL_GetWindowFlags(window) &
        (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))
        return;

    SDL_Rect usable{};
    int top = 0, left = 0, bottom = 0, right = 0;
    int x = 0, y = 0, width = 0, height = 0;
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &usable) ||
        !SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right) ||
        !SDL_GetWindowPosition(window, &x, &y) || !SDL_GetWindowSize(window, &width, &height))
        return;

    // SDL reports client coordinates on Windows. Leave room for the title bar and frame.
    const int maxWidth = usable.w - left - right;
    const int maxHeight = usable.h - top - bottom;
    if (maxWidth <= 0 || maxHeight <= 0) return;
    const int fittedWidth = std::min(width, maxWidth);
    const int fittedHeight = std::min(height, maxHeight);
    const int fittedX = std::clamp(x, usable.x + left, usable.x + usable.w - fittedWidth - right);
    const int fittedY = std::clamp(y, usable.y + top, usable.y + usable.h - fittedHeight - bottom);

    if ((fittedWidth != width || fittedHeight != height) &&
        !SDL_SetWindowSize(window, fittedWidth, fittedHeight)) {
        log::warn("Could not fit the window to the display: {}", SDL_GetError());
        return;
    }
    if ((fittedX != x || fittedY != y) && !SDL_SetWindowPosition(window, fittedX, fittedY)) {
        log::warn("Could not move the window into the display work area: {}", SDL_GetError());
    }
}

bool fullscreenShortcut(const SDL_KeyboardEvent& key) {
    if constexpr (platform::currentOs() == platform::Os::MacOS) {
        return key.scancode == SDL_SCANCODE_F && (key.mod & SDL_KMOD_GUI) &&
               (key.mod & SDL_KMOD_CTRL) && !(key.mod & (SDL_KMOD_ALT | SDL_KMOD_SHIFT));
    }
    return (key.scancode == SDL_SCANCODE_RETURN || key.scancode == SDL_SCANCODE_KP_ENTER) &&
           (key.mod & SDL_KMOD_ALT) && !(key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_SHIFT));
}

// Measures the real emulation speed over a window of time. Time spent paused (in the GUI)
// doesn't count.
struct SpeedMeter {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    Clock::time_point windowStart = start;
    Clock::time_point pausedAt{};
    Clock::duration pausedTotal{};
    bool paused = false;
    std::uint64_t frames = 0;
    std::uint64_t windowFrames = 0;

    void pause() {
        if (paused) return;
        paused = true;
        pausedAt = Clock::now();
    }
    void resume() {
        if (!paused) return;
        paused = false;
        pausedTotal += Clock::now() - pausedAt;
        windowStart = Clock::now();
        windowFrames = 0;
    }

    void frame() {
        if (paused) return;
        ++frames;
        ++windowFrames;
    }
    // Returns the fps over the window and starts a new one, if `period` has elapsed.
    std::optional<double> sample(std::chrono::seconds period) {
        if (paused) return std::nullopt;
        const auto now = Clock::now();
        const double seconds = std::chrono::duration<double>(now - windowStart).count();
        if (seconds < static_cast<double>(period.count())) return std::nullopt;
        const double fps = static_cast<double>(windowFrames) / seconds;
        windowStart = now;
        windowFrames = 0;
        return fps;
    }
    double average() const {
        const auto end = paused ? pausedAt : Clock::now();
        const double seconds = std::chrono::duration<double>(end - start - pausedTotal).count();
        return seconds > 0.0 ? static_cast<double>(frames) / seconds : 0.0;
    }
};

// Forwards the GUI's requests to the main loop.
struct GuiActions final : gui::GuiHost {
    bool browseFilesInBackground() const override {
        return platform::currentOs() == platform::Os::Windows;
    }
    std::function<void()> onResume, onQuit, onReset, onFullscreen, onMinimize, onSaveConfig,
        onSettingsChanged, onVideoModeChanged;
    std::function<bool(const fs::path&)> onLoad, onLinkSufami, superGameBoyFn;
    std::function<void(const fs::path&)> onToggleSuperGameBoy;
    std::function<void(const fs::path&, std::function<void()>)> onRequestGame;
    std::function<void(const fs::path&, systems::SystemId, std::function<void()>)> onRequestDisc;
    emu::CoreDownloads* downloads = nullptr;
    emu::CoreDownloads* coreDownloads() override { return downloads; }
    std::function<CoreOptions*()> coreOptionsFn;
    std::function<std::string()> coreNameFn;
    std::function<std::string_view(unsigned, unsigned)> inputLabelFn;
    std::function<void(const std::string&, const std::string&)> setCoreOptionFn;
    std::function<void()> onReloadGame;
    std::function<int()> stateSlotFn;
    std::function<void(int)> setStateSlotFn;
    std::function<void()> onSaveState, onLoadState;
    std::function<bool(gui::MovieAction, int, emu::MovieStart, bool)> onMovieAction;
    std::function<bool()> dumpingVideoFn;
    std::function<fs::path()> shaderDirFn;
    std::function<void(const fs::path&)> onLoadShader;
    std::function<void(std::size_t, float)> onShaderParameter;
    std::function<void()> onSaveShader;
    video::ShaderPreset* shader = nullptr;
    emu::Netplay* netplay = nullptr;
    std::function<void(bool, std::string_view, unsigned)> onStartNetplay;
    std::function<void()> onStopNetplay;
    std::string netplayError;
    bool netplayAvailable() const override { return netplay != nullptr; }
    bool netplayActive() const override { return netplay && netplay->active(); }
    std::string_view netplayStatus() const override {
        if (!netplayError.empty()) return netplayError;
        return netplay ? std::string_view(netplay->status()) : std::string_view{};
    }
    void startNetplay(bool host, std::string_view address, unsigned delay) override {
        onStartNetplay(host, address, delay);
    }
    void stopNetplay() override { onStopNetplay(); }
    fs::path shaderDirectory() override { return shaderDirFn(); }
    void loadShader(const fs::path& path) override { onLoadShader(path); }
    std::span<const video::ShaderParameter> shaderParameters() override {
        return shader->parameters();
    }
    void setShaderParameter(std::size_t index, float value) override {
        onShaderParameter(index, value);
    }
    void saveShader() override { onSaveShader(); }
    InGame* game = nullptr; // cheats
    std::vector<emu::Cheat>* cheats() override { return game ? &game->cheats() : nullptr; }
    void cheatsChanged() override {
        if (game) game->cheatsChanged();
    }
    bool saveCheatFile() override { return game && game->saveCheatFile(); }
    bool loadCheatFile() override { return game && game->loadCheatFile(); }
    emu::CheatSearch* cheatSearch() override { return game ? &game->cheatSearch() : nullptr; }
    emu::CheatMemory cheatMemory() override {
        return game ? game->cheatMemory() : emu::CheatMemory{};
    }
    emu::Session* session = nullptr; // discs
    unsigned discCount() override { return session ? session->discCount() : 0; }
    unsigned discIndex() override { return session ? session->discIndex() : 0; }
    bool trayOpen() override { return session && session->trayOpen(); }
    void setTrayOpen(bool open) override {
        if (game) game->setTrayOpen(open);
    }
    void insertDisc(unsigned index) override {
        if (game) game->insertDisc(index);
    }
    std::string discLabel(unsigned index) override {
        return session ? session->discLabel(index) : std::string{};
    }
    int stateSlot() override { return stateSlotFn ? stateSlotFn() : 0; }
    void setStateSlot(int slot) override {
        if (setStateSlotFn) setStateSlotFn(slot);
    }
    void saveState() override {
        if (onSaveState) onSaveState();
    }
    void loadState() override {
        if (onLoadState) onLoadState();
    }
    emu::MovieMode movieMode() override {
        return session ? session->movieMode() : emu::MovieMode::Inactive;
    }
    bool movieExists(int slot) override {
        std::error_code ec;
        return game && fs::is_regular_file(game->moviePath(slot), ec);
    }
    bool dumpingVideo() override { return dumpingVideoFn && dumpingVideoFn(); }
    bool movieAction(gui::MovieAction action, int slot, emu::MovieStart start,
                     bool effects) override {
        return onMovieAction && onMovieAction(action, slot, start, effects);
    }
    std::string movieChapter(emu::MovieChapter chapter) override {
        return session ? session->movieChapter(chapter) : "NO MOVIE PROCESSING.";
    }
    void movieCounter(bool on) override {
        if (game) game->showMovieCounter(on);
    }
    CoreOptions* coreOptions() override { return coreOptionsFn ? coreOptionsFn() : nullptr; }
    std::string coreName() override { return coreNameFn ? coreNameFn() : std::string{}; }
    std::string_view inputLabel(unsigned port, unsigned button) override {
        return inputLabelFn ? inputLabelFn(port, button) : std::string_view{};
    }
    std::string_view analogLabel(unsigned port, unsigned index, unsigned id) override {
        return session ? session->analogLabel(port, index, id) : std::string_view{};
    }
    unsigned devicePorts() override {
        return session && session->loaded()
                   ? std::min(session->devicePorts(), static_cast<unsigned>(config::kPlayers))
                   : 0;
    }
    std::vector<emu::ControllerType> deviceChoices(unsigned port) override {
        return session ? session->deviceChoices(port) : std::vector<emu::ControllerType>{};
    }
    unsigned portDevice(unsigned port) override {
        return session ? session->portDevice(port) : RETRO_DEVICE_JOYPAD;
    }
    void setCoreOption(const std::string& key, const std::string& value) override {
        if (setCoreOptionFn) setCoreOptionFn(key, value);
    }
    void reloadGame() override {
        if (onReloadGame) onReloadGame();
    }
    void resumeGame() override { onResume(); }
    void quit() override { onQuit(); }
    void resetGame() override { onReset(); }
    void toggleFullscreen() override { onFullscreen(); }
    void minimize() override { onMinimize(); }
    bool loadGame(const fs::path& path) override { return onLoad(path); }
    bool canLinkSufami() override {
        return session && session->loaded() && session->content().extension == "st" &&
               session->coreInfo() && session->coreInfo()->name == "Snes9x";
    }
    bool linkSufami(const fs::path& path) override { return onLinkSufami(path); }
    bool superGameBoy(const fs::path& path) override { return superGameBoyFn(path); }
    void toggleSuperGameBoy(const fs::path& path) override { onToggleSuperGameBoy(path); }
    void requestGame(const fs::path& path, std::function<void()> done) override {
        onRequestGame(path, std::move(done));
    }
    void requestDisc(const fs::path& path, systems::SystemId system,
                     std::function<void()> done) override {
        onRequestDisc(path, system, std::move(done));
    }
    void saveConfig() override { onSaveConfig(); }
    void settingsChanged() override { onSettingsChanged(); }
    void videoModeChanged() override { onVideoModeChanged(); }
    void openUrl(std::string_view url) override {
        if (!SDL_OpenURL(std::string(url).c_str())) log::warn("Could not open {}", url);
    }
    // An OS that doesn't say counts as dark, Blackbird's default.
    bool systemDarkMode() override { return SDL_GetSystemTheme() != SDL_SYSTEM_THEME_LIGHT; }
};

// Applies the SOUND settings to a block of interleaved stereo samples.
void applySoundSettings(const config::Settings::Sound& s, std::int16_t* data, std::size_t frames) {
    const int volume = s.enabled ? s.volume : 0;
    for (std::size_t i = 0; i < frames; ++i) {
        int l = data[2 * i] * volume / 100;
        int r = data[2 * i + 1] * volume / 100;
        if (!s.stereo) l = r = (l + r) / 2;
        if (s.reverseStereo) std::swap(l, r);
        data[2 * i] = static_cast<std::int16_t>(l);
        data[2 * i + 1] = static_cast<std::int16_t>(r);
    }
}

std::optional<gui::GuiKey> guiKeyFor(SDL_Keycode key) {
    switch (key) {
    case SDLK_UP:
    case SDLK_KP_8: return gui::GuiKey::Up;
    case SDLK_DOWN:
    case SDLK_KP_2: return gui::GuiKey::Down;
    case SDLK_LEFT:
    case SDLK_KP_4: return gui::GuiKey::Left;
    case SDLK_RIGHT:
    case SDLK_KP_6: return gui::GuiKey::Right;
    case SDLK_HOME:
    case SDLK_KP_7: return gui::GuiKey::Home;
    case SDLK_END:
    case SDLK_KP_1: return gui::GuiKey::End;
    case SDLK_PAGEUP:
    case SDLK_KP_9: return gui::GuiKey::PageUp;
    case SDLK_PAGEDOWN:
    case SDLK_KP_3: return gui::GuiKey::PageDown;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return gui::GuiKey::Enter;
    case SDLK_ESCAPE: return gui::GuiKey::Escape;
    case SDLK_BACKSPACE: return gui::GuiKey::Backspace;
    case SDLK_TAB: return gui::GuiKey::Tab;
    default: return std::nullopt;
    }
}

// ZSNES's JoyPad1Move mapping: the d-pad moves, A (east) is Enter, B (south) is Esc, and the
// shoulders page.
std::optional<gui::GuiKey> guiKeyForGamepad(SDL_GamepadButton button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return gui::GuiKey::Up;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return gui::GuiKey::Down;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return gui::GuiKey::Left;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return gui::GuiKey::Right;
    case SDL_GAMEPAD_BUTTON_EAST: return gui::GuiKey::Enter;
    case SDL_GAMEPAD_BUTTON_SOUTH: return gui::GuiKey::Escape;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return gui::GuiKey::PageUp;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return gui::GuiKey::PageDown;
    default: return std::nullopt;
    }
}

} // namespace

App::App(Options options) : options_(std::move(options)) {}

int App::run() {
    log::setLevel(options_.verbose ? log::Level::Debug : log::Level::Info);
    log::installSdlBridge();
    if (options_.verbose) SDL_SetLogPriorities(SDL_LOG_PRIORITY_INFO);

    const auto portableDir = platform::portableDataDir();
    portableRoot_ = portableDir && !options_.dataDir ? portableDir->parent_path() : fs::path{};
    const auto selectedDir = options_.dataDir ? options_.dataDir : portableDir;
    if (selectedDir) {
        std::error_code ec;
        dataDir_ = fs::absolute(*selectedDir, ec).lexically_normal();
        if (!ec) fs::create_directories(dataDir_, ec);
        if (ec) {
            showError(options_,
                      std::format("Could not open data folder {}: {}. Choose a writable folder "
                                  "with --data-dir.",
                                  platform::pathToUtf8(*selectedDir), ec.message()));
            return 1;
        }
    } else {
        dataDir_ = platform::userDataDir();
    }
    if (!dataDir_.empty()) {
        const auto logPath = dataDir_ / "retroz.log";
        if (!log::openFile(logPath)) {
            if (selectedDir || platform::currentOs() == platform::Os::Windows) {
                showError(options_, std::format("Cannot write to data folder {}. Choose a writable "
                                                "folder with --data-dir.",
                                                platform::pathToUtf8(dataDir_)));
                return 1;
            }
            log::warn("Could not open log file {}", platform::pathToUtf8(logPath));
        }
    } else {
        if (platform::currentOs() == platform::Os::Windows) {
            showError(options_,
                      std::format("Could not open the default data folder: {}. Choose a writable "
                                  "folder with --data-dir.",
                                  SDL_GetError()));
            return 1;
        }
        log::warn("Could not determine user data directory: {}", SDL_GetError());
    }

    const platform::CrashReport crashes(dataDir_, kVersion,
                                        !options_.headless && options_.frames == 0);
    SDL_SetAppMetadata(kAppName, kVersion, nullptr);
    logStartupInfo(dataDir_);

    int code = 1;
    if (options_.romPath && usesEden(options_, *options_.romPath) &&
        (options_.headless || options_.frames > 0 || options_.printHash)) {
        log::error("{}", externalWindowOnly(platform::EmulatorId::Eden));
    } else {
        code = options_.headless ? runHeadless() : runWindowed();
    }
    log::info("Shutting down");
    log::closeFile();
    return code;
}

namespace {
// A file's name in Settings::discSystems.
std::string discKey(const fs::path& path) {
    std::error_code ec;
    return platform::pathToUtf8(fs::absolute(path, ec).lexically_normal());
}
} // namespace

std::string App::detectGame(const fs::path& rom, const config::Settings& settings,
                            emu::ContentSelection& selection) const {
    auto error = emu::detectContent(rom, selection);
    return applyGameSettings(rom, settings, selection, std::move(error));
}

std::string App::applyGameSettings(const fs::path& rom, const config::Settings& settings,
                                   emu::ContentSelection& selection,
                                   std::string detectionError) const {
    if (!detectionError.empty()) return options_.corePath ? std::string{} : detectionError;
    if (const auto type = file::extensionLower(rom); type == "wud" || type == "wux") {
        const auto bios = platform::pathFromUtf8(settings.paths.bios);
        if (!systems::hasWiiUDiscKey(bios, rom)) {
            return std::format(
                "This disc image is encrypted. Put its key beside it, as {}, or in "
                "{}.",
                platform::pathToUtf8(fs::path(rom.filename()).replace_extension(".key")),
                platform::pathToUtf8(bios / systems::kWiiUKeys));
        }
    }
    if (selection.choices.empty()) return {};
    const auto chosen = settings.discSystems.find(discKey(rom));
    if (chosen == settings.discSystems.end()) return {};
    for (const auto* system : selection.choices) {
        if (system->key != chosen->second) continue;
        selection.system = system;
        selection.choices.clear();
        break;
    }
    return {};
}

std::string App::resolveCore(const emu::ContentSelection& selection, fs::path& core,
                             const fs::path& extraCoreDir, std::string_view preferredCore) const {
    auto searchPaths =
        platform::coreSearchPaths(platform::currentOs(), platform::executableDir(), dataDir_);
    if (!extraCoreDir.empty()) {
        std::erase(searchPaths, extraCoreDir);
        searchPaths.insert(searchPaths.begin(), extraCoreDir);
    }

    const auto os = platform::currentOs();
    std::array<std::string_view, 1> forcedCore;
    std::span<const std::string_view> preferences;
    std::string forcedName;
    if (options_.corePath) {
        const auto& requested = *options_.corePath;
        std::error_code ec;
        if (requested.has_parent_path() || requested.has_extension() ||
            fs::is_regular_file(requested, ec)) {
            core = requested;
            return {};
        }
        forcedName = platform::pathToUtf8(requested);
        constexpr std::string_view suffix = "_libretro";
        if (forcedName.ends_with(suffix)) forcedName.resize(forcedName.size() - suffix.size());
        forcedCore[0] = forcedName;
        preferences = forcedCore;
    } else if (!preferredCore.empty()) {
        forcedCore[0] = preferredCore;
        preferences = forcedCore;
    } else {
        preferences = selection.system->cores;
    }

    std::function<bool(const fs::path&)> usable;
    if (externalFallback(options_, selection)) {
        // If an installed core can't even open, keep the running session for the standalone
        // emulator. A probe binds symbols without initializing the candidate core.
        usable = [](const fs::path& candidate) {
            std::string error;
            if (CoreHost::open(candidate, error)) return true;
            log::warn("{}", error);
            return false;
        };
    }
    if (auto found = systems::findCore(preferences, searchPaths, os, usable)) {
        core = *found;
        return {};
    }

    if (!options_.corePath && preferences.size() == 1 && preferences.front() == "dolphin") {
        // Dolphin isn't bundled yet; a checkout installs it with either of two scripts.
        return std::format("{2} games need Dolphin's core, which isn't installed. From a retroZ "
                           "checkout, run:\n  {0} tools/install-dolphin.py\nIt builds the "
                           "core and puts it in {1}. To download libretro's latest nightly build "
                           "instead, run:\n  {0} tools/install-dolphin-nightly.py",
                           os == platform::Os::Windows ? "python" : "python3",
                           platform::pathToUtf8(dataDir_ / "cores"), selection.system->name);
    }
    if (!options_.corePath && preferences.size() == 1 && preferences.front() == "ppsspp") {
        if constexpr (platform::currentOs() == platform::Os::Windows) {
            return "PSP games need PPSSPP's core, which isn't installed. From a retroZ checkout "
                   "in an x64 Native Tools Command Prompt, run:\n  python tools/install-ppsspp.py";
        } else {
            return "PSP games need PPSSPP's core, which isn't installed. From a retroZ checkout, "
                   "run:\n  python3 tools/install-ppsspp.py";
        }
    }
    if (!options_.corePath && preferences.size() == 1 && preferences.front() == "cemu") {
        return std::format("Wii U games need Cemu's core, which isn't installed. From a retroZ "
                           "checkout, run:\n  {} tools/install-cemu.py",
                           os == platform::Os::Windows ? "python" : "python3");
    }

    const std::string fileName = systems::coreFileName(preferences.front(), os);
    std::string message = options_.corePath
                              ? std::format("Core {} not found.", forcedName)
                              : std::format("No {} core found.", selection.system->name);
    message += " Put " + fileName;
    for (const auto alternative : preferences.subspan(1)) {
        message += " or " + systems::coreFileName(alternative, os);
    }
    message += " in one of these folders:";
    for (const auto& dir : searchPaths) message += "\n  " + platform::pathToUtf8(dir);
    return message;
}

namespace {
// Fills unset SETUP PATHS entries with retroZ's defaults, so the window shows real folders.
void fillDefaultPaths(config::Settings::Paths& p, const fs::path& dataDir) {
    const fs::path base = dataDir.empty() ? fs::current_path() : dataDir;
    const auto fill = [](std::string& value, const fs::path& path) {
        if (value.empty()) value = platform::pathToUtf8(path);
    };
    fill(p.saves, base / "saves");
    fill(p.states, base / "saves"); // ZSNES kept states next to the saves
    fill(p.screenshots, base / "screenshots");
    fill(p.bios, base / "system");
    fill(p.cores, base / "cores");
}

void resetDefaultPaths(config::Settings::Paths& paths, const fs::path& dataDir) {
    config::Settings::Paths defaults;
    fillDefaultPaths(defaults, dataDir);
    if (paths.saves == defaults.saves) paths.saves.clear();
    if (paths.states == defaults.states) paths.states.clear();
    if (paths.screenshots == defaults.screenshots) paths.screenshots.clear();
    if (paths.bios == defaults.bios) paths.bios.clear();
    if (paths.cores == defaults.cores) paths.cores.clear();
}

emu::SessionDirs sessionDirs(const fs::path& dataDir, const Options& options,
                             const config::Settings::Paths& paths) {
    const fs::path base = dataDir.empty() ? fs::current_path() : dataDir;
    return emu::SessionDirs{options.saveDir.value_or(platform::pathFromUtf8(paths.saves)),
                            platform::pathFromUtf8(paths.bios), base / "tmp"};
}

// Core option values per core are stored under the lowercased core name.
std::string coreKey(std::string_view name) {
    std::string key(name);
    std::ranges::transform(key, key.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return key;
}

std::map<std::string, std::string> coreSettings(const config::Settings& settings,
                                                const CoreInfo& info) {
    std::map<std::string, std::string> values;
    const auto name = coreKey(info.name);
    if (const auto it = settings.coreOptions.find(name); it != settings.coreOptions.end()) {
        values = it->second;
    }
    if (name == "snes9x") {
        static constexpr std::array<const char*, 3> kRegion{"auto", "ntsc", "pal"};
        static constexpr std::array<const char*, 3> kInterpolation{"none", "gaussian", "cubic"};
        values.try_emplace("snes9x_audio_interpolation",
                           kInterpolation[static_cast<std::size_t>(settings.sound.interpolation)]);
        if (settings.load.forceTiming != 0) {
            values["snes9x_region"] = kRegion[static_cast<std::size_t>(settings.load.forceTiming)];
        }
    }
    for (const auto& option : systems::optionDefaults(info.name, platform::currentOs())) {
        values.try_emplace(std::string(option.key), option.value);
    }
    return values;
}

// Per-game settings (INPUT > GAME SPECIFIC): <data dir>/games/<rom name>.cfg.
fs::path gameConfigPath(const fs::path& dataDir, const fs::path& rom,
                        const systems::System* system) {
    const fs::path base = dataDir.empty() ? fs::current_path() : dataDir;
    const auto dir = system ? base / "games" / system->dataSubdirectory() : base / "games";
    return dir / systems::gameName(rom).concat(".cfg");
}

fs::path systemInputPath(const fs::path& dataDir, const systems::System& system) {
    const fs::path base = dataDir.empty() ? fs::current_path() : dataDir;
    return base / "systems" / (std::string(system.key) + ".cfg");
}

config::Settings::Input defaultSystemInput(config::Settings::Input input,
                                           const systems::System& system) {
    if (system.id == systems::SystemId::Genesis || system.id == systems::SystemId::SegaCD) {
        for (auto& player : input.players) {
            if (player.coreDevice == RETRO_DEVICE_JOYPAD) player.coreDevice = emu::kSegaPad3;
        }
    }
    return input;
}

bool useSuperGameBoy(const config::Settings& settings, const fs::path& rom,
                     const emu::ContentSelection& selection) {
    using systems::SystemId;
    return selection.system &&
           (selection.system->id == SystemId::GB || selection.system->id == SystemId::GBC) &&
           settings.superGameBoyGames.contains(discKey(rom));
}

std::string_view addOnCore(const emu::ContentSelection& selection, bool superGameBoy) {
    if (superGameBoy) return "bsnes";
    if (selection.extension == "st" || selection.extension == "bs") return "snes9x";
    return {};
}

std::string_view superGameBoyBios(const config::Settings& settings) {
    if (const auto core = settings.coreOptions.find("bsnes"); core != settings.coreOptions.end()) {
        const auto choice = core->second.find("bsnes_sgb_bios");
        if (choice != core->second.end() && choice->second == "SGB2.sfc") return "SGB2.sfc";
    }
    return "SGB1.sfc";
}

std::string loadContent(emu::Session& session, const fs::path& core, const fs::path& rom,
                        const emu::ContentSelection& selection, bool coreOverride,
                        const fs::path& sgbBios, const fs::path& cartB = {},
                        const emu::SidecarPatches* sidecars = nullptr) {
    if (!coreOverride && !sgbBios.empty()) {
        const std::array paths{rom, sgbBios};
        auto game = selection;
        game.saveBySourceName = true;
        return session.loadSubsystem(core, "sgb", paths, &game);
    }
    if (!coreOverride && selection.extension == "st") {
        const std::array paths{rom, cartB};
        return session.loadSubsystem(core, "multicart_addon", paths, &selection);
    }
    return session.load(core, rom, &selection, coreOverride, sidecars);
}

std::string missingGameBios(const config::Settings& settings,
                            const emu::ContentSelection& selection, bool superGameBoy,
                            const fs::path& corePath) {
    if (!selection.system) return {};
    const auto system = selection.system->id;
    auto region = selection.cdRegion;
    if (system == systems::SystemId::SegaCD) {
        if (const auto core = settings.coreOptions.find("genesis plus gx");
            core != settings.coreOptions.end()) {
            const auto option = core->second.find("genesis_plus_gx_region_detect");
            if (option != core->second.end()) {
                if (option->second == "ntsc-u") region = systems::SegaCdRegion::USA;
                if (option->second == "pal") region = systems::SegaCdRegion::Europe;
                if (option->second == "ntsc-j") region = systems::SegaCdRegion::Japan;
            }
        }
    }
    const auto dir = platform::pathFromUtf8(settings.paths.bios);
    if (system == systems::SystemId::Saturn && corePath.stem() == "kronos_libretro") {
        std::error_code ec;
        if (fs::is_regular_file(dir / "kronos/saturn_bios.bin", ec) ||
            fs::is_regular_file(dir / "saturn_bios.bin", ec))
            return {};
        if (!systems::hasRequiredBios(dir, system)) {
            return std::format("Put kronos/saturn_bios.bin, sega_101.bin or mpr-17933.bin in {}",
                               platform::pathToUtf8(dir));
        }
    }
    std::string bios;
    if (selection.extension == "st") {
        bios = "STBIOS.bin";
    } else if (superGameBoy) {
        bios = superGameBoyBios(settings);
    }
    if (!bios.empty()) {
        std::error_code ec;
        if (fs::is_regular_file(dir / bios, ec)) return {};
        return std::format("Put {} in {}", bios, platform::pathToUtf8(dir));
    }
    return systems::hasRequiredBios(dir, system, region)
               ? std::string{}
               : systems::missingBiosMessage(dir, system, region);
}

void saveInputProfile(const fs::path& path, const config::Settings::Input& input,
                      const config::Settings::Input* inherited = nullptr) {
    if (auto err = config::ConfigFile(path).saveInputProfile(input, inherited); !err.empty()) {
        log::warn("Could not save input profile {}: {}", platform::pathToUtf8(path), err);
    }
}

void printHashes(const emu::Session& session) {
    std::printf("frame-hash: %s\naudio-hash: %s\nframes: %llu\n", session.frameHash().c_str(),
                session.audioHash().hex().c_str(),
                static_cast<unsigned long long>(session.frameCount()));
    std::fflush(stdout);
}
} // namespace

int App::runHeadless() {
    if (!options_.romPath) return 2; // the command line parser guarantees a ROM
    const fs::path rom =
        options_.corePath ? *options_.romPath : emu::preferCueSheet(*options_.romPath);
    config::Settings settings;
    const config::ConfigFile configFile(
        (dataDir_.empty() ? fs::current_path() : dataDir_) / "retroz.cfg", portableRoot_);
    configFile.load(settings);
    fillDefaultPaths(settings.paths, dataDir_);
    fs::path core;
    emu::ContentSelection selection;
    auto coreError = detectGame(rom, settings, selection);
    const bool superGameBoy = useSuperGameBoy(settings, rom, selection);
    if (coreError.empty()) {
        coreError = resolveCore(selection, core, platform::pathFromUtf8(settings.paths.cores),
                                addOnCore(selection, superGameBoy));
    }
    if (!coreError.empty()) {
        if (const auto external = externalFallback(options_, selection)) {
            coreError = externalWindowOnly(*external);
        }
        showError(options_, coreError);
        return 1;
    }
    if (!options_.corePath && !selection.choices.empty()) {
        log::warn("Can't tell which system this disc is for; trying {}", selection.system->name);
    }
    if (!options_.corePath) {
        if (const auto error = missingGameBios(settings, selection, superGameBoy, core);
            !error.empty()) {
            const auto name = superGameBoy                  ? "Super Game Boy"
                              : selection.extension == "st" ? "Sufami Turbo"
                                                            : selection.system->name;
            showError(options_, std::format("{} BIOS not found. {}", name, error));
            return 1;
        }
    }

    emu::Session session(sessionDirs(dataDir_, options_, settings.paths));
    session.setSramWritable(!settings.saves.noSaveSram);
    session.setAutoPatch(settings.options.autoPatch);
    session.loadOptions = [&](const CoreInfo& info) { return coreSettings(settings, info); };
    const auto sgbBios =
        superGameBoy ? platform::pathFromUtf8(settings.paths.bios) / superGameBoyBios(settings)
                     : fs::path{};
    if (auto err =
            loadContent(session, core, rom, selection, options_.corePath.has_value(), sgbBios);
        !err.empty()) {
        showError(options_, err);
        return 1;
    }
    if (const auto* system = session.system(); system && systems::usesSega16BitPad(system->id)) {
        config::Settings inputSettings;
        inputSettings.input = defaultSystemInput(settings.input, *system);
        config::ConfigFile::overlay(systemInputPath(dataDir_, *system), inputSettings);
        inputSettings.input.gameSpecific = false;
        auto gameSettings = inputSettings;
        config::ConfigFile::overlay(gameConfigPath(dataDir_, rom, system), gameSettings);
        const auto& profile = gameSettings.input.gameSpecific ? gameSettings : inputSettings;
        for (unsigned port = 0; port < config::kPlayers; ++port)
            session.setPortDevice(port,
                                  static_cast<unsigned>(profile.input.players[port].coreDevice));
    }
    session.setThrottle(RETRO_THROTTLE_UNBLOCKED, 0);
    for (int i = 0; i < options_.frames; ++i) session.runFrame();
    if (options_.printHash) printHashes(session);
    return session.unload().empty() ? 0 : 1;
}

int App::runWindowed() {
    // --- Settings --------------------------------------------------------------------------
    config::Settings settings;
    const config::ConfigFile configFile(
        (dataDir_.empty() ? fs::current_path() : dataDir_) / "retroz.cfg", portableRoot_);
    configFile.load(settings);
    fillDefaultPaths(settings.paths, dataDir_);
    const bool gameMode = options_.gameMode || platform::gamescopeSession();
    const auto previousMode = settings.video.mode;
    const bool previousInteger = settings.video.integerScale;
    constexpr int kGameModeVideo = 5; // FULLSCREEN DR F
    if (gameMode) {
        settings.video.mode = kGameModeVideo;
        settings.video.integerScale = true;
    }
    // The global input layout, kept aside while a game uses its own (GAME SPECIFIC).
    config::Settings::Input globalInput = settings.input;
    config::Settings::Input systemInput = globalInput;
    bool editingGameInput = false;
    fs::path loadedRom;
    const systems::System* loadedSystem = nullptr;
    auto storeInput = [&] {
        if (!loadedRom.empty()) {
            // GAME SPECIFIC input goes to the game's own file; the global file keeps the
            // global layout.
            const fs::path gameFile = gameConfigPath(dataDir_, loadedRom, loadedSystem);
            std::error_code ec;
            if (settings.input.gameSpecific || fs::exists(gameFile, ec)) {
                saveInputProfile(gameFile, settings.input);
            }
        }
        if (loadedSystem) {
            const auto defaults = defaultSystemInput(globalInput, *loadedSystem);
            saveInputProfile(systemInputPath(dataDir_, *loadedSystem), systemInput, &defaults);
        } else if (loadedRom.empty() || !settings.input.gameSpecific) {
            globalInput = settings.input;
        }
    };
    auto saveSettings = [&] {
        storeInput();
        config::Settings toSave = settings;
        toSave.input = globalInput;
        if (gameMode) {
            if (toSave.video.mode == kGameModeVideo) toSave.video.mode = previousMode;
            if (toSave.video.integerScale) toSave.video.integerScale = previousInteger;
        }
        resetDefaultPaths(toSave.paths, dataDir_);
        if (auto err = configFile.save(toSave); !err.empty()) {
            log::warn("Could not save settings: {}", err);
        } else {
            log::debug("Saved settings to {}", platform::pathToUtf8(configFile.path()));
        }
    };

    // --- SDL -------------------------------------------------------------------------------
    SdlSession sdl;
    std::unique_ptr<video::VulkanPresenter> vulkan;
    std::unique_ptr<video::VulkanPost> vulkanPost;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        showError(options_, std::string("Could not initialize SDL: ") + SDL_GetError());
        return 1;
    }
    sdl.sdlInitialized = true;
    const bool audioAvailable = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!audioAvailable) log::warn("Could not initialize audio: {}", SDL_GetError());

    // --- Window & GL context ---------------------------------------------------------------
    setGlAttributes();
    const auto graphicsError = [&](std::string_view detail) {
        showError(options_, std::format("{}\nUse a desktop session with an OpenGL 3.3-capable "
                                        "graphics driver.",
                                        detail));
    };
    const config::VideoMode& startMode =
        config::kVideoModes[static_cast<std::size_t>(settings.video.mode)];
    const int startScale = startMode.scale == 0 ? 3 : startMode.scale;
    // The library opens in the size its window had last; the video modes size ZSNES's.
    const bool withLibrary = settings.gui.frontend == config::Frontend::Library;
    int startWidth = kBaseWidth * startScale, startHeight = kBaseHeight * startScale;
    if (withLibrary) {
        startWidth = settings.library.windowWidth;
        startHeight = settings.library.windowHeight;
        SDL_Rect usable{};
        if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) {
            startWidth = std::min(startWidth, usable.w);
            startHeight = std::min(startHeight, usable.h - kTitleBarAllowance);
        }
    }
    if (gameMode) {
        startWidth = 1280;
        startHeight = 800;
    }
    const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                  (startMode.scale == 0 ? SDL_WINDOW_FULLSCREEN : 0);
    if (options_.vulkanPresenter.value_or(settings.video.vulkanPresenter)) {
        if (platform::currentOs() == platform::Os::MacOS && !SDL_GetHint(SDL_HINT_VULKAN_LIBRARY)) {
            for (const auto& candidate : platform::vulkanLibraries()) {
                std::error_code ec;
                if (!fs::is_regular_file(candidate, ec)) continue;
                SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, platform::pathToUtf8(candidate).c_str());
                break;
            }
        }
        sdl.window = SDL_CreateWindow(kAppName, startWidth, startHeight, flags | SDL_WINDOW_VULKAN);
        if (sdl.window) vulkan = std::make_unique<video::VulkanPresenter>(sdl.window);
        if (vulkan && vulkan->ok())
            vulkanPost = std::make_unique<video::VulkanPost>(vulkan->renderer());
        if (!vulkanPost || !vulkanPost->ok()) {
            log::warn("Vulkan presentation is unavailable: {}. Starting with OpenGL.",
                      SDL_GetError());
            vulkanPost.reset();
            vulkan.reset();
            if (sdl.window) SDL_DestroyWindow(sdl.window);
            sdl.window = nullptr;
        } else {
            log::info("Presentation: Vulkan");
        }
    }
    if (!sdl.window) {
        sdl.window = SDL_CreateWindow(kAppName, startWidth, startHeight, flags | SDL_WINDOW_OPENGL);
    }
    if (!sdl.window) {
        graphicsError(std::string("Could not create the game window: ") + SDL_GetError());
        return 1;
    }
    if (gameMode) {
        SDL_SyncWindow(sdl.window);
        int width = 0;
        int height = 0;
        SDL_GetWindowSizeInPixels(sdl.window, &width, &height);
        log::debug("Game Mode: {}x{}, fullscreen {}, integer scale {}", width, height,
                   (SDL_GetWindowFlags(sdl.window) & SDL_WINDOW_FULLSCREEN) != 0,
                   settings.video.integerScale);
    }
    if (vulkan) {
        sdl.auxiliaryGl = SDL_CreateWindow(kAppName, 32, 32, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    }
    auto* glWindow = vulkan ? sdl.auxiliaryGl : sdl.window;
    if (glWindow) sdl.glContext = SDL_GL_CreateContext(glWindow);
    int glVersion = 0;
    if (sdl.glContext) {
        glVersion = gladLoadGL([](const char* name) {
            return reinterpret_cast<GLADapiproc>(SDL_GL_GetProcAddress(name));
        });
    }
    // Without a driver, Windows can return OpenGL 1.1 despite the requested version.
    const bool glReady = GLAD_VERSION_MAJOR(glVersion) * 10 + GLAD_VERSION_MINOR(glVersion) >= 33;
    if (glReady) {
        log::info("OpenGL {} ({}, {})", glString(GL_VERSION), glString(GL_RENDERER),
                  glString(GL_VENDOR));
    } else if (vulkan) {
        log::info("OpenGL 3.3 unavailable. Vulkan presentation will run software-rendering cores.");
    } else {
        graphicsError(std::format("retroZ needs OpenGL 3.3. Could not start an OpenGL context: {}",
                                  SDL_GetError()));
        return 1;
    }

    // --- Subsystems ------------------------------------------------------------------------
    video::Presenter presenter(!vulkan);       // the game
    video::Presenter guiPresenter(!vulkan);    // the ZSNES GUI
    video::Presenter osdPresenter(!vulkan);    // messages, FPS, clock and the slot picker
    video::Presenter chromePresenter(!vulkan); // high-resolution themes and the library
    if (!vulkan &&
        (!presenter.ok() || !guiPresenter.ok() || !osdPresenter.ok() || !chromePresenter.ok())) {
        showError(options_, "Could not set up the video renderer");
        return 1;
    }
    video::FilterPipeline filters(!vulkan);
    video::ShaderPreset shader(dataDir_, vulkanPost.get());
    // Hardware-rendering cores (PSX, N64) draw in a GL context of their own (video/HwRenderer).
    // Declared before the session, so the session unloads its core first.
    video::HwRenderer hw(glReady ? glWindow : nullptr, glReady ? sdl.glContext : nullptr);
    audio::AudioOutput audio;
    input::InputManager input;
    emu::Session session(sessionDirs(dataDir_, options_, settings.paths));
    emu::Netplay netplay(session);
    const auto arcadeRotation = [&] {
        return !session.hardwareFrame() && session.system() &&
                       session.system()->id == systems::SystemId::Arcade
                   ? session.rotation()
                   : 0u;
    };
    session.setInput(&input);
    session.setHwRenderHost(&hw);
    session.loadOptions = [&](const CoreInfo& info) { return coreSettings(settings, info); };
    input.configure(settings.input);
    session.setSramWritable(!settings.saves.noSaveSram);
    session.setAutoPatch(settings.options.autoPatch);
    std::vector<std::int16_t> soundBuffer;

    Lifecycle life;
    bool running = true;
    bool minimized = false;
    bool backgroundPaused = false;
    bool systemSuspended = false;
    const platform::PowerEvents powerEvents(sdl.window);
    SpeedMeter speed;

    emu::CoreDownloads downloads;
    downloads.setAllowed(settings.options.allowNetworkAccess);
    GuiActions actions;
    actions.downloads = &downloads;
    actions.shader = &shader;
    actions.netplay = &netplay;
    gui::Gui gui(actions, settings,
                 platform::currentOs() == platform::Os::Windows ? gui::WindowButtons::Windows
                                                                : gui::WindowButtons::Sdl);

    bool vsync = false;
    double pacedCoreFps = 60.0;
    double frameSeconds = 1.0 / 60.0;
    double presentHz = 60.0;
    std::string_view syncMode = "timer";
    PresentMeter presentMeter;
    SwapWatch swapWatch;
    bool vsyncWrong = false; // it doesn't wait for the window's display
    std::uint64_t nextFrameNs = 0;
    std::uint64_t nextAudioRetryNs = 0;

    // Chooses VSync or timer pacing for the current core and display.
    // What cores asking for the output's rates are told (Dolphin mixes its audio for them).
    session.targetRefreshRate = displayRefreshRate(sdl.window);
    const auto updateOutputRate = [&] {
        session.targetSampleRate =
            audioAvailable ? static_cast<unsigned>(audio::defaultDeviceSampleRate()) : 0u;
    };
    updateOutputRate();

    // The library is what is shown when no game runs, unless the classic menus were opened.
    bool classicMenus = false;
    const auto libraryVisible = [&] { return withLibrary && !classicMenus && life.guiVisible(); };
    bool pacedForLibrary = false;
    auto configurePacing = [&] {
        const double displayHz = displayRefreshRate(sdl.window);
        // The library scrolls at the display's rate, whatever the paused game's is.
        pacedForLibrary = libraryVisible();
        const double coreFps = pacedForLibrary    ? displayHz
                               : session.loaded() ? session.avInfo().timing.fps
                                                  : 60.0;
        pacedCoreFps = coreFps;
        session.targetRefreshRate = displayHz;
        frameSeconds = 1.0 / (coreFps > 0.0 ? coreFps : 60.0);
        const bool match =
            settings.video.vsync && !vsyncWrong && shouldSyncToVsync(displayHz, coreFps);
        const bool fullscreen = (SDL_GetWindowFlags(sdl.window) & SDL_WINDOW_FULLSCREEN) != 0;
        const bool adaptive = !vulkan && settings.video.vsync && fullscreen &&
                              settings.video.adaptiveSync && (match || displayHz >= coreFps) &&
                              SDL_GL_SetSwapInterval(-1);
        vsync = match && (vulkan ? vulkan->vsync(true) : adaptive || SDL_GL_SetSwapInterval(1));
        if (!vsync && !adaptive && !(vulkan ? vulkan->vsync(false) : SDL_GL_SetSwapInterval(0))) {
            log::warn("Could not set swap interval: {}", SDL_GetError());
        }
        syncMode = adaptive ? (vsync ? "adaptive VSync" : "adaptive VSync + timer")
                            : (vsync ? "VSync" : "timer");
        nextFrameNs = SDL_GetTicksNS();
        presentHz = vsync ? displayHz : 1.0 / frameSeconds;
        presentMeter.reset();
        swapWatch.reset();
        log::info("Pacing: {} (display {:.3f} Hz, core {:.4f} fps)", syncMode, displayHz, coreFps);
    };
    const auto retryVsync = [&] {
        if constexpr (platform::currentOs() == platform::Os::Windows) {
            if (vsyncWrong && !minimized && !systemSuspended) {
                vsyncWrong = false;
                configurePacing();
            }
        }
    };

    auto setWindowedSize = [&](int scale) {
        auto [baseWidth, baseHeight] = session.baseSize();
        if ((arcadeRotation() & 1u) != 0 && !settings.video.arcadePortraitWindow) {
            std::swap(baseWidth, baseHeight);
        }
        const int width =
            session.loaded() && baseWidth > 0 ? static_cast<int>(baseWidth) : kBaseWidth;
        const int height =
            session.loaded() && baseHeight > 0 ? static_cast<int>(baseHeight) : kBaseHeight;
        // A tall picture (the DS's two screens, 256x384) can't always take the mode's scale:
        // use the largest that fits the desktop, leaving room for the title bar.
        SDL_Rect usable{};
        const SDL_DisplayID display = SDL_GetDisplayForWindow(sdl.window);
        if (display != 0 && SDL_GetDisplayUsableBounds(display, &usable)) {
            const int fit = std::min(usable.w / width, (usable.h - kTitleBarAllowance) / height);
            if (fit >= 1 && fit < scale) {
                log::info("{}x scale doesn't fit the {}x{} desktop; using {}x", scale, usable.w,
                          usable.h, fit);
                scale = fit;
            }
        }
        if (!SDL_SetWindowSize(sdl.window, width * scale, height * scale)) {
            log::warn("Could not resize the window: {}", SDL_GetError());
        }
        // Keep the resized window on the desktop.
        int x = 0, y = 0;
        if (usable.w > 0 && SDL_GetWindowPosition(sdl.window, &x, &y)) {
            const int nx =
                std::clamp(x, usable.x, std::max(usable.x, usable.x + usable.w - width * scale));
            const int ny = std::clamp(
                y, usable.y + kTitleBarAllowance / 2,
                std::max(usable.y + kTitleBarAllowance / 2, usable.y + usable.h - height * scale));
            if (nx != x || ny != y) SDL_SetWindowPosition(sdl.window, nx, ny);
        }
    };

    // LATENCY, or more if the core asks for it.
    auto wantedLatencyMs = [&] {
        return std::max(settings.sound.latencyMs, static_cast<int>(session.minimumAudioLatency()));
    };
    auto configureAudio = [&] {
        if (audioAvailable && session.loaded() && !systemSuspended) {
            audio.open(session.avInfo().timing.sample_rate, wantedLatencyMs(), options_.verbose);
        }
    };
    session.onSampleRateChanged = configureAudio;
    if (audioAvailable) {
        session.openMicrophone = [](unsigned rate) {
            return std::make_unique<audio::MicrophoneCapture>(rate);
        };
    }
    session.onAudioLatencyChanged = [&] {
        if (audio.isOpen() && audio.latencyMs() != wantedLatencyMs()) configureAudio();
    };
    // Stopping the device keeps the last buffer from looping.
    auto pauseAudio = [&] {
        audio.pause();
        session.setAudioActive(false);
    };
    const auto playingInWindow = [&] {
        return life.state() == AppState::Running && !minimized && !backgroundPaused &&
               !systemSuspended;
    };
    auto resumeAudio = [&] {
        if (!playingInWindow()) return;
        audio.resume();
        if (!audio.isOpen()) configureAudio();
        session.setAudioActive(true);
    };

    std::uint64_t backdropShaderRevision = 0;
    std::uint64_t guiPhase = 0;
    const bool backgroundSaveFiles =
        platform::currentOs() == platform::Os::Windows && options_.frames == 0;

    // Shows the GUI over the current game (or the plain backdrop), as ZSNES's StartGUI did.
    const auto showSaveError = [&](std::string_view error) {
        if (error.empty() || options_.frames > 0) return;
        const auto message = std::format("Could not write the battery save. {}\n"
                                         "Check the save folder and available space.",
                                         error);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppName, message.c_str(), sdl.window);
    };
    auto showGui = [&] {
        speed.pause();
        if (session.loaded()) {
            pauseAudio();
            session.releaseKeys(); // the GUI has the keyboard now
            const auto err = backgroundSaveFiles ? session.requestSramSave() : session.saveSram();
            if (!err.empty()) {
                log::warn("Could not save SRAM: {}", err);
                showSaveError(err);
            }
        }
        std::optional<video::ScaleMode> backdropMode;
        // PSX and N64 pictures are 4:3 like the SNES's, so their backdrop fills the GUI too.
        const bool fills = loadedSystem && (loadedSystem->id == systems::SystemId::PSX ||
                                            loadedSystem->id == systems::SystemId::N64 ||
                                            loadedSystem->id == systems::SystemId::GameCube ||
                                            loadedSystem->id == systems::SystemId::Wii);
        if (loadedSystem && loadedSystem->id != systems::SystemId::SNES && !fills) {
            backdropMode =
                loadedSystem->handheld() ? video::ScaleMode::Integer : video::ScaleMode::AspectFit;
        }
        backdropShaderRevision = 0;
        gui.open(session.loaded() ? &session.frame() : nullptr, session.loaded(), backdropMode);
    };

    bool quickLoad = false;
    std::function<void(std::string_view)> requestQuit;
    InGame inGame(session, settings,
                  {.openLoadWindow =
                       [&] {
                           // QUICK LOAD: the GUI with the Load window.
                           life.transition(AppState::PausedGUI, "quick load");
                           showGui();
                           if (withLibrary)
                               quickLoad = true; // the main loop shows the library
                           else
                               gui.openWindow(gui::WindowId::Load);
                       },
                   .quit = [&] { requestQuit("quick exit"); },
                   .inputChanged = [&] { input.configure(settings.input); },
                   .backgroundStateFiles = backgroundSaveFiles});
    video::AviWriter avi;
    fs::path dumpPath;
    bool dumpFromMovie = false;
    double dumpFps = 0;
    double dumpSampleRate = 0;
    std::vector<std::int16_t> dumpAudio;
    std::optional<video::Presenter> dumpPresenter;
    std::optional<video::FilterPipeline> dumpFilters;
    std::optional<video::VulkanPost> dumpPost;
    std::optional<video::ShaderPreset> dumpShader;
    std::function<std::string()> prepareDumpEffects;
    const auto stopDump = [&] {
        if (dumpPath.empty()) return std::string{};
        const bool wroteFile = avi.open();
        auto error = avi.finish();
        if (wroteFile && error.empty()) {
            log::info("Saved video dump {}", platform::pathToUtf8(dumpPath));
        }
        dumpPath.clear();
        dumpAudio.clear();
        dumpShader.reset();
        dumpPost.reset();
        dumpFilters.reset();
        dumpPresenter.reset();
        dumpFromMovie = false;
        session.setCaptureActive(false);
        return error;
    };
    const auto finishDump = [&](std::string error) {
        auto finishError = stopDump();
        if (error.empty())
            error = std::move(finishError);
        else if (!finishError.empty())
            log::error("Video dump: {}", finishError);
        if (!error.empty()) {
            log::error("Video dump: {}", error);
            inGame.osd().show("VIDEO DUMP STOPPED. SEE LOG.");
        } else {
            inGame.osd().show("VIDEO DUMP FINISHED.");
        }
        return error.empty();
    };
    session.audioSink = [&](const std::int16_t* data, std::size_t frames) {
        if (!dumpPath.empty() && frames <= 192000 && dumpAudio.size() <= 384000 - 2 * frames) {
            dumpAudio.insert(dumpAudio.end(), data, data + 2 * frames);
        }
        if (inGame.muted() || inGame.pickerOpen()) return;
        soundBuffer.assign(data, data + 2 * frames);
        applySoundSettings(settings.sound, soundBuffer.data(), frames);
        audio.push(soundBuffer.data(), frames);
    };
    session.audioStatus = [&] {
        const auto level = audio::queueLevel(audio.queuedSeconds(), audio.targetSeconds());
        return emu::AudioBufferStatus{audio.playing() && !inGame.muted(), level.percent, level.low};
    };
    session.onMessage = [&](std::string_view text, unsigned frames) {
        inGame.osd().show(std::string(text), frames);
    };
    const auto wallClock = [] { return static_cast<std::int64_t>(std::time(nullptr)); };

    auto resumeGame = [&] {
        if (!life.transition(AppState::Running, "resume")) return;
        inGame.resumed();
        input.releaseAll(); // the key that closed the GUI must not reach the game
        resumeAudio();
        if (playingInWindow()) speed.resume();
        nextFrameNs = SDL_GetTicksNS();
    };

    // Tells the core each port's device from the input settings (CONFIG > DEVICES); the
    // Session skips ports whose device doesn't change.
    const auto applyPortDevices = [&] {
        if (netplay.active()) return;
        if (!session.loaded()) return;
        for (unsigned port = 0; port < config::kPlayers; ++port) {
            session.setPortDevice(port,
                                  static_cast<unsigned>(settings.input.players[port].coreDevice));
        }
    };

    platform::ExternalLauncher launcher;
    const platform::ExternalEmulator* launched = nullptr;
    // Favourites and play time. A run of a fixed length (--frames) isn't somebody playing.
    library::History history(dataDir_.empty() || options_.frames > 0 ? fs::path{}
                                                                     : dataDir_ / "history.txt");
    library::PlayTimer playTime(history);
    library::PlayTimer edenTime(history);
    // --- The library ---
    // Goes from the game to the library's pause menu, or to the library itself.
    LibraryScreen::Actions libraryActions;
    std::optional<LibraryScreen> library;
    std::function<void()> showDataFolder;
    if (platform::currentOs() == platform::Os::Windows && !dataDir_.empty()) {
        showDataFolder = [&] {
            library->view().ask({
                "retroZ data folder",
                platform::pathToUtf8(dataDir_),
                {{"Open folder",
                  [&] {
                      if (!platform::openWindowsFolder(dataDir_)) {
                          library->say("Could not open data folder",
                                       platform::pathToUtf8(dataDir_));
                      }
                  }},
                 {"Close", {}}},
            });
        };
    }
    if (withLibrary) {
        library.emplace(settings, history, dataDir_.empty() ? fs::path{} : dataDir_ / "library.idx",
                        LibraryScreen::Actions{
                            .play = [&](const fs::path& game) { libraryActions.play(game); },
                            .classicMenus = [&] { libraryActions.classicMenus(); },
                            .resume = [&] { libraryActions.resume(); },
                            .saveState = [&] { libraryActions.saveState(); },
                            .loadState = [&] { libraryActions.loadState(); },
                            .reset = [&] { libraryActions.reset(); },
                            .closeGame = [&] { libraryActions.closeGame(); },
                            .showDataFolder = std::move(showDataFolder),
                        },
                        portableRoot_);
    }
    // Shows what is there when no game runs: the pause menu over a loaded game or the library, or
    // the ZSNES GUI. showGui() has to be called first.
    const auto showLibrary = [&](bool pauseMenu) {
        if (!library) return;
        classicMenus = false;
        library->redraw();
        library->recordsChanged();
        if (session.loaded()) {
            library->setPaused(loadedRom, loadedSystem ? loadedSystem->key : std::string_view{},
                               loadedSystem ? loadedSystem->name : std::string_view{});
        } else {
            library->clearPaused();
        }
        if (pauseMenu && session.loaded())
            library->view().showPauseMenu();
        else
            library->view().showLibrary();
    };
    // Takes the loaded game out, with its battery save and automatic state written.
    const auto unloadGame = [&] {
        if (netplay.active()) netplay.stop();
        if (!dumpPath.empty()) finishDump({});
        storeInput();
        inGame.beforeUnload(wallClock()); // AUTO STATE SAVE/LOAD
        playTime.stop();
        audio.close();
        showSaveError(session.unload());
        presenter.clear();
        shader.resetStream();
        // A game's own input settings replace the global ones while it is loaded.
        settings.input = globalInput;
        editingGameInput = false;
        loadedRom.clear();
        loadedSystem = nullptr;
    };
    fs::path sufamiCartB;
    const auto startExternal = [&](platform::EmulatorId id, const fs::path& game,
                                   std::string_view console) {
        if (options_.frames > 0 || options_.printHash) {
            showError(options_, externalWindowOnly(id));
            return false;
        }
        const auto executable = platform::pathFromUtf8(externalPath(id, settings.paths));
        auto target = game;
        if (id == platform::EmulatorId::PCSX2 && file::extensionLower(game) == "cue") {
            target = systems::cueDataFile(game);
        }
        const auto error = target.empty()
                               ? "Open the PlayStation 2 disc as an ISO, CHD or single-track BIN"
                               : launcher.start(id, executable, target);
        if (!error.empty()) {
            if (libraryVisible()) {
                log::error("{}", error);
                library->say("The game didn’t start", error);
            } else {
                showError(options_, error);
            }
            return false;
        }
        launched = &platform::emulator(id);
        log::info("Launched {} for {}", launched->name, platform::pathToUtf8(game));
        edenTime.start({console, game}, wallClock());
        if (life.state() == AppState::Running) {
            life.transition(AppState::PausedGUI, std::format("{} launched", launched->name));
            showGui();
        }
        if (!classicMenus) showLibrary(false);
        input.releaseAll();
        input.clearTaps();
        return true;
    };

    // Prefer the available libretro core. A standalone emulator keeps the existing session.
    const auto loadCheckedGame = [&](GameFile game, const fs::path& cartB = {},
                                     bool loadAutoState = true) {
        const auto& requested = game.requested;
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return false;
        }
        if (launcher.active()) return false;
        if (usesEden(options_, requested)) {
            return startExternal(platform::EmulatorId::Eden, requested, library::kSwitch);
        }
        const auto& rom = game.path;
        const auto reportError = [&](const std::string& error, bool retry = false) {
            // The player sees it in the library; a run with a set length has nobody to ask.
            if (withLibrary && !classicMenus && options_.frames == 0) {
                log::error("{}: {}", platform::pathToUtf8(requested), error);
                if (life.state() == AppState::Running) {
                    life.transition(AppState::PausedGUI, "failed load");
                    showGui();
                }
                showLibrary(false);
                if (retry) {
                    library->view().ask({
                        "The game file is unavailable",
                        error,
                        {{"Cancel", {}},
                         {"Retry", [&, requested] { libraryActions.play(requested); }}},
                    });
                    log::debug("Library: offered file retry");
                } else {
                    library->say("The game didn’t start",
                                 std::format("{}: {}", platform::pathToUtf8(requested.filename()),
                                             error == emu::kUnsupportedFile
                                                 ? "retroZ can’t play this kind of file."
                                                 : error));
                }
                return;
            }
            if (error == emu::kUnsupportedFile) {
                log::error("{}: {}", error, platform::pathToUtf8(requested));
                if (life.state() == AppState::Running) {
                    life.transition(AppState::PausedGUI, "unsupported file");
                    showGui();
                }
                gui.showMessage(error);
            } else {
                showError(options_, error);
            }
        };
        if (!game.readable) {
            const auto& unavailable = game.unavailable.empty() ? requested : game.unavailable;
            reportError(std::format("Could not open {}. Reconnect its drive or make the file "
                                    "available offline, then try again.",
                                    platform::pathToUtf8(unavailable)),
                        true);
            return false;
        }
        fs::path core;
        auto& selection = game.selection;
        if (auto err = applyGameSettings(rom, settings, selection, std::move(game.detectionError));
            !err.empty()) {
            reportError(err);
            return false;
        }
        // Nothing shows which system the disc is for: ask. A run of a fixed length (--frames)
        // has nobody to ask, and takes the first.
        if (!selection.choices.empty() && !options_.corePath && options_.frames == 0) {
            log::info("Asking which system {} is for", platform::pathToUtf8(rom.filename()));
            if (life.state() == AppState::Running) {
                life.transition(AppState::PausedGUI, "unknown disc");
                showGui();
            }
            if (withLibrary && !classicMenus) {
                showLibrary(false);
                library::ui::Prompt question{
                    "Which console is this disc for?",
                    std::format("“{}” doesn’t say, so retroZ remembers what you choose.",
                                platform::pathToUtf8(rom.stem())),
                    {},
                    true};
                for (const auto* system : selection.choices) {
                    question.buttons.push_back({std::string(system->name), [&actions, rom, system] {
                                                    actions.requestDisc(rom, system->id, {});
                                                }});
                }
                question.buttons.push_back({"Cancel", {}});
                library->view().ask(std::move(question));
                return false;
            }
            gui.askDiscSystem(rom, selection.choices);
            return false;
        }
        const bool superGameBoy = useSuperGameBoy(settings, rom, selection);
        const auto extraCoreDir = platform::pathFromUtf8(settings.paths.cores);
        if (auto err =
                resolveCore(selection, core, extraCoreDir, addOnCore(selection, superGameBoy));
            !err.empty()) {
            if (const auto external = externalFallback(options_, selection)) {
                if (selection.archive) {
                    reportError("Extract the game before opening it in an external emulator.");
                    return false;
                }
                return startExternal(*external, rom, selection.system->key);
            }
            reportError(err);
            return false;
        }
        const auto biosError = options_.corePath
                                   ? std::string{}
                                   : missingGameBios(settings, selection, superGameBoy, core);
        if (!biosError.empty()) {
            log::error("{} BIOS not found. {}", selection.system->name, biosError);
            if (life.state() == AppState::Running) {
                life.transition(AppState::PausedGUI, "missing BIOS");
                showGui();
            }
            const auto openBiosWindow = [&gui, id = superGameBoy ? systems::SystemId::SNES
                                                                 : selection.system->id] {
                gui.openWindow(gui::WindowId::Bios);
                static_cast<gui::BiosScreen&>(gui.screen(gui::WindowId::Bios)).showSystem(id);
            };
            if (withLibrary && !classicMenus) {
                showLibrary(false);
                library->view().ask({std::format("{} games need a BIOS", selection.system->name),
                                     biosError,
                                     {{"Cancel", {}}, {"Set up the BIOS…", [&, openBiosWindow] {
                                                           libraryActions.classicMenus();
                                                           openBiosWindow();
                                                       }}}});
                return false;
            }
            openBiosWindow();
            std::string key(selection.system->id == systems::SystemId::SegaCD
                                ? selection.system->name
                                : selection.system->key);
            std::ranges::transform(key, key.begin(), [](unsigned char c) {
                return static_cast<char>(std::toupper(c));
            });
            if (superGameBoy) key = "SUPER GAME BOY";
            if (selection.extension == "st") key = "SUFAMI TURBO";
            gui.showMessage(key + " BIOS NOT FOUND.");
            return false;
        }

        life.transition(AppState::Loading, "load " + platform::pathToUtf8(rom.filename()));
        unloadGame();
        session.setDirs(sessionDirs(dataDir_, options_, settings.paths));
        session.setSramWritable(!settings.saves.noSaveSram);
        session.setAutoPatch(game.autoPatch.value_or(settings.options.autoPatch));
        const auto* sidecars = game.autoPatch.value_or(false) ? &game.sidecars : nullptr;
        const auto sgbBios =
            superGameBoy ? platform::pathFromUtf8(settings.paths.bios) / superGameBoyBios(settings)
                         : fs::path{};
        if (auto err = loadContent(session, core, rom, selection, options_.corePath.has_value(),
                                   sgbBios, cartB, sidecars);
            !err.empty()) {
            gui.setGameInfo({});
            SDL_SetWindowTitle(sdl.window, kAppName);
            life.transition(AppState::NoGameGUI, "load failed");
            showGui();
            reportError(err);
            configurePacing();
            return false;
        }
        SDL_SetWindowTitle(
            sdl.window,
            std::format("{} - {}", kAppName, platform::pathToUtf8(rom.filename())).c_str());
        // ZSNES remembers where the last game came from (ZRomPath).
        settings.load.dir = platform::pathToUtf8(rom.parent_path());
        loadedRom = rom;
        sufamiCartB = cartB;
        loadedSystem = session.system();
        if (const auto* info = session.coreInfo()) {
            const std::string systemName = loadedSystem ? std::string(loadedSystem->name) : "";
            gui.setGameInfo({info->name, info->version,
                             std::string(systems::knownCoreLicense(info->name)), systemName,
                             loadedSystem ? std::optional(loadedSystem->id) : std::nullopt});
            if (settings.options.logRomInfo) {
                log::info("ROM: {} ({} core {} {})", platform::pathToUtf8(rom.filename()),
                          systemName, info->name, info->version);
            }
        }
        // GAME SPECIFIC input, if this game has its own.
        {
            config::Settings gameSettings;
            gameSettings.input = settings.input;
            if (loadedSystem) {
                gameSettings.input = defaultSystemInput(gameSettings.input, *loadedSystem);
                config::ConfigFile::overlay(systemInputPath(dataDir_, *loadedSystem), gameSettings);
                gameSettings.input.gameSpecific = false;
            }
            systemInput = gameSettings.input;
            config::ConfigFile::overlay(gameConfigPath(dataDir_, rom, loadedSystem), gameSettings);
            editingGameInput = gameSettings.input.gameSpecific;
            settings.input = editingGameInput ? gameSettings.input : systemInput;
            input.configure(settings.input);
            applyPortDevices();
        }
        const int scale = config::kVideoModes[static_cast<std::size_t>(settings.video.mode)].scale;
        const bool portrait = settings.video.arcadePortraitWindow && (arcadeRotation() & 1u) != 0;
        if (scale > 0 && (!withLibrary || portrait)) setWindowedSize(scale);
        classicMenus = false;
        configurePacing();
        inGame.gameLoaded(rom, loadedSystem, loadAutoState);
        playTime.start({loadedSystem ? loadedSystem->key : std::string_view{}, rom}, wallClock());
        life.transition(AppState::Running, "loaded");
        input.releaseAll();
        speed = SpeedMeter{};
        if (playingInWindow()) {
            resumeAudio();
        } else {
            pauseAudio();
            speed.pause();
        }
        return true;
    };

    const auto loadGame = [&](const fs::path& requested, const fs::path& cartB = {},
                              bool loadAutoState = true) {
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return false;
        }
        if (launcher.active()) return false;
        if (!usesEden(options_, requested))
            return loadCheckedGame(checkGameFile(requested), cartB, loadAutoState);
        GameFile external;
        external.requested = requested;
        return loadCheckedGame(std::move(external));
    };

    const bool checkGamesInBackground = platform::currentOs() == platform::Os::Windows &&
                                        options_.frames == 0 && !options_.printHash;
    GameOpen gameOpen;
    std::function<void()> onGameOpened;
    bool openInLibrary = false;
    bool resumeIfLoaded = false;
    constexpr std::string_view openingTitle = "Opening game";
    constexpr std::string_view openingMessage = "OPENING GAME. ESC CANCELS.";
    const auto clearOpenNotice = [&] {
        if (openInLibrary && library->view().asking(openingTitle)) {
            library->view().dismissPrompt();
        } else if (!openInLibrary && gui.message() == openingMessage) {
            gui.showMessage("");
        }
    };
    const auto cancelOpen = [&] {
        gameOpen.cancel();
        clearOpenNotice();
        onGameOpened = {};
    };
    std::function<void()> afterSaves;
    bool savingInLibrary = false;
    bool quittingAfterSaves = false;
    bool autoStateRequestedBeforeExit = false;
    constexpr std::string_view savingTitle = "Saving the current game";
    constexpr std::string_view savingMessage = "WAITING FOR SAVES. ESC CANCELS THE ACTION.";
    const auto clearSaveNotice = [&] {
        if (savingInLibrary && library->view().asking(savingTitle)) {
            library->view().dismissPrompt();
        } else if (!savingInLibrary && gui.message() == savingMessage) {
            gui.showMessage("");
        }
    };
    const auto cancelAfterSaves = [&] {
        quittingAfterSaves = false;
        autoStateRequestedBeforeExit = false;
        if (!afterSaves) return;
        clearSaveNotice();
        afterSaves = {};
    };
    const auto notifyBatteryError = [&](std::string_view error, bool offerRetry = false) {
        log::error("Could not save SRAM: {}", error);
        inGame.osd().show("COULD NOT WRITE BATTERY SAVE. SEE RETROZ.LOG.", 240);
        if (libraryVisible() && !offerRetry && !library->view().asking()) {
            library->say("The battery save could not be written", std::string(error));
        } else if (life.guiVisible() && !libraryVisible() && !gameOpen.pending()) {
            gui.showMessage("COULD NOT WRITE BATTERY SAVE. SEE RETROZ.LOG.", 240);
        }
    };
    const auto notifyStateError = [&] {
        if (libraryVisible()) {
            library->say("The state could not be written",
                         "The current game is still open. Restore access to the state folder "
                         "before trying again.");
        } else if (life.guiVisible()) {
            gui.showMessage("UNABLE TO SAVE STATE.");
        }
    };
    const auto saveBefore = [&](std::function<void()> action, bool quitting = false,
                                bool autoStateRequested = false) {
        inGame.cancelStateLoad();
        if (backgroundSaveFiles && session.loaded()) {
            // The saves below are of the player's own game, not a movie's or a shared one.
            if (netplay.active()) {
                netplay.stop();
                inGame.cheatsChanged();
                applyPortDevices();
            }
            inGame.stopMovie();
            if (const auto error = session.requestSramSave(); !error.empty()) {
                notifyBatteryError(error);
                return;
            }
            if (!autoStateRequested && !inGame.stateSavePending()) {
                if (!inGame.requestAutoState(wallClock())) {
                    notifyStateError();
                    return;
                }
                autoStateRequested = true;
            }
            const bool writingState = inGame.stateSavePending();
            if (session.sramSavePending() || writingState) {
                if (life.state() == AppState::Running) {
                    life.transition(AppState::PausedGUI, "waiting for saves");
                    showGui();
                }
                afterSaves = std::move(action);
                quittingAfterSaves = quitting;
                autoStateRequestedBeforeExit = autoStateRequested;
                const char* saveKind = writingState ? "state" : "battery";
                log::debug("Waiting for the {} save before leaving the game", saveKind);
                savingInLibrary = libraryVisible();
                if (savingInLibrary) {
                    showLibrary(false);
                    library->view().ask(
                        {std::string(savingTitle),
                         std::format("Waiting for the {} save before leaving this game.", saveKind),
                         {{"Cancel", {}}}});
                } else {
                    gui.showMessage(gui::GuiText::label(savingMessage));
                }
                return;
            }
        }
        action();
    };
    requestQuit = [&](std::string_view reason) {
        if (quittingAfterSaves) return;
        if (gameOpen.pending()) cancelOpen();
        cancelAfterSaves();
        saveBefore(
            [&, reason] {
                life.transition(AppState::Shutdown, reason);
                running = false;
            },
            true);
    };
    const auto finishOpen = [&](GameFile game, bool resume, const std::function<void()>& done) {
        if (resume && session.loaded() && game.path == loadedRom) {
            resumeGame();
        } else if (!game.readable) {
            loadCheckedGame(std::move(game));
        } else {
            saveBefore([&, game = std::move(game), done]() mutable {
                if (loadCheckedGame(std::move(game)) && done) done();
            });
        }
    };
    const auto openGame = [&](const fs::path& requested, std::function<void()> done,
                              bool resume = false) {
        if (launcher.active()) return;
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return;
        }
        inGame.cancelStateLoad();
        if (gameOpen.pending()) cancelOpen();
        cancelAfterSaves();
        if (resume && session.loaded()) {
            std::error_code ec;
            if (fs::absolute(requested, ec).lexically_normal() == loadedRom && !ec) {
                resumeGame();
                return;
            }
        }
        if (usesEden(options_, requested)) {
            if (loadGame(requested) && done) done();
        } else if (!checkGamesInBackground) {
            finishOpen(checkGameFile(requested), resume, done);
        } else {
            const bool wasRunning = life.state() == AppState::Running;
            if (wasRunning) {
                life.transition(AppState::PausedGUI, "opening game");
                showGui();
                if (!classicMenus) showLibrary(false);
            }
            openInLibrary = libraryVisible();
            if (openInLibrary) {
                library->view().ask({std::string(openingTitle),
                                     "Checking " + platform::pathToUtf8(requested.filename()),
                                     {{"Cancel", {}}}});
            }
            resumeIfLoaded = resume;
            onGameOpened = std::move(done);
            gameOpen.request(requested,
                             {settings.options.autoPatch, options_.corePath.has_value()});
        }
    };

    actions.onStartNetplay = [&](bool hosting, std::string_view address, unsigned delay) {
        actions.netplayError.clear();
        if (!settings.options.allowNetworkAccess) {
            actions.netplayError = "ENABLE ALLOW NETWORK ACCESS IN OPTIONS.";
            return;
        }
        if (!dumpPath.empty()) {
            actions.netplayError = "STOP THE VIDEO DUMP FIRST.";
            return;
        }
        if (auto error = emu::Netplay::eligibility(session); !error.empty()) {
            actions.netplayError = std::move(error);
            return;
        }
        const auto rom = loadedRom;
        const auto second = sufamiCartB;
        if (!loadGame(rom, second, false)) {
            actions.netplayError = "COULD NOT RELOAD THE GAME.";
            return;
        }
        // Both players begin at the same power-on boundary. Autoloaded states, cheats and
        // interactive inputs are excluded from the initial emulation frames.
        session.applyCheats({});
        for (int i = 0; i < 3; ++i) session.runNetplayFrame({}, true);
        soundBuffer.clear();
        classicMenus = true;
        life.transition(AppState::PausedGUI, "netplay setup");
        showGui();
        gui.openWindow(gui::WindowId::NetPlay);
        actions.netplayError =
            hosting ? netplay.host(emu::Netplay::kPort, delay) : netplay.join(address, delay);
        if (!netplay.active()) inGame.cheatsChanged();
    };
    actions.onStopNetplay = [&] {
        actions.netplayError.clear();
        netplay.stop();
        inGame.cheatsChanged();
        applyPortDevices();
    };
    inGame.runNetplay = [&] {
        input.poll();
        const auto buttons = std::bit_cast<std::uint16_t>(
            input.state(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK));
        const bool advanced = netplay.tick(buttons, true);
        if (!netplay.active()) {
            inGame.osd().show(netplay.status());
            inGame.cheatsChanged();
            applyPortDevices();
        }
        return advanced;
    };

    actions.onResume = [&] {
        if (gameOpen.pending()) cancelOpen();
        cancelAfterSaves();
        resumeGame();
    };
    actions.onQuit = [&] { requestQuit("quit from GUI"); };
    actions.onReset = [&] {
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return;
        }
        if (session.movieMode() != emu::MovieMode::Inactive) {
            gui.showMessage("STOP THE CURRENT MOVIE FIRST.");
            return;
        }
        if (gameOpen.pending()) cancelOpen();
        cancelAfterSaves();
        inGame.cancelStateLoad();
        log::info("Reset (GAME > RESET)");
        session.reset();
        shader.resetStream();
        resumeGame();
    };
    // VIDEO CONFIG's mode: a window of a given size, or fullscreen.
    int appliedMode = settings.video.mode;
    auto applyVideoMode = [&] {
        const config::VideoMode& m =
            config::kVideoModes[static_cast<std::size_t>(settings.video.mode)];
        const bool fullscreen = m.scale == 0;
        if ((fullscreen && !SDL_SetWindowFullscreenMode(sdl.window, nullptr)) ||
            !SDL_SetWindowFullscreen(sdl.window, fullscreen)) {
            log::warn("Could not apply video mode {}: {}", m.name, SDL_GetError());
            settings.video.mode = appliedMode;
            if (life.guiVisible())
                gui.showMessage("COULD NOT SET VIDEO MODE.");
            else
                inGame.osd().show("COULD NOT SET VIDEO MODE.");
            return;
        }
        // Leaving fullscreen, the library's window has the size it had before.
        const bool wasFullscreen =
            config::kVideoModes[static_cast<std::size_t>(appliedMode)].scale == 0;
        if (!fullscreen && !(withLibrary && wasFullscreen)) setWindowedSize(m.scale);
        appliedMode = settings.video.mode;
        log::info("Video mode: {}", m.name);
        configurePacing();
    };
    actions.onVideoModeChanged = applyVideoMode;
    // SwitchFullScreen: back and forth between the last windowed and fullscreen modes.
    actions.onFullscreen = [&] {
        auto& v = settings.video;
        const bool fullscreen = config::kVideoModes[static_cast<std::size_t>(v.mode)].scale == 0;
        const int candidate = fullscreen ? v.previousWindowed : v.previousFullscreen;
        const bool candidateFullscreen =
            config::kVideoModes[static_cast<std::size_t>(candidate)].scale == 0;
        v.mode = candidateFullscreen == fullscreen ? (fullscreen ? 2 : 5) : candidate;
        applyVideoMode();
    };
    actions.onMinimize = [&] { SDL_MinimizeWindow(sdl.window); };
    actions.onLoad = [&](const fs::path& rom) { return loadGame(rom); };
    actions.onLinkSufami = [&](const fs::path& path) {
        if (!actions.canLinkSufami() || options_.corePath || file::extensionLower(path) != "st")
            return false;
        if (discKey(loadedRom) == discKey(path)) {
            gui.showMessage("CHOOSE A DIFFERENT CARTRIDGE FOR SLOT B.");
            return false;
        }
        const auto first = loadedRom;
        return loadGame(first, path);
    };
    actions.superGameBoyFn = [&](const fs::path& path) {
        return settings.superGameBoyGames.contains(discKey(path));
    };
    actions.onToggleSuperGameBoy = [&](const fs::path& path) {
        auto key = discKey(path);
        if (settings.superGameBoyGames.erase(key) == 0) {
            settings.superGameBoyGames.insert(std::move(key));
        }
    };
    actions.onRequestGame = [&](const fs::path& rom, std::function<void()> done) {
        openGame(rom, std::move(done));
    };
    actions.onRequestDisc = [&](const fs::path& rom, systems::SystemId system,
                                std::function<void()> done) {
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return;
        }
        saveBefore([&, rom, system, done = std::move(done)] {
            // Remembered only if it loads, so a wrong choice can be made again.
            const std::string key = discKey(rom);
            settings.discSystems[key] = systems::forId(system)->key;
            if (loadGame(rom)) {
                if (done) done();
            } else {
                settings.discSystems.erase(key);
            }
        });
    };
    actions.onSaveConfig = saveSettings;
    // Settings that take effect immediately.
    bool appliedVsync = settings.video.vsync;
    bool appliedAdaptive = settings.video.adaptiveSync;
    auto applyScreenSaver = [&] {
        if (settings.options.disableScreenSaver) {
            SDL_DisableScreenSaver();
        } else {
            SDL_EnableScreenSaver();
        }
    };
    actions.onSettingsChanged = [&] {
        downloads.setAllowed(settings.options.allowNetworkAccess);
        if (!settings.options.allowNetworkAccess && netplay.active()) actions.stopNetplay();
        inGame.settingsChanged();
        if (settings.options.disableScreenSaver == SDL_ScreenSaverEnabled()) applyScreenSaver();
        if (settings.video.vsync != appliedVsync ||
            settings.video.adaptiveSync != appliedAdaptive) {
            appliedVsync = settings.video.vsync;
            appliedAdaptive = settings.video.adaptiveSync;
            configurePacing();
        }
        if (loadedSystem) {
            if (editingGameInput && !settings.input.gameSpecific) settings.input = systemInput;
            editingGameInput = settings.input.gameSpecific;
            if (!editingGameInput) systemInput = settings.input;
        }
        input.configure(settings.input);
        applyPortDevices();
        session.setSramWritable(!settings.saves.noSaveSram);
        session.setAutoPatch(settings.options.autoPatch);
    };
    actions.coreOptionsFn = [&]() -> CoreOptions* {
        return session.loaded() ? &session.options() : nullptr;
    };
    actions.coreNameFn = [&]() -> std::string {
        const auto* info = session.coreInfo();
        return info ? info->name : std::string{};
    };
    actions.game = &inGame;
    actions.session = &session;
    actions.stateSlotFn = [&] { return inGame.slot(); };
    actions.setStateSlotFn = [&](int slot) { inGame.setSlot(slot); };
    actions.onSaveState = [&] { inGame.saveState(wallClock()); };
    actions.onLoadState = [&] { inGame.loadState(); };
    session.onMovieFinished = [&](std::string_view message) {
        inGame.movieFinished(message);
        if (dumpFromMovie) finishDump({});
    };
    actions.dumpingVideoFn = [&] { return !dumpPath.empty(); };
    actions.onMovieAction = [&](gui::MovieAction action, int slot, emu::MovieStart start,
                                bool effects) {
        std::string error;
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return false;
        }
        if (!dumpPath.empty() && action != gui::MovieAction::Stop) {
            gui.showMessage("STOP THE VIDEO DUMP FIRST.");
            return false;
        }
        switch (action) {
        case gui::MovieAction::Play: error = inGame.playMovie(slot); break;
        case gui::MovieAction::Record:
            if (start == emu::MovieStart::Power &&
                session.movieMode() == emu::MovieMode::Inactive && session.supportsStates()) {
                const fs::path rom = loadedRom;
                const fs::path cartB = sufamiCartB;
                if (!loadGame(rom, cartB, false)) return false;
            }
            error = inGame.recordMovie(slot, start);
            break;
        case gui::MovieAction::Stop:
            error = inGame.stopMovie();
            if (!dumpPath.empty()) {
                if (finishDump({}))
                    gui.showMessage("VIDEO DUMP FINISHED.");
                else
                    gui.showMessage("VIDEO DUMP STOPPED. SEE LOG.");
            } else if (error.empty()) {
                gui.showMessage("MOVIE FINISHED.");
            }
            break;
        case gui::MovieAction::DumpLive:
        case gui::MovieAction::DumpMovie:
            if (session.movieMode() != emu::MovieMode::Inactive) {
                error = "STOP THE CURRENT MOVIE FIRST.";
                break;
            }
            if (effects && prepareDumpEffects) error = prepareDumpEffects();
            if (error.empty() && action == gui::MovieAction::DumpMovie) {
                error = inGame.playMovie(slot);
            }
            if (error.empty()) {
                auto name = loadedRom.stem();
                name += std::format("-{}-{}.avi", wallClock(), SDL_GetTicksNS());
                dumpPath = platform::pathFromUtf8(settings.paths.screenshots) / name;
                dumpFromMovie = action == gui::MovieAction::DumpMovie;
                session.setCaptureActive(true);
                if (!dumpFromMovie) {
                    inGame.resumeLiveDump();
                    inGame.osd().show("DUMPING VIDEO.");
                }
            } else {
                dumpShader.reset();
                dumpPost.reset();
                dumpFilters.reset();
                dumpPresenter.reset();
            }
            break;
        }
        if (!error.empty()) {
            gui.showMessage(gui::GuiText(error));
            return false;
        }
        soundBuffer.clear();
        shader.resetStream();
        return true;
    };
    actions.inputLabelFn = [&](unsigned port, unsigned button) {
        return session.inputLabel(port, button);
    };
    actions.setCoreOptionFn = [&](const std::string& key, const std::string& value) {
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return;
        }
        if (session.movieMode() != emu::MovieMode::Inactive) {
            gui.showMessage("STOP THE CURRENT MOVIE FIRST.");
            return;
        }
        const auto* info = session.coreInfo();
        if (!info || !session.options().find(key)) return; // not this core's option
        settings.coreOptions[coreKey(info->name)][key] = value;
        session.setOptionOverride(key, value);
    };
    actions.onReloadGame = [&] {
        if (netplay.active()) {
            gui.showMessage("DISCONNECT NETPLAY FIRST.");
            return;
        }
        if (!session.loaded() || loadedRom.empty()) return;
        if (session.movieMode() != emu::MovieMode::Inactive) {
            gui.showMessage("STOP THE CURRENT MOVIE FIRST.");
            return;
        }
        std::vector<std::uint8_t> place;
        if (auto err = session.serializeState(place); !err.empty()) {
            // Loading would lose the player's place, so leave that to them.
            log::warn("Can't reload the game where it is: {}", err);
            gui.showMessage("LOAD THE GAME AGAIN FOR THIS TO TAKE EFFECT.");
            return;
        }
        log::info("Loading the game again for its video settings");
        const fs::path rom = loadedRom;
        const fs::path cartB = sufamiCartB;
        saveBefore([&, rom, cartB, place = std::move(place)] {
            if (!loadGame(rom, cartB)) return;
            session.runFrame(); // Dolphin starts its console in the first frame
            soundBuffer.clear();
            if (auto err = session.unserializeState(place, false); !err.empty()) {
                log::error("Could not go back to where the game was: {}", err);
                inGame.osd().show("THE GAME STARTED OVER: ITS PLACE COULD NOT BE KEPT.");
            }
        });
    };
    applyScreenSaver();

    libraryActions.play = [&](const fs::path& game) {
        openGame(game, [&, game] { gui.rememberGame(game); }, true);
    };
    libraryActions.classicMenus = [&] {
        classicMenus = true;
        gui.showMessage("ESC GOES BACK TO THE LIBRARY.", 150);
    };
    libraryActions.resume = [&] {
        cancelAfterSaves();
        if (session.loaded()) resumeGame();
    };
    // Back in the game, which shows whether it worked.
    libraryActions.saveState = [&] {
        inGame.saveState(wallClock());
        resumeGame();
    };
    libraryActions.loadState = [&] {
        inGame.loadState();
        resumeGame();
    };
    libraryActions.reset = [&] { actions.onReset(); };
    libraryActions.closeGame = [&] {
        if (!session.loaded()) return;
        saveBefore([&] {
            life.transition(AppState::Loading, "close game");
            unloadGame();
            input.configure(settings.input);
            gui.setGameInfo({});
            SDL_SetWindowTitle(sdl.window, kAppName);
            life.transition(AppState::NoGameGUI, "game closed");
            showGui();
            showLibrary(false);
        });
    };
    if (library) library->scan();

    if (options_.romPath) {
        const auto& rom = *options_.romPath;
        const bool external = usesEden(options_, rom);
        if (checkGamesInBackground && !external) {
            // Explorer and command-line launches need the event loop while the path is checked.
            showGui();
            showLibrary(false);
            configurePacing();
            openGame(rom, [&gui, rom] { gui.rememberGame(fs::absolute(rom)); });
        } else if (loadGame(rom)) {
            gui.rememberGame(fs::absolute(rom));
            if (launcher.active()) {
                showGui();
                showLibrary(false);
                configurePacing();
            }
        } else if (options_.frames > 0 || external) {
            return 1;
        } else if (withLibrary) {
            configurePacing(); // the library says what is wrong
        } else if (!gui.isOpen(gui::WindowId::Bios) && !gui.isOpen(gui::WindowId::DiscSystem)) {
            gui.openWindow(gui::WindowId::Load);
        }
    } else {
        // Like ZSNES started without a game: the GUI, with the Load window open.
        showGui();
        if (withLibrary)
            showLibrary(false);
        else
            gui.openWindow(gui::WindowId::Load);
        configurePacing();
    }

    // --- Main loop -------------------------------------------------------------------------
    bool textInput = false;
    int frames = 0;
    video::Rect guiViewport;
    bool cursorHidden = false;
    std::uint64_t guiClockNs = SDL_GetTicksNS();

    // Maps a window position (in points) to GUI coordinates. GUI row 0 is never shown, so the
    // top screen row is y = 1 (see gui/Canvas.h).
    auto toGuiCoords = [&](float wx, float wy, bool& inside) {
        const float density = SDL_GetWindowPixelDensity(sdl.window);
        const double px = wx * density;
        const double py = wy * density;
        const video::Rect& vp = guiViewport;
        inside = vp.width > 0 && vp.height > 0 && px >= vp.x && py >= vp.y &&
                 px < vp.x + vp.width && py < vp.y + vp.height;
        if (vp.width <= 0 || vp.height <= 0) return std::pair{0, 1};
        const int gx = static_cast<int>(std::floor((px - vp.x) * gui::kGuiWidth / vp.width));
        const int gy = static_cast<int>(std::floor((py - vp.y) * gui::kGuiHeight / vp.height));
        return std::pair{gx, gy + gui::kFirstVisibleRow};
    };

    bool swallowText = false;
    auto handleGuiEvent = [&](const SDL_Event& event) {
        // A key prompt (INPUT and the hotkey boxes) takes the next key or gamepad control.
        if (gui.waitingForBinding()) {
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const SDL_Scancode sc = event.key.scancode;
                if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_F1) {
                    gui.bindingPressed(std::nullopt); // ZSNES: Esc or F1 clears/skips
                } else {
                    gui.bindingPressed(input::Binding::key(sc));
                }
                swallowText = true; // the key's text event must not reach the window
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                const int slot = input.padSlot(event.gbutton.which);
                if (slot >= 0) {
                    gui.bindingPressed(input::Binding::button(slot, event.gbutton.button));
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
                       std::abs(static_cast<int>(event.gaxis.value)) > 24000) {
                const int slot = input.padSlot(event.gaxis.which);
                if (slot >= 0) {
                    gui.bindingPressed(
                        input::Binding::axis(slot, event.gaxis.axis, event.gaxis.value < 0));
                }
            }
            return;
        }
        if (event.type == SDL_EVENT_KEY_DOWN) swallowText = false;
        if (event.type == SDL_EVENT_TEXT_INPUT && swallowText) {
            swallowText = false;
            return;
        }
        // Without a window open in the classic menus, Esc or the other mouse button goes back to
        // the library, or to the pause menu.
        if (withLibrary && gui.windows().empty()) {
            const Uint8 secondary =
                settings.gui.swapMouseButtons ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
            if ((event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
                 !event.key.repeat) ||
                (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == secondary)) {
                showLibrary(true);
                return;
            }
        }
        switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            bool inside = false;
            const auto [gx, gy] = toGuiCoords(event.motion.x, event.motion.y, inside);
            gui.mouseMoved(gx, gy);
            const bool hide = inside && !gui.systemCursor();
            if (hide != cursorHidden) {
                cursorHidden = hide;
                if (hide) {
                    SDL_HideCursor();
                } else {
                    SDL_ShowCursor();
                }
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            // SWAP L/R MBUTTONS (lhguimouse).
            const Uint8 primary =
                settings.gui.swapMouseButtons ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            const Uint8 secondary =
                settings.gui.swapMouseButtons ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
            if (event.button.button == primary) {
                bool inside = false;
                const auto [gx, gy] = toGuiCoords(event.button.x, event.button.y, inside);
                gui.mouseMoved(gx, gy);
                gui.mouseButton(event.button.down);
            } else if (event.button.button == secondary && event.button.down &&
                       settings.gui.rightClickOpensGui && session.loaded()) {
                resumeGame(); // GUIRClick: the other button leaves the GUI
            }
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL:
            // ZSNES's Windows build scrolled lists with the wheel (MouseWheel).
            if (event.wheel.y != 0) {
                const auto key = event.wheel.y > 0 ? gui::GuiKey::Up : gui::GuiKey::Down;
                const int steps = std::min(static_cast<int>(std::abs(event.wheel.y) * 3.0f), 15);
                for (int i = 0; i < std::max(steps, 1); ++i) gui.key(key);
            }
            break;
        case SDL_EVENT_KEY_DOWN: {
            // With Num Lock on, the keypad types digits (through SDL_EVENT_TEXT_INPUT).
            const bool keypadDigit = event.key.key >= SDLK_KP_1 && event.key.key <= SDLK_KP_9;
            if (keypadDigit && (event.key.mod & SDL_KMOD_NUM)) break;
            if (auto key = guiKeyFor(event.key.key)) gui.key(*key);
            break;
        }
        case SDL_EVENT_TEXT_INPUT:
            for (const char* c = event.text.text; c && *c; ++c) {
                const auto byte = static_cast<unsigned char>(*c);
                if (byte >= 0x20 && byte < 0x7F) gui.key(gui::GuiKey::Character, *c);
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (!settings.gui.gamepadControlsGui) break;
            if (auto key = guiKeyForGamepad(static_cast<SDL_GamepadButton>(event.gbutton.button))) {
                gui.key(*key);
            }
            break;
        default: break;
        }
    };

    // The F3 slot picker's keys (saveselect's testpressed): digits pick a slot on this level,
    // the arrows move, Enter or Esc close it.
    auto handlePickerKey = [&](const SDL_KeyboardEvent& key) {
        using PK = InGame::PickerKey;
        switch (key.scancode) {
        case SDL_SCANCODE_LEFT: inGame.pickerKey(PK::Left); return;
        case SDL_SCANCODE_RIGHT: inGame.pickerKey(PK::Right); return;
        case SDL_SCANCODE_UP: inGame.pickerKey(PK::Up); return;
        case SDL_SCANCODE_DOWN: inGame.pickerKey(PK::Down); return;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER: inGame.pickerKey(PK::Enter); return;
        case SDL_SCANCODE_ESCAPE: inGame.pickerKey(PK::Escape); return;
        default: break;
        }
        if (key.scancode >= SDL_SCANCODE_1 && key.scancode <= SDL_SCANCODE_0) {
            inGame.pickerDigit((key.scancode - SDL_SCANCODE_1 + 1) % 10);
        } else if (key.scancode >= SDL_SCANCODE_KP_1 && key.scancode <= SDL_SCANCODE_KP_0 &&
                   (key.mod & SDL_KMOD_NUM)) {
            inGame.pickerDigit((key.scancode - SDL_SCANCODE_KP_1 + 1) % 10);
        }
    };
    video::Frame osdFrame;
    const auto tunedDir = dataDir_.empty() ? fs::path{} : dataDir_ / "shaders" / "tuned";
    const auto showShaderError = [&](const std::string& error) {
        log::warn("Shader preset: {}", error);
        // librashader errors may include an entire GLSL diagnostic. Show the first useful
        // line in the OSD, and keep the complete diagnostic in the log.
        std::string_view line(error);
        line.remove_prefix(std::min(line.find_first_not_of(" \t\r\n"), line.size()));
        if (const auto diagnostic = line.find("ERROR: "); diagnostic != std::string_view::npos)
            line.remove_prefix(diagnostic + sizeof("ERROR: ") - 1);
        line = line.substr(0, std::min(line.find_first_of("\r\n"), line.find("\\n")));
        const auto message = std::format("SHADER: {}", line);
        if (life.guiVisible())
            gui.showMessage(message, 150);
        else
            inGame.osd().show(message);
    };
    std::string appliedShader;
    const auto shaderOverrideFor = [&](const fs::path& source) {
        return video::shaderOverridePath(tunedDir,
                                         platform::portableStoredPath(source, portableRoot_));
    };
    const auto applyShaderSelection = [&] {
        appliedShader = settings.video.shaderPreset;
        const auto path = platform::pathFromUtf8(appliedShader);
        fs::path overlay;
        if (!path.empty() && !tunedDir.empty()) {
            const auto tuned = shaderOverrideFor(path);
            std::error_code ec;
            if (fs::is_regular_file(tuned, ec)) {
                overlay = tuned;
            } else if (!portableRoot_.empty()) {
                // Keep overrides written by earlier builds accessible at their original location.
                const auto old = video::shaderOverridePath(tunedDir, path);
                if (tuned != old && fs::is_regular_file(old, ec)) {
                    overlay = old;
                    if (fs::copy_file(old, tuned, fs::copy_options::skip_existing, ec))
                        overlay = tuned;
                }
            }
        }
        if (!path.empty()) {
            settings.video.effects.filter = video::Filter::None;
            settings.video.effects.scanlines = video::Scanlines::None;
            settings.video.effects.grayscale = false;
            settings.video.effects.gamma = 0;
            settings.video.bilinear = false;
        }
        if (auto error = shader.load(path, overlay); !error.empty()) {
            showShaderError(error);
        } else if (!path.empty()) {
            log::info("Loaded shader preset {}", platform::pathToUtf8(path));
            if (!overlay.empty())
                log::debug("Loaded shader overrides {}", platform::pathToUtf8(overlay));
        }
    };
    prepareDumpEffects = [&]() -> std::string {
        if (vulkan) {
            dumpPost.emplace(vulkan->renderer());
            if (!dumpPost->ok()) return "COULD NOT START VIDEO FILTERS FOR DUMPING.";
        } else {
            dumpPresenter.emplace();
            if (!dumpPresenter->ok()) return "COULD NOT START VIDEO FILTERS FOR DUMPING.";
        }
        if (settings.video.shaderPreset.empty()) {
            if (!vulkan) dumpFilters.emplace();
            return {};
        }
        dumpShader.emplace(dataDir_, dumpPost ? &*dumpPost : nullptr);
        const auto path = platform::pathFromUtf8(settings.video.shaderPreset);
        const auto tuned = video::shaderOverridePath(tunedDir, path);
        std::error_code ec;
        const auto overlay =
            !tunedDir.empty() && fs::is_regular_file(tuned, ec) ? tuned : fs::path{};
        if (auto error = dumpShader->load(path, overlay); !error.empty()) {
            log::error("Could not start the dump's shader: {}", error);
            return "COULD NOT START THE SHADER FOR DUMPING.";
        }
        const auto live = shader.parameters();
        const auto copy = dumpShader->parameters();
        for (std::size_t i = 0; i < copy.size() && i < live.size(); ++i) {
            if (copy[i].id == live[i].id && copy[i].value != live[i].value) {
                if (auto error = dumpShader->setParameter(i, live[i].value); !error.empty()) {
                    log::warn("Video dump shader: {}", error);
                }
            }
        }
        return {};
    };
    session.onFrame = [&] {
        if (dumpPath.empty()) return;
        const auto timing = session.avInfo().timing;
        const video::Frame* picture = &session.frame();
        if (picture->pixels.empty()) return;
        video::Frame filtered;
        if (dumpPresenter || dumpPost) {
            const auto rotation = arcadeRotation();
            const auto& source = rotation ? session.unrotatedFrame() : *picture;
            const auto frame = static_cast<std::size_t>(session.frameCount());
            std::string error;
            if (dumpPost) {
                if (dumpShader) {
                    filtered = dumpShader->render(source, static_cast<int>(source.width),
                                                  static_cast<int>(source.height), frame,
                                                  static_cast<float>(timing.fps), false, error);
                } else if (settings.video.effects == video::FilterOptions{}) {
                    filtered = source;
                } else {
                    filtered = dumpPost->filter(source, settings.video.effects, frame - 1);
                }
            } else {
                dumpPresenter->upload(source);
                auto texture = dumpPresenter->texture();
                if (dumpShader) {
                    texture = dumpShader->render(texture, texture.width, texture.height, frame,
                                                 static_cast<float>(timing.fps), false, error);
                } else {
                    const auto result = dumpFilters->apply(texture, settings.video.effects);
                    if (result.failed) error = "The video filter failed";
                    texture = result.image;
                }
                if (error.empty()) filtered = video::Presenter::read(texture);
            }
            if (!error.empty()) {
                finishDump(std::move(error));
                return;
            }
            if (filtered.pixels.empty()) {
                finishDump("Could not read the filtered video frame");
                return;
            }
            if (rotation) {
                video::Frame upright;
                video::rotateFrame(filtered, rotation, upright);
                filtered = std::move(upright);
            }
            picture = &filtered;
        }
        if (!avi.open()) {
            dumpFps = timing.fps;
            dumpSampleRate = timing.sample_rate;
            if (auto error =
                    avi.start(dumpPath, picture->width, picture->height, dumpFps, dumpSampleRate);
                !error.empty()) {
                finishDump(std::move(error));
                return;
            }
        } else if (timing.fps != dumpFps || timing.sample_rate != dumpSampleRate) {
            finishDump("The core changed its frame or sample rate");
            return;
        }
        const auto error = avi.frame(*picture, dumpAudio);
        dumpAudio.clear();
        if (!error.empty()) finishDump(error);
    };
    actions.shaderDirFn = [&] {
        const auto browserStart = [&](const fs::path& root, const fs::path& pack) {
            std::error_code ec;
            if (loadedSystem && loadedSystem->handheld() && !pack.empty() &&
                fs::is_regular_file(pack / "handheld" / "lcd3x.slangp", ec)) {
                return pack / "handheld";
            }
            return root;
        };
        fs::path bundled;
        if (const auto base = platform::executableDir(); !base.empty()) {
            for (const auto& path :
                 {base / "shaders", base.parent_path() / "share" / "retroz" / "shaders"}) {
                std::error_code ec;
                if (fs::is_regular_file(path / "PRESETS.md", ec)) {
                    bundled = path;
                    break;
                }
            }
        }
        if (dataDir_.empty())
            return browserStart(bundled.empty() ? platform::homeDir() : bundled, bundled);
        const auto shadersDir = dataDir_ / "shaders";
        std::error_code ec;
        fs::create_directories(shadersDir, ec);
        if (ec) return browserStart(bundled.empty() ? platform::homeDir() : bundled, bundled);
        if (!bundled.empty()) {
            // Copy out of the package so the user's preset and #reference paths survive
            // AppImage remounts and app relocation. Never overwrite local shader edits.
            const auto dest = shadersDir / "Starter Pack";
            const auto marker = dest / ".retroz-starter-04d615b";
            if (!fs::exists(marker, ec)) {
                fs::copy(bundled, dest,
                         fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
                if (!ec) {
                    if (auto err = file::writeAtomic(marker, {}); !err.empty())
                        log::warn("Could not mark shader pack installed: {}", err);
                } else {
                    log::warn("Could not install the shader pack: {}", ec.message());
                }
            }
        }
        return browserStart(shadersDir, shadersDir / "Starter Pack");
    };
    actions.onLoadShader = [&](const fs::path& path) {
        settings.video.shaderPreset = platform::pathToUtf8(path);
        applyShaderSelection();
    };
    actions.onShaderParameter = [&](std::size_t i, float value) {
        if (auto error = shader.setParameter(i, value); !error.empty()) showShaderError(error);
    };
    actions.onSaveShader = [&] {
        if (!shader.active()) return;
        if (tunedDir.empty()) {
            showShaderError("No writable data directory");
            return;
        }
        const auto original = platform::pathFromUtf8(settings.video.shaderPreset);
        const auto dest = shaderOverrideFor(original);
        if (auto error = video::writeShaderOverride(dest, original, shader.parameters());
            !error.empty()) {
            showShaderError(error);
        } else {
            log::info("Saved shader parameters to {}", platform::pathToUtf8(dest));
            gui.showMessage("SHADER CHANGES SAVED.");
        }
    };
    bool filterWarning = false;
    const auto warnFilter = [&] {
        if (!filterWarning) {
            log::warn("Video filter unavailable; using nearest-neighbor scaling");
            filterWarning = true;
        }
    };
    const auto drawFiltered = [&](const video::Presenter& layer, int width, int height,
                                  const video::Rect& viewport, unsigned rotation = 0) {
        // A hardware-rendered frame is in the HwRenderer's texture, not the presenter's.
        const bool hwFrame = &layer == &presenter && session.hardwareFrame();
        const auto filtered =
            filters.apply(hwFrame ? hw.texture() : layer.texture(), settings.video.effects);
        if (filtered.failed && !filterWarning) {
            log::warn("Video filter unavailable; using nearest-neighbor scaling");
            if (life.guiVisible()) {
                gui.showMessage("VIDEO FILTER FAILED.");
            } else {
                inGame.osd().show("VIDEO FILTER FAILED.");
            }
        }
        filterWarning = filtered.failed;
        const bool linear = settings.video.bilinear && !filtered.failed &&
                            settings.video.effects.filter != video::Filter::Ntsc;
        layer.draw(width, height, viewport, filtered.image, linear, rotation);
    };
    std::uint64_t pickerClockNs = SDL_GetTicksNS();

    while (running) {
        SDL_Event event;
        // While minimized or suspended, block instead of spinning.
        if (minimized || systemSuspended) {
            if (launcher.active() ||
                (!systemSuspended && (netplay.active() || gameOpen.pending() || afterSaves)))
                SDL_WaitEventTimeout(nullptr, 50);
            else
                SDL_WaitEvent(nullptr);
        }

        while (SDL_PollEvent(&event)) {
            if (sdl.auxiliaryGl && event.type >= SDL_EVENT_WINDOW_FIRST &&
                event.type <= SDL_EVENT_WINDOW_LAST &&
                event.window.windowID == SDL_GetWindowID(sdl.auxiliaryGl))
                continue;
            const auto power = powerEvents.change(event);
            if (power == platform::PowerEvents::Change::Suspend) {
                if (systemSuspended) continue;
                systemSuspended = true;
                input.releaseAll();
                session.releaseKeys();
                pauseAudio();
                audio.close();
                speed.pause();
                log::debug("Windows suspended the session");
                continue;
            }
            if (power == platform::PowerEvents::Change::Resume) {
                systemSuspended = false;
                input.releaseAll();
                audio.close();
                updateOutputRate();
                resumeAudio();
                if (playingInWindow()) speed.resume();
                vsyncWrong = false;
                configurePacing();
                guiClockNs = pickerClockNs = nextFrameNs;
                log::debug("Windows resumed the session");
                continue;
            }
            if (event.type == SDL_EVENT_AUDIO_DEVICE_ADDED ||
                event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED ||
                event.type == SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED) {
                if (!event.adevice.recording) {
                    updateOutputRate();
                    if (event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED)
                        audio.deviceRemoved(event.adevice.which);
                    // SDL migrates a working stream. Retry when there was no usable output.
                    if (!audio.isOpen() && playingInWindow()) resumeAudio();
                }
                continue;
            }
            if (launcher.active()) {
                // Keep window lifecycle and controller connections current, but do not send
                // gameplay or menu input to retroZ while the external emulator is running.
                switch (event.type) {
                case SDL_EVENT_GAMEPAD_ADDED:
                case SDL_EVENT_GAMEPAD_REMOVED: input.handleEvent(event); continue;
                case SDL_EVENT_QUIT:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                case SDL_EVENT_WINDOW_MINIMIZED:
                case SDL_EVENT_WINDOW_RESTORED:
                case SDL_EVENT_WINDOW_SHOWN:
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                case SDL_EVENT_DISPLAY_REMOVED:
                case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
                case SDL_EVENT_SYSTEM_THEME_CHANGED: break;
                default: continue;
                }
            }
            // GAME FOCUS: every key but the one that ends it goes to the core.
            const bool focused = inGame.gameFocus() && !life.guiVisible();
            if (event.type == SDL_EVENT_KEY_DOWN && !focused && fullscreenShortcut(event.key)) {
                if (!event.key.repeat) {
                    actions.onFullscreen();
                    input.releaseAll();
                }
                continue;
            }
            input.handleEvent(event);
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                event.key.scancode == SDL_SCANCODE_ESCAPE && inGame.cancelStateLoad()) {
                continue;
            }
            if (afterSaves && !savingInLibrary && event.type == SDL_EVENT_KEY_DOWN &&
                !event.key.repeat && event.key.scancode == SDL_SCANCODE_ESCAPE) {
                cancelAfterSaves();
                continue;
            }
            if (gameOpen.pending() && !openInLibrary && event.type == SDL_EVENT_KEY_DOWN &&
                !event.key.repeat && event.key.scancode == SDL_SCANCODE_ESCAPE) {
                cancelOpen();
                gui.showMessage("OPEN CANCELED.");
                continue;
            }
            const bool guiWasVisible = life.guiVisible();
            if (guiWasVisible && !launcher.active()) {
                if (libraryVisible())
                    library->handleEvent(event, sdl.window);
                else
                    handleGuiEvent(event);
                if (!running) break;
            }
            if (focused && life.state() == AppState::Running &&
                (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP)) {
                const auto& key = event.key;
                const auto& focusKey =
                    settings.hotkeys[static_cast<std::size_t>(config::Hotkey::GameFocus)];
                const bool endsFocus = focusKey.kind == input::Binding::Kind::Key &&
                                       focusKey.code == static_cast<int>(key.scancode);
                if (!key.repeat && !endsFocus) {
                    session.keyEvent(key.down, input::retroKeyForScancode(key.scancode),
                                     key.down ? input::characterForKey(key.scancode, key.mod) : 0,
                                     input::retroModifiers(key.mod));
                }
                continue;
            }
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: requestQuit("window closed"); break;
            case SDL_EVENT_KEY_DOWN:
                if (inGame.pickerOpen() && !guiWasVisible) {
                    handlePickerKey(event.key);
                    break;
                }
                if (event.key.scancode == SDL_SCANCODE_ESCAPE && !event.key.repeat &&
                    !guiWasVisible && life.state() == AppState::Running) {
                    life.transition(AppState::PausedGUI, "Esc");
                    showGui();
                    showLibrary(true);
                }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
                if (!settings.gui.gamepadControlsGui || guiWasVisible ||
                    life.state() != AppState::Running)
                    break;
                const int slot = input.padSlot(event.gbutton.which);
                if (slot < 0) break;
                const bool guide = event.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE;
                // Windows can reserve Guide for Xbox Game Bar.
                const bool shortcut =
                    platform::currentOs() == platform::Os::Windows &&
                    event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER &&
                    input.held(input::Binding::button(slot, SDL_GAMEPAD_BUTTON_BACK));
                if (guide || shortcut) {
                    if (inGame.cancelStateLoad()) break;
                    if (inGame.pickerOpen()) {
                        inGame.pickerKey(InGame::PickerKey::Escape);
                        break;
                    }
                    life.transition(AppState::PausedGUI,
                                    guide ? "controller Guide" : "controller shortcut");
                    showGui();
                    showLibrary(true);
                }
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                // RCLICK OPENS GUI (GUIRClick).
                const Uint8 secondary =
                    settings.gui.swapMouseButtons ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
                if (event.button.button == secondary && settings.gui.rightClickOpensGui &&
                    !guiWasVisible && life.state() == AppState::Running) {
                    life.transition(AppState::PausedGUI, "right click");
                    showGui();
                    showLibrary(true);
                }
                break;
            }
            case SDL_EVENT_DROP_FILE:
                if (event.drop.data) {
                    const fs::path rom = platform::pathFromUtf8(event.drop.data);
                    openGame(rom, [&, rom] { gui.rememberGame(fs::absolute(rom)); });
                }
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                // PAUSE EMU IN BACKGROUND (PauseFocusChange).
                if (settings.options.pauseInBackground && !backgroundPaused) {
                    backgroundPaused = true;
                    if (life.state() == AppState::Running) {
                        input.releaseAll();
                        pauseAudio();
                        speed.pause();
                    }
                }
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                if (backgroundPaused) {
                    backgroundPaused = false;
                    if (playingInWindow()) {
                        resumeAudio();
                        speed.resume();
                    }
                    nextFrameNs = SDL_GetTicksNS();
                }
                retryVsync();
                break;
            case SDL_EVENT_WINDOW_MINIMIZED:
                minimized = true;
                pauseAudio();
                speed.pause();
                break;
            case SDL_EVENT_WINDOW_RESTORED: fitWindowToDisplay(sdl.window); [[fallthrough]];
            case SDL_EVENT_WINDOW_SHOWN:
                if (minimized) {
                    minimized = false;
                    resumeAudio();
                    if (playingInWindow()) speed.resume();
                    nextFrameNs = SDL_GetTicksNS();
                }
                retryVsync();
                break;
            case SDL_EVENT_WINDOW_RESIZED:
                if (withLibrary && (SDL_GetWindowFlags(sdl.window) &
                                    (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) == 0) {
                    settings.library.windowWidth = event.window.data1;
                    settings.library.windowHeight = event.window.data2;
                }
                break;
            case SDL_EVENT_DISPLAY_REMOVED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
                if constexpr (platform::currentOs() == platform::Os::Windows) {
                    if (event.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED &&
                        event.display.displayID != SDL_GetDisplayForWindow(sdl.window))
                        break;
                } else if (event.type == SDL_EVENT_DISPLAY_REMOVED) {
                    break;
                }
                [[fallthrough]];
            case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: fitWindowToDisplay(sdl.window); [[fallthrough]];
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                vsyncWrong = false;
                configurePacing();
                break;
            case SDL_EVENT_SYSTEM_THEME_CHANGED: gui.systemAppearanceChanged(); break;
            default: break;
            }
            // Leaving the GUI shows the OS cursor again.
            if ((!life.guiVisible() || libraryVisible()) && cursorHidden) {
                cursorHidden = false;
                SDL_ShowCursor();
            }
        }
        if (gameOpen.pending() &&
            (!life.guiVisible() ||
             (openInLibrary && (!libraryVisible() || !library->view().asking(openingTitle))))) {
            cancelOpen();
        }
        if (afterSaves &&
            (!life.guiVisible() ||
             (savingInLibrary && (!libraryVisible() || !library->view().asking(savingTitle))))) {
            cancelAfterSaves();
        }
        if (running && !systemSuspended) {
            if (const auto saved = inGame.pollStateFiles(); saved && !*saved && afterSaves) {
                cancelAfterSaves();
                notifyStateError();
            }
            if (auto result = session.pollSramSave(); result && !result->empty()) {
                if (afterSaves && !inGame.stateSavePending()) {
                    clearSaveNotice();
                    auto action = std::exchange(afterSaves, {});
                    const bool quitting = std::exchange(quittingAfterSaves, false);
                    autoStateRequestedBeforeExit = false;
                    notifyBatteryError(*result, true);
                    if (libraryVisible()) {
                        library->view().ask({
                            "The battery save could not be written",
                            std::format("{}\nReconnect the save folder or free space and retry.",
                                        *result),
                            {{"Cancel", {}},
                             {"Retry", [&, action = std::move(action),
                                        quitting] { saveBefore(action, quitting); }}},
                        });
                        log::debug("Library: offered battery save retry");
                    }
                } else {
                    cancelAfterSaves();
                    notifyBatteryError(*result);
                }
            }
            if (afterSaves && !session.sramSavePending() && !inGame.stateSavePending()) {
                clearSaveNotice();
                auto action = std::exchange(afterSaves, {});
                const bool quitting = std::exchange(quittingAfterSaves, false);
                const bool autoStateRequested = std::exchange(autoStateRequestedBeforeExit, false);
                saveBefore(std::move(action), quitting, autoStateRequested);
            }
            if (!running) break;
            if (afterSaves && !savingInLibrary && gui.message().empty()) {
                gui.showMessage(gui::GuiText::label(savingMessage));
            }
            if (auto game = gameOpen.poll()) {
                clearOpenNotice();
                auto done = std::exchange(onGameOpened, {});
                finishOpen(std::move(*game), resumeIfLoaded, done);
            }
            if (gameOpen.pending() && !openInLibrary && gui.message().empty()) {
                gui.showMessage(gui::GuiText::label(openingMessage));
            }
        }
        if (const auto code = launcher.pollExit()) {
            input.releaseAll();
            backgroundPaused = settings.options.pauseInBackground &&
                               !(SDL_GetWindowFlags(sdl.window) & SDL_WINDOW_INPUT_FOCUS);
            nextFrameNs = SDL_GetTicksNS();
            if (*code == 0) {
                log::info("{} exited normally", launched->name);
            } else {
                log::error("{} exited with status {}", launched->name, *code);
                gui.showMessage(std::format("{} exited with an error.", launched->name));
                if (libraryVisible()) {
                    library->say(
                        std::format("{} stopped with an error", launched->name),
                        std::format("It ended with status {}. Its own log may say why.", *code));
                }
            }
            if (libraryVisible()) library->recordsChanged();
        }
        playTime.tick(SDL_GetTicksNS(), playingInWindow() && session.loaded() && !inGame.paused() &&
                                            !inGame.pickerOpen() && !inGame.stateLoadPending());
        edenTime.tick(SDL_GetTicksNS(), launcher.active());
        if (std::exchange(quickLoad, false)) showLibrary(false);
        if (library) library->setPlaying(life.state() == AppState::Running);
        if (library) library->update();
        if (library && (minimized || !libraryVisible())) library->hidden();
        if (!running || minimized || systemSuspended) {
            if (running && netplay.active()) {
                netplay.tick(0, false);
                if (!netplay.active()) {
                    inGame.cheatsChanged();
                    applyPortDevices();
                    inGame.osd().show(netplay.status());
                }
            }
            input.finishDraw(false);
            continue;
        }
        if (libraryVisible() != pacedForLibrary) configurePacing();

        // Typed characters reach the GUI as text input while it is up.
        if (life.guiVisible() != textInput) {
            textInput = life.guiVisible();
            if (textInput) {
                SDL_StartTextInput(sdl.window);
            } else {
                SDL_StopTextInput(sdl.window);
            }
        }

        int drawableWidth = 0;
        int drawableHeight = 0;
        SDL_GetWindowSizeInPixels(sdl.window, &drawableWidth, &drawableHeight);
        if (netplay.active() && (life.guiVisible() || backgroundPaused)) {
            const bool hadPeer = netplay.connected();
            netplay.tick(0, false);
            if (!hadPeer && netplay.connected() && life.guiVisible()) {
                resumeGame();
                inGame.osd().show("NETPLAY CONNECTED.");
            } else if (!netplay.active()) {
                inGame.cheatsChanged();
                applyPortDevices();
                if (!life.guiVisible()) inGame.osd().show(netplay.status());
            }
        }
        const auto [frameWidth, frameHeight] = session.frameSize();
        // R modes keep the system's aspect; S modes explicitly stretch the game.
        const bool stretch =
            config::kVideoModes[static_cast<std::size_t>(settings.video.mode)].stretch;
        const bool nes = loadedSystem && loadedSystem->id == systems::SystemId::NES;
        const bool snes = loadedSystem && loadedSystem->id == systems::SystemId::SNES;
        const bool handheld = loadedSystem && loadedSystem->handheld();
        const bool legacyGui = !loadedSystem || snes;
        auto scaleMode = video::ScaleMode::AspectFit;
        if (stretch)
            scaleMode = video::ScaleMode::Stretch;
        else if (settings.video.integerScale || handheld || (nes && !settings.video.keep43))
            scaleMode = video::ScaleMode::Integer;
        const auto gameViewport = [&] {
            double aspect = 0.0;
            if (settings.video.keep43 && !handheld) {
                aspect = (nes || snes) ? 4.0 / 3.0 : session.aspectRatio();
            }
            return video::computeViewport(drawableWidth, drawableHeight,
                                          static_cast<int>(frameWidth),
                                          static_cast<int>(frameHeight), aspect, scaleMode);
        };
        // The GUI covers the game exactly when the game is 256x224. Over PSX and N64 games it
        // takes the same 4:3 area the SNES GUI does (with USE 4:3 RATIO on), whatever their
        // resolution; otherwise it fits the window with square pixels.
        const bool threeD = loadedSystem && (loadedSystem->id == systems::SystemId::PSX ||
                                             loadedSystem->id == systems::SystemId::N64 ||
                                             loadedSystem->id == systems::SystemId::GameCube ||
                                             loadedSystem->id == systems::SystemId::Wii);
        // A high-resolution theme always fits the window with square units, so its text isn't
        // stretched.
        const bool hiResGui = gui.highResolution();
        guiViewport =
            !hiResGui && legacyGui && session.loaded() && frameWidth == 256 && frameHeight == 224
                ? gameViewport()
                : video::computeViewport(
                      drawableWidth, drawableHeight, gui::kGuiWidth, gui::kGuiHeight,
                      !hiResGui && threeD && settings.video.keep43 ? 4.0 / 3.0 : 0.0,
                      video::ScaleMode::AspectFit);

        if (appliedShader != settings.video.shaderPreset) applyShaderSelection();
        const auto gameTexture = [&] {
            return session.hardwareFrame() ? hw.texture() : presenter.texture();
        };
        const auto renderShader = [&](const video::Rect& rect, bool paused) {
            std::string error;
            const bool turned = (arcadeRotation() & 1u) != 0;
            const auto image = shader.render(
                gameTexture(), turned ? rect.height : rect.width, turned ? rect.width : rect.height,
                static_cast<std::size_t>(session.frameCount()),
                static_cast<float>(session.avInfo().timing.fps), paused, error);
            if (!error.empty()) showShaderError(error);
            return image;
        };
        const auto renderVulkanShader = [&](const video::Frame& source, const video::Rect& rect,
                                            bool paused) -> const video::Frame& {
            std::string error;
            const bool turned = (arcadeRotation() & 1u) != 0;
            const auto& image = shader.render(
                source, turned ? rect.height : rect.width, turned ? rect.width : rect.height,
                static_cast<std::size_t>(session.frameCount()),
                static_cast<float>(session.avInfo().timing.fps), paused, error);
            if (!error.empty()) showShaderError(error);
            return image;
        };
        const auto drawGame = [&](bool paused) {
            const auto gameRect = gameViewport();
            if (vulkan) {
                const auto layer = video::VulkanPresenter::Layer::Game;
                const auto rotation = arcadeRotation();
                const auto& source = rotation ? session.unrotatedFrame() : session.frame();
                const auto* image = &source;
                video::Frame filtered;
                bool linear = settings.video.bilinear;
                if (shader.active()) {
                    const auto& result = renderVulkanShader(source, gameRect, paused);
                    if (!result.pixels.empty()) image = &result;
                    linear = false;
                } else if (settings.video.effects != video::FilterOptions{}) {
                    filtered = vulkanPost->filter(source, settings.video.effects,
                                                  session.frameCount() - 1);
                    if (filtered.pixels.empty()) {
                        warnFilter();
                        linear = false;
                    } else {
                        image = &filtered;
                        linear = linear && settings.video.effects.filter != video::Filter::Ntsc;
                    }
                }
                if (vulkan->upload(layer, *image))
                    vulkan->draw(layer, gameRect, false, linear, rotation);
                return;
            }
            if (!settings.video.shaderPreset.empty()) {
                auto image =
                    shader.active() ? renderShader(gameRect, paused) : video::TextureView{};
                if (!image.valid()) image = gameTexture();
                presenter.draw(drawableWidth, drawableHeight, gameRect, image, false,
                               arcadeRotation());
            } else {
                drawFiltered(presenter, drawableWidth, drawableHeight, gameRect, arcadeRotation());
            }
        };
        bool newGameFrame = false;
        if (vulkan) vulkan->clear();
        if (libraryVisible()) {
            // The pause menu lies over the game, and the library covers everything.
            if (library->view().pauseMenu())
                drawGame(true);
            else if (!vulkan)
                presenter.draw(drawableWidth, drawableHeight, {});
            library->draw(sdl.window, chromePresenter, drawableWidth, drawableHeight, vulkan.get());
            guiClockNs = SDL_GetTicksNS();
        } else if (life.guiVisible()) {
            const std::uint64_t now = SDL_GetTicksNS();
            const std::uint64_t ticks = (now - guiClockNs) * 36 / 1'000'000'000;
            guiClockNs += ticks * 1'000'000'000 / 36;
            gui.advanceTicks(static_cast<unsigned>(ticks));
            gui.setChromeSize(hiResGui ? guiViewport.width : 0, hiResGui ? guiViewport.height : 0);
            std::uint64_t backdropRevision = 0;
            if (settings.gui.filteredGui && session.loaded() && shader.active()) {
                if (vulkan) {
                    const auto& source =
                        arcadeRotation() ? session.unrotatedFrame() : session.frame();
                    if (!renderVulkanShader(source, gameViewport(), true).pixels.empty())
                        backdropRevision = shader.outputRevision();
                } else {
                    const auto backdrop = renderShader(gameViewport(), true);
                    if (backdrop.valid()) backdropRevision = backdrop.revision;
                }
            }
            if (backdropRevision != 0 && backdropRevision != backdropShaderRevision) {
                const auto filtered = shader.readOutput();
                if (const auto rotation = arcadeRotation(); rotation != 0) {
                    video::Frame upright;
                    video::rotateFrame(filtered, rotation, upright);
                    gui.updateBackdrop(&upright);
                } else {
                    gui.updateBackdrop(&filtered);
                }
                backdropShaderRevision = backdropRevision;
            } else if (backdropRevision == 0 && backdropShaderRevision != 0) {
                gui.updateBackdrop(session.loaded() ? &session.frame() : nullptr);
                backdropShaderRevision = 0;
            }
            gui.render();
            const bool filterGui = settings.gui.filteredGui && settings.video.shaderPreset.empty();
            if (vulkan) {
                const auto layer = video::VulkanPresenter::Layer::Gui;
                video::Frame processed;
                if (filterGui && settings.video.effects != video::FilterOptions{}) {
                    processed = vulkanPost->filter(gui.frame(), settings.video.effects, guiPhase++);
                    if (processed.pixels.empty()) warnFilter();
                }
                vulkan->upload(layer, processed.pixels.empty() ? gui.frame() : processed);
                vulkan->draw(layer, guiViewport, false, filterGui && settings.video.bilinear);
            } else {
                guiPresenter.upload(gui.frame());
                if (filterGui)
                    drawFiltered(guiPresenter, drawableWidth, drawableHeight, guiViewport);
                else
                    guiPresenter.draw(drawableWidth, drawableHeight, guiViewport);
            }
            if (hiResGui) {
                if (vulkan) {
                    const auto chrome = video::VulkanPresenter::Layer::Chrome;
                    if (gui.takeChromeChanged()) vulkan->upload(chrome, gui.chrome());
                    vulkan->draw(chrome, guiViewport, true);
                } else {
                    if (gui.takeChromeChanged()) chromePresenter.upload(gui.chrome());
                    chromePresenter.overlay(drawableHeight, guiViewport);
                }
            }
        } else {
            guiClockNs = SDL_GetTicksNS();
            const std::uint64_t nowNs = SDL_GetTicksNS();
            const std::uint64_t pickerTicks = (nowNs - pickerClockNs) * 36 / 1'000'000'000;
            pickerClockNs += pickerTicks * 1'000'000'000 / 36;
            inGame.advanceTicks(static_cast<unsigned>(pickerTicks));
            if (life.state() == AppState::Running && session.loaded() && !backgroundPaused) {
                // SDL can report a new device before publishing it as the default.
                if (audioAvailable && nowNs >= nextAudioRetryNs) {
                    nextAudioRetryNs = nowNs + SDL_NS_PER_SECOND;
                    if (playingInWindow() && !audio.isOpen()) {
                        updateOutputRate();
                        if (session.targetSampleRate > 0) configureAudio();
                    }
                }
                input.mapPointer(gameViewport(), SDL_GetWindowPixelDensity(sdl.window),
                                 settings.gui.swapMouseButtons);
                inGame.frame([&](const input::Binding& b) { return input.heldOrTapped(b); }, nowNs,
                             wallClock());
                input.setKeyboardToCore(inGame.gameFocus());
                emu::pauseMicrophones(inGame.paused());
                // Set the swap interval with the frontend's GL context current.
                if (session.avInfo().timing.fps != pacedCoreFps) configurePacing();
                newGameFrame = session.takeFrameUpdated();
                if (!vulkan && newGameFrame && !session.hardwareFrame()) {
                    presenter.upload(arcadeRotation() ? session.unrotatedFrame() : session.frame());
                }
                audio.update();
                // SRAM CHECK+SAVE (SRAMSave5Sec) saves every 5 seconds instead of 30.
                session.autosave(std::chrono::steady_clock::now(),
                                 std::chrono::seconds(settings.saves.sramCheckSave ? 5 : 30),
                                 backgroundSaveFiles);
            }
            drawGame(false);
            if (session.loaded()) {
                const std::tm local = platform::localTime(std::time(nullptr));
                if (inGame.renderOverlay(osdFrame, local.tm_hour, local.tm_min, local.tm_sec)) {
                    if (vulkan) {
                        const auto layer = video::VulkanPresenter::Layer::Osd;
                        vulkan->upload(layer, osdFrame);
                        vulkan->draw(layer, guiViewport, true);
                    } else {
                        osdPresenter.upload(osdFrame);
                        osdPresenter.overlay(drawableHeight, guiViewport);
                    }
                }
            }
        }

        if (!vsync) {
            // Timer pacing: sleep until this frame's deadline, then present.
            nextFrameNs += static_cast<std::uint64_t>(frameSeconds * 1e9);
            const std::uint64_t now = SDL_GetTicksNS();
            if (nextFrameNs > now) {
                SDL_DelayPrecise(nextFrameNs - now);
            } else if (now - nextFrameNs > 250'000'000) {
                nextFrameNs = now; // fell far behind (e.g. a stall); don't try to catch up
            }
        }
        const bool swapped = vulkan ? vulkan->present() : SDL_GL_SwapWindow(sdl.window);
        if (vsync && swapped && swapWatch.tooFast(SDL_GetTicksNS(), presentHz)) {
            log::warn("VSync doesn't wait for this display; pacing with the timer");
            vsyncWrong = true;
            configurePacing();
        }
        if (options_.verbose && swapped && life.state() == AppState::Running && session.loaded() &&
            !backgroundPaused && !inGame.muted() && !inGame.pickerOpen()) {
            if (const auto timing =
                    presentMeter.sample(SDL_GetTicksNS(), presentHz, newGameFrame)) {
                log::debug("Present timing ({}): {} swaps, {} estimated missed intervals, "
                           "{} repeated core frames, mean {:.3f} ms, max {:.3f} ms, "
                           "audio stream shortfalls since launch: {}",
                           syncMode, timing->swaps, timing->estimatedMisses, timing->repeatedFrames,
                           static_cast<double>(timing->durationNs) / timing->swaps / 1e6,
                           static_cast<double>(timing->maxIntervalNs) / 1e6,
                           audio.playbackShortfalls());
            }
        } else {
            presentMeter.reset();
        }

        if (life.state() == AppState::Running) speed.frame();
        if (auto fps = speed.sample(std::chrono::seconds(10));
            fps && life.state() == AppState::Running) {
            log::debug("Speed {:.3f} fps (target {:.3f}), audio queue {:.1f} ms, ratio {:.5f}",
                       *fps, session.avInfo().timing.fps, audio.queuedSeconds() * 1000.0,
                       audio.currentRatio());
        }

        input.finishDraw(life.state() == AppState::Running && !backgroundPaused &&
                         !inGame.paused() && !inGame.pickerOpen());
        ++frames;
        if (options_.frames > 0 && frames >= options_.frames) {
            log::info("Ran {} frames, exiting (--frames)", frames);
            life.transition(AppState::Shutdown, "--frames");
            running = false;
        }
    }

    if (cursorHidden) SDL_ShowCursor();
    if (!dumpPath.empty()) finishDump({});
    if (netplay.active()) netplay.stop();
    inGame.beforeUnload(wallClock()); // AUTO STATE SAVE/LOAD
    playTime.stop();
    edenTime.stop();
    saveSettings(); // ZSNES saved its configuration on exit too
    if (session.loaded()) {
        log::info("Average speed {:.3f} fps (target {:.3f})", speed.average(),
                  session.avInfo().timing.fps);
        if (options_.printHash) printHashes(session);
    }
    audio.close();
    const auto saveError = session.unload();
    showSaveError(saveError);
    return saveError.empty() ? 0 : 1;
}

} // namespace retroz
