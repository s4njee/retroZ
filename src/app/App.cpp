#include "app/App.h"

#include "app/Pacing.h"
#include "app/Version.h"
#include "audio/AudioOutput.h"
#include "emu/Session.h"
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
#include <cstdio>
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

// Measures the real emulation speed over a window of time.
struct SpeedMeter {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    Clock::time_point windowStart = start;
    std::uint64_t frames = 0;
    std::uint64_t windowFrames = 0;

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
        const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
        return seconds > 0.0 ? static_cast<double>(frames) / seconds : 0.0;
    }
};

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
    video::Presenter presenter;
    if (!presenter.ok()) {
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

    // Loads a game, replacing the current one. Returns false (after reporting) on failure.
    auto loadGame = [&](const fs::path& rom) {
        audio.close();
        session.unload();
        fs::path core;
        std::string err = resolveCore(rom, core);
        if (err.empty()) err = session.load(core, rom);
        if (!err.empty()) {
            showError(options_, err);
            configurePacing();
            return false;
        }
        SDL_SetWindowTitle(
            sdl.window,
            std::format("{} - {}", kAppName, platform::pathToUtf8(rom.filename())).c_str());
        configureAudio();
        configurePacing();
        return true;
    };

    if (options_.romPath) {
        if (!loadGame(*options_.romPath)) return 1;
    } else {
        configurePacing();
    }

    // --- Main loop -------------------------------------------------------------------------
    SpeedMeter speed;
    bool running = true;
    bool minimized = false;
    int frames = 0;

    while (running) {
        SDL_Event event;
        // While minimized, block instead of spinning; swaps may not wait for VSync.
        if (minimized && SDL_WaitEvent(&event)) SDL_PushEvent(&event);

        while (SDL_PollEvent(&event)) {
            input.handleEvent(event);
            switch (event.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_KEY_DOWN:
                // Until the ZSNES GUI exists (M2), Esc quits.
                if (event.key.scancode == SDL_SCANCODE_ESCAPE) running = false;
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
                    audio.resume();
                    nextFrameNs = SDL_GetTicksNS();
                }
                break;
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: configurePacing(); break;
            default: break;
            }
        }
        if (!running || minimized) continue;

        // Emulate.
        if (session.loaded()) {
            session.runFrame();
            if (session.takeFrameUpdated()) presenter.upload(session.frame());
            audio.update();
            session.autosave(std::chrono::steady_clock::now());
        }

        // Present.
        int drawableWidth = 0;
        int drawableHeight = 0;
        SDL_GetWindowSizeInPixels(sdl.window, &drawableWidth, &drawableHeight);
        const auto& frame = session.frame();
        const auto viewport = video::computeViewport(
            drawableWidth, drawableHeight, static_cast<int>(frame.width),
            static_cast<int>(frame.height), session.aspectRatio(), video::ScaleMode::AspectFit);
        presenter.draw(drawableWidth, drawableHeight, viewport);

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

        speed.frame();
        if (auto fps = speed.sample(std::chrono::seconds(10)); fps && session.loaded()) {
            log::debug("Speed {:.3f} fps (target {:.3f}), audio queue {:.1f} ms, ratio {:.5f}",
                       *fps, session.avInfo().timing.fps, audio.queuedSeconds() * 1000.0,
                       audio.currentRatio());
        }

        ++frames;
        if (options_.frames > 0 && frames >= options_.frames) {
            log::info("Ran {} frames, exiting (--frames)", frames);
            running = false;
        }
    }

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
