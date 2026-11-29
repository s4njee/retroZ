#include "app/App.h"

#include "app/Version.h"
#include "platform/Platform.h"
#include "util/Log.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <string>
#include <utility>

namespace retroz {
namespace {

// ZSNES's GUI is 256x224; the default window is 3x that.
constexpr int kBaseWidth = 256;
constexpr int kBaseHeight = 224;
constexpr int kDefaultScale = 3;

void showFatalError(const Options& options, const std::string& message) {
    log::error("{}", message);
    if (options.smokeFrames == 0) {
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

} // namespace

App::App(Options options) : options_(std::move(options)) {}

int App::run() {
    // --- Logging ---------------------------------------------------------------------------
    log::setLevel(options_.verbose ? log::Level::Debug : log::Level::Info);
    log::installSdlBridge();
    if (options_.verbose) SDL_SetLogPriorities(SDL_LOG_PRIORITY_INFO);

    const auto dataDir = platform::userDataDir();
    if (!dataDir.empty()) {
        const auto logPath = dataDir / "retroz.log";
        if (!log::openFile(logPath)) {
            log::warn("Could not open log file {}", platform::pathToUtf8(logPath));
        }
    } else {
        log::warn("Could not determine user data directory: {}", SDL_GetError());
    }

    SDL_SetAppMetadata(kAppName, kVersion, nullptr);
    logStartupInfo();

    if (options_.romPath) {
        log::info("ROM argument: {} (ROM loading arrives in M1)",
                  platform::pathToUtf8(*options_.romPath));
    }

    // --- SDL -------------------------------------------------------------------------------
    SdlSession sdl;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        showFatalError(options_, std::string("Could not initialize SDL: ") + SDL_GetError());
        return 1;
    }
    sdl.sdlInitialized = true;

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        // Not fatal: retroZ can still run (silently) without an audio device.
        log::warn("Could not initialize audio: {}", SDL_GetError());
    }

    // --- Window & GL context ---------------------------------------------------------------
    setGlAttributes();
    sdl.window =
        SDL_CreateWindow(kAppName, kBaseWidth * kDefaultScale, kBaseHeight * kDefaultScale,
                         SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!sdl.window) {
        showFatalError(options_, std::string("Could not create window: ") + SDL_GetError());
        return 1;
    }

    sdl.glContext = SDL_GL_CreateContext(sdl.window);
    if (!sdl.glContext) {
        showFatalError(options_, std::string("Could not create an OpenGL 3.3 core context: ") +
                                     SDL_GetError());
        return 1;
    }

    const int glVersion = gladLoadGL([](const char* name) {
        return reinterpret_cast<GLADapiproc>(SDL_GL_GetProcAddress(name));
    });
    if (glVersion == 0) {
        showFatalError(options_, "Could not load OpenGL functions");
        return 1;
    }
    log::info("OpenGL {} ({}, {})", glString(GL_VERSION), glString(GL_RENDERER),
              glString(GL_VENDOR));

    if (!SDL_GL_SetSwapInterval(1)) log::warn("Could not enable VSync: {}", SDL_GetError());

    // --- Main loop -------------------------------------------------------------------------
    bool running = true;
    bool minimized = false;
    int frames = 0;

    while (running) {
        SDL_Event event;
        // While minimized, block instead of spinning: swaps may not wait for VSync.
        if (minimized && SDL_WaitEvent(&event)) {
            SDL_PushEvent(&event);
        }
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_WINDOW_MINIMIZED: minimized = true; break;
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_SHOWN: minimized = false; break;
            default: break;
            }
        }
        if (!running || minimized) continue;

        int pixelWidth = 0;
        int pixelHeight = 0;
        SDL_GetWindowSizeInPixels(sdl.window, &pixelWidth, &pixelHeight);
        glViewport(0, 0, pixelWidth, pixelHeight);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        SDL_GL_SwapWindow(sdl.window);

        ++frames;
        if (options_.smokeFrames > 0 && frames >= options_.smokeFrames) {
            log::info("Rendered {} frames, exiting (--smoke-frames)", frames);
            running = false;
        }
    }

    log::info("Shutting down");
    log::closeFile();
    return 0;
}

} // namespace retroz
