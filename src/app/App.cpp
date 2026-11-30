#include "app/App.h"

#include "app/Lifecycle.h"
#include "app/Pacing.h"
#include "app/Version.h"
#include "audio/AudioOutput.h"
#include "emu/Session.h"
#include "gui/Gui.h"
#include "input/InputManager.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"
#include "video/Presenter.h"
#include "video/Viewport.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace fs = std::filesystem;

namespace retroz {
namespace {

// ZSNES's GUI is 256x224; the default window is 3x that.
constexpr int kBaseWidth = 256;
constexpr int kBaseHeight = 224;
constexpr int kDefaultScale = 3;
constexpr int kAudioLatencyMs = 64;

void showError(const Options& options, const std::string& message) {
    log::error("{}", message);
    if (options.frames == 0 && !options.headless) {
        // Players who double-clicked a ROM have no terminal to read; show a dialog too.
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppName, message.c_str(), nullptr);
    }
}

// SDL subsystems, window and GL context, released in reverse order.
struct SdlSession {
    bool sdlInitialized = false;
    SDL_Window* window = nullptr;
    SDL_GLContext glContext = nullptr;

    SdlSession() = default;
    SdlSession(const SdlSession&) = delete;
    SdlSession& operator=(const SdlSession&) = delete;

    ~SdlSession() {
        if (glContext) SDL_GL_DestroyContext(glContext);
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

void logStartupInfo() {
    const int sdlVersion = SDL_GetVersion();
    log::info("{} {} on {}", kAppName, kVersion, platform::osName(platform::currentOs()));
    log::info("SDL {}.{}.{}", SDL_VERSIONNUM_MAJOR(sdlVersion), SDL_VERSIONNUM_MINOR(sdlVersion),
              SDL_VERSIONNUM_MICRO(sdlVersion));
    log::debug("Executable dir: {}", platform::pathToUtf8(platform::executableDir()));
    log::debug("User data dir:  {}", platform::pathToUtf8(platform::userDataDir()));
    for (const auto& dir : platform::coreSearchPaths()) {
        log::debug("Core search path: {}", platform::pathToUtf8(dir));
    }
}

double displayRefreshRate(SDL_Window* window) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    return mode ? mode->refresh_rate : 0.0;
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
        ++frames;
        ++windowFrames;
    }
    // Returns the fps over the window and starts a new one, if `period` has elapsed.
    std::optional<double> sample(std::chrono::seconds period) {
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
    std::function<void()> onResume, onQuit, onReset, onFullscreen, onMinimize;
    void resumeGame() override { onResume(); }
    void quit() override { onQuit(); }
    void resetGame() override { onReset(); }
    void toggleFullscreen() override { onFullscreen(); }
    void minimize() override { onMinimize(); }
};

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

    dataDir_ = platform::userDataDir();
    if (!dataDir_.empty()) {
        const auto logPath = dataDir_ / "retroz.log";
        if (!log::openFile(logPath)) {
            log::warn("Could not open log file {}", platform::pathToUtf8(logPath));
        }
    } else {
        log::warn("Could not determine user data directory: {}", SDL_GetError());
    }

    SDL_SetAppMetadata(kAppName, kVersion, nullptr);
    logStartupInfo();

    const int code = options_.headless ? runHeadless() : runWindowed();
    log::info("Shutting down");
    log::closeFile();
    return code;
}

std::string App::resolveCore(const fs::path& rom, fs::path& core) const {
    if (options_.corePath) {
        core = *options_.corePath;
        return {};
    }

    // Find the system from the file, looking inside zips.
    std::string ext = file::extensionLower(rom);
    if (ext == "zip") {
        const auto bytes = file::readAll(rom);
        const auto entries = bytes ? emu::listZip(*bytes) : std::nullopt;
        if (!entries) return std::format("Could not read {}", platform::pathToUtf8(rom));
        ext.clear();
        for (const auto& entry : *entries) {
            const std::string entryExt = file::extensionLower(platform::pathFromUtf8(entry));
            if (systems::forExtension(entryExt)) {
                ext = entryExt;
                break;
            }
        }
        if (ext.empty()) return "This zip doesn't contain a game retroZ recognizes.";
    }

    const systems::System* system = systems::forExtension(ext);
    if (!system) {
        return std::format("retroZ doesn't recognize .{} files. (This build supports SNES; more "
                           "systems are coming.)",
                           ext);
    }

    const auto searchPaths = platform::coreSearchPaths();
    if (auto found = systems::findCore(*system, searchPaths, platform::currentOs())) {
        core = *found;
        return {};
    }

    std::string message =
        std::format("No {} core found. Put {} in one of these folders:", system->name,
                    systems::coreFileName(system->cores.front(), platform::currentOs()));
    for (const auto& dir : searchPaths) message += "\n  " + platform::pathToUtf8(dir);
    return message;
}

namespace {
emu::SessionDirs sessionDirs(const fs::path& dataDir, const Options& options) {
    const fs::path base = dataDir.empty() ? fs::current_path() : dataDir;
    return emu::SessionDirs{options.saveDir.value_or(base / "saves"), base / "system",
                            base / "tmp"};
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
    const fs::path rom = *options_.romPath;
    fs::path core;
    if (auto err = resolveCore(rom, core); !err.empty()) {
        showError(options_, err);
        return 1;
    }

    emu::Session session(sessionDirs(dataDir_, options_));
    if (auto err = session.load(core, rom); !err.empty()) {
        showError(options_, err);
        return 1;
    }
    for (int i = 0; i < options_.frames; ++i) session.runFrame();
    if (options_.printHash) printHashes(session);
    session.unload();
    return 0;
}

int App::runWindowed() {
    // --- SDL -------------------------------------------------------------------------------
    SdlSession sdl;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        showError(options_, std::string("Could not initialize SDL: ") + SDL_GetError());
        return 1;
    }
    sdl.sdlInitialized = true;
    const bool audioAvailable = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!audioAvailable) log::warn("Could not initialize audio: {}", SDL_GetError());

    // --- Window & GL context ---------------------------------------------------------------
    setGlAttributes();
    sdl.window =
        SDL_CreateWindow(kAppName, kBaseWidth * kDefaultScale, kBaseHeight * kDefaultScale,
                         SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!sdl.window) {
        showError(options_, std::string("Could not create window: ") + SDL_GetError());
        return 1;
    }
    sdl.glContext = SDL_GL_CreateContext(sdl.window);
    if (!sdl.glContext) {
        showError(options_,
                  std::string("Could not create an OpenGL 3.3 core context: ") + SDL_GetError());
        return 1;
    }
    if (gladLoadGL([](const char* name) {
            return reinterpret_cast<GLADapiproc>(SDL_GL_GetProcAddress(name));
        }) == 0) {
        showError(options_, "Could not load OpenGL functions");
        return 1;
    }
    log::info("OpenGL {} ({}, {})", glString(GL_VERSION), glString(GL_RENDERER),
              glString(GL_VENDOR));

    // --- Subsystems ------------------------------------------------------------------------
    video::Presenter presenter;    // the game
    video::Presenter guiPresenter; // the ZSNES GUI
    if (!presenter.ok() || !guiPresenter.ok()) {
        showError(options_, "Could not set up the video renderer");
        return 1;
    }
    audio::AudioOutput audio;
    input::InputManager input;
    emu::Session session(sessionDirs(dataDir_, options_));
    session.setInput(&input);
    session.audioSink = [&audio](const std::int16_t* data, std::size_t frames) {
        audio.push(data, frames);
    };

    Lifecycle life;
    bool running = true;
    SpeedMeter speed;

    GuiActions actions;
    gui::GuiOptions guiOptions;
    guiOptions.buttons = platform::currentOs() == platform::Os::Windows
                             ? gui::WindowButtons::Windows
                             : gui::WindowButtons::Sdl;
    gui::Gui gui(actions, guiOptions);

    bool vsync = false;
    double frameSeconds = 1.0 / 60.0;
    std::uint64_t nextFrameNs = 0;

    // Chooses VSync or timer pacing for the current core and display.
    auto configurePacing = [&] {
        const double coreFps = session.loaded() ? session.avInfo().timing.fps : 60.0;
        const double displayHz = displayRefreshRate(sdl.window);
        frameSeconds = 1.0 / (coreFps > 0.0 ? coreFps : 60.0);
        vsync = shouldSyncToVsync(displayHz, coreFps);
        if (!SDL_GL_SetSwapInterval(vsync ? 1 : 0)) {
            log::warn("Could not set swap interval: {}", SDL_GetError());
            vsync = false;
        }
        nextFrameNs = SDL_GetTicksNS();
        log::info("Pacing: {} (display {:.2f} Hz, core {:.4f} fps)", vsync ? "VSync" : "timer",
                  displayHz, coreFps);
    };

    auto configureAudio = [&] {
        if (audioAvailable && session.loaded()) {
            audio.open(session.avInfo().timing.sample_rate, kAudioLatencyMs);
        }
    };
    session.onAvInfoChanged = [&] {
        configureAudio();
        configurePacing();
    };

    // Shows the GUI over the current game (or the plain backdrop), as ZSNES's StartGUI did.
    auto showGui = [&] {
        speed.pause();
        if (session.loaded()) {
            audio.pause(); // stop the device so the last buffer doesn't loop
            if (auto err = session.saveSram(); !err.empty()) log::warn("{}", err);
        }
        gui.open(session.loaded() ? &session.frame() : nullptr, session.loaded());
    };

    auto resumeGame = [&] {
        if (!life.transition(AppState::Running, "resume")) return;
        input.releaseAll(); // the key that closed the GUI must not reach the game
        audio.resume();
        speed.resume();
        nextFrameNs = SDL_GetTicksNS();
    };

    // Loads a game, replacing the current one. Returns false (after reporting) on failure.
    auto loadGame = [&](const fs::path& rom) {
        life.transition(AppState::Loading, "load " + platform::pathToUtf8(rom.filename()));
        audio.close();
        session.unload();
        fs::path core;
        std::string err = resolveCore(rom, core);
        if (err.empty()) err = session.load(core, rom);
        if (!err.empty()) {
            showError(options_, err);
            SDL_SetWindowTitle(sdl.window, kAppName);
            life.transition(AppState::NoGameGUI, "load failed");
            showGui();
            configurePacing();
            return false;
        }
        SDL_SetWindowTitle(
            sdl.window,
            std::format("{} - {}", kAppName, platform::pathToUtf8(rom.filename())).c_str());
        configureAudio();
        configurePacing();
        life.transition(AppState::Running, "loaded");
        input.releaseAll();
        speed = SpeedMeter{};
        return true;
    };

    actions.onResume = resumeGame;
    actions.onQuit = [&] {
        life.transition(AppState::Shutdown, "quit from GUI");
        running = false;
    };
    actions.onReset = [&] {
        log::info("Reset (GAME > RESET)");
        session.reset();
        resumeGame();
    };
    actions.onFullscreen = [&] {
        const bool fullscreen = (SDL_GetWindowFlags(sdl.window) & SDL_WINDOW_FULLSCREEN) != 0;
        SDL_SetWindowFullscreen(sdl.window, !fullscreen);
    };
    actions.onMinimize = [&] { SDL_MinimizeWindow(sdl.window); };

    if (options_.romPath) {
        if (!loadGame(*options_.romPath) && options_.frames > 0) return 1;
    } else {
        showGui();
        configurePacing();
    }

    // --- Main loop -------------------------------------------------------------------------
    bool minimized = false;
    int frames = 0;
    video::Rect gameViewport;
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

    auto handleGuiEvent = [&](const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            bool inside = false;
            const auto [gx, gy] = toGuiCoords(event.motion.x, event.motion.y, inside);
            gui.mouseMoved(gx, gy);
            if (inside != cursorHidden) {
                cursorHidden = inside;
                if (inside) {
                    SDL_HideCursor();
                } else {
                    SDL_ShowCursor();
                }
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT) {
                bool inside = false;
                const auto [gx, gy] = toGuiCoords(event.button.x, event.button.y, inside);
                gui.mouseMoved(gx, gy);
                gui.mouseButton(event.button.down);
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (auto key = guiKeyFor(event.key.key)) {
                gui.key(*key);
            } else if (event.key.key >= 0x20 && event.key.key < 0x7F) {
                gui.key(gui::GuiKey::Character, static_cast<char>(event.key.key));
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (auto key = guiKeyForGamepad(static_cast<SDL_GamepadButton>(event.gbutton.button))) {
                gui.key(*key);
            }
            break;
        default: break;
        }
    };

    while (running) {
        SDL_Event event;
        // While minimized, block instead of spinning; swaps may not wait for VSync.
        if (minimized && SDL_WaitEvent(&event)) SDL_PushEvent(&event);

        while (SDL_PollEvent(&event)) {
            input.handleEvent(event);
            const bool guiWasVisible = life.guiVisible();
            if (guiWasVisible) {
                handleGuiEvent(event);
                if (!running) break;
            }
            switch (event.type) {
            case SDL_EVENT_QUIT:
                life.transition(AppState::Shutdown, "window closed");
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.scancode == SDL_SCANCODE_ESCAPE && !event.key.repeat &&
                    !guiWasVisible && life.state() == AppState::Running) {
                    life.transition(AppState::PausedGUI, "Esc");
                    showGui();
                }
                break;
            case SDL_EVENT_DROP_FILE:
                if (event.drop.data) loadGame(platform::pathFromUtf8(event.drop.data));
                break;
            case SDL_EVENT_WINDOW_MINIMIZED:
                minimized = true;
                audio.pause();
                break;
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_SHOWN:
                if (minimized) {
                    minimized = false;
                    if (life.state() == AppState::Running) audio.resume();
                    nextFrameNs = SDL_GetTicksNS();
                }
                break;
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: configurePacing(); break;
            default: break;
            }
            // Leaving the GUI shows the OS cursor again.
            if (!life.guiVisible() && cursorHidden) {
                cursorHidden = false;
                SDL_ShowCursor();
            }
        }
        if (!running || minimized) continue;

        int drawableWidth = 0;
        int drawableHeight = 0;
        SDL_GetWindowSizeInPixels(sdl.window, &drawableWidth, &drawableHeight);
        const auto& frame = session.frame();
        gameViewport = video::computeViewport(
            drawableWidth, drawableHeight, static_cast<int>(frame.width),
            static_cast<int>(frame.height), session.aspectRatio(), video::ScaleMode::AspectFit);
        // The GUI covers the game exactly when the game is 256x224; otherwise it fits the
        // window with square pixels.
        guiViewport =
            session.loaded() && frame.width == 256 && frame.height == 224
                ? gameViewport
                : video::computeViewport(drawableWidth, drawableHeight, gui::kGuiWidth,
                                         gui::kGuiHeight, 0.0, video::ScaleMode::AspectFit);

        if (life.guiVisible()) {
            const std::uint64_t now = SDL_GetTicksNS();
            const std::uint64_t ticks = (now - guiClockNs) * 36 / 1'000'000'000;
            guiClockNs += ticks * 1'000'000'000 / 36;
            gui.advanceTicks(static_cast<unsigned>(ticks));
            gui.render();
            guiPresenter.upload(gui.frame());
            guiPresenter.draw(drawableWidth, drawableHeight, guiViewport);
        } else {
            guiClockNs = SDL_GetTicksNS();
            if (life.state() == AppState::Running && session.loaded()) {
                session.runFrame();
                if (session.takeFrameUpdated()) presenter.upload(session.frame());
                audio.update();
                session.autosave(std::chrono::steady_clock::now());
            }
            presenter.draw(drawableWidth, drawableHeight, gameViewport);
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
        SDL_GL_SwapWindow(sdl.window);

        if (life.state() == AppState::Running) speed.frame();
        if (auto fps = speed.sample(std::chrono::seconds(10));
            fps && life.state() == AppState::Running) {
            log::debug("Speed {:.3f} fps (target {:.3f}), audio queue {:.1f} ms, ratio {:.5f}",
                       *fps, session.avInfo().timing.fps, audio.queuedSeconds() * 1000.0,
                       audio.currentRatio());
        }

        ++frames;
        if (options_.frames > 0 && frames >= options_.frames) {
            log::info("Ran {} frames, exiting (--frames)", frames);
            life.transition(AppState::Shutdown, "--frames");
            running = false;
        }
    }

    if (cursorHidden) SDL_ShowCursor();
    if (session.loaded()) {
        log::info("Average speed {:.3f} fps (target {:.3f})", speed.average(),
                  session.avInfo().timing.fps);
        if (options_.printHash) printHashes(session);
    }
    audio.close();
    session.unload();
    return 0;
}

} // namespace retroz
