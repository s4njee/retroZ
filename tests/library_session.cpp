// The library in the running application, driven by keys: a game is started, paused, left and
// closed, and what goes wrong is said there. With RETROZ_SHOTS set to a folder, pictures of the
// window are written to it.
#include "TestUtil.h"
#include "app/App.h"
#include "input/InputManager.h"
#include "library/History.h"
#include "library/ui/View.h"
#include "platform/Platform.h"
#include "util/Log.h"
#include "util/Png.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {

// What the app logged, for the driver to wait for.
class Messages {
public:
    void add(std::string_view message) {
        const std::lock_guard lock(mutex_);
        all_.emplace_back(message);
    }
    // Waits for matching messages after the previous wait, in either order.
    bool wait(std::string_view text, std::string_view also = {}) {
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        while (std::chrono::steady_clock::now() < deadline) {
            {
                const std::lock_guard lock(mutex_);
                for (std::size_t i = next_; i < all_.size(); ++i) {
                    if (!text.empty() && all_[i].starts_with(text)) {
                        text = {};
                        next_ = i + 1;
                    }
                    if (!also.empty() && all_[i].starts_with(also)) {
                        also = {};
                        next_ = i + 1;
                    }
                    if (text.empty() && also.empty()) return true;
                }
            }
            std::this_thread::sleep_for(10ms);
        }
        if (!text.empty()) std::cerr << "Never logged: " << text << "\n";
        if (!also.empty()) std::cerr << "Never logged: " << also << "\n";
        return false;
    }
    // Waits until every video that was started has been stopped.
    bool waitForNoVideo() {
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        while (std::chrono::steady_clock::now() < deadline) {
            if (count("Videos: playing ") == count("Videos: stopped ")) return true;
            std::this_thread::sleep_for(10ms);
        }
        std::cerr << "A video still plays\n";
        return false;
    }
    std::ptrdiff_t count(std::string_view text) {
        const std::lock_guard lock(mutex_);
        return std::ranges::count_if(all_, [&](const auto& m) { return m.starts_with(text); });
    }

private:
    std::mutex mutex_;
    std::vector<std::string> all_;
    std::size_t next_ = 0;
};

void press(SDL_Keycode code, SDL_Scancode scancode, int times = 1, SDL_Keymod mod = SDL_KMOD_NONE) {
    for (int i = 0; i < times; ++i) {
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = code;
        key.key.scancode = scancode;
        key.key.mod = mod;
        SDL_PushEvent(&key);
        // The next key is for what this one brought up.
        std::this_thread::sleep_for(120ms);
    }
}
void enter() { press(SDLK_RETURN, SDL_SCANCODE_RETURN); }
void escape() { press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE); }

bool tapKey(SDL_Keycode code, SDL_Scancode scancode) {
    SDL_Event down{};
    down.type = SDL_EVENT_KEY_DOWN;
    down.key.key = code;
    down.key.scancode = scancode;
    down.key.down = true;
    auto up = down;
    up.type = SDL_EVENT_KEY_UP;
    up.key.down = false;
    SDL_Event tap[] = {down, up};
    return SDL_PeepEvents(tap, 2, SDL_ADDEVENT, 0, 0) == 2;
}

// Runs `what` with the window, where windows are to be used.
template <typename Action>
void withWindow(Action what) {
    SDL_RunOnMainThread(
        [](void* data) {
            int count = 0;
            SDL_Window** windows = SDL_GetWindows(&count);
            if (count > 0) (*static_cast<Action*>(data))(windows[0]);
            SDL_free(windows);
        },
        &what, true);
}

// Queued SDL events do not change SDL's own held-key state. Keep the direction
// present across multiple emulated frames to exercise games that debounce input.
bool sustainKey(SDL_Keycode code, SDL_Scancode scancode) {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = code;
    key.key.scancode = scancode;
    key.key.down = true;
    const auto until = std::chrono::steady_clock::now() + 240ms;
    while (std::chrono::steady_clock::now() < until) {
        if (!SDL_PushEvent(&key)) return false;
        std::this_thread::sleep_for(6ms);
    }
    std::this_thread::sleep_for(180ms);
    return true;
}

// Videos don't play where the system asks for less motion or the window can't be seen, such as
// with the display asleep.
bool videosCanPlay() {
    static bool seen;
    withWindow([](SDL_Window* window) {
        seen = (SDL_GetWindowFlags(window) & (SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN)) == 0;
    });
    return seen && !retroz::platform::reducedMotion();
}

retroz::video::Frame snapshot() {
    retroz::video::Frame turned;
    withWindow([&](SDL_Window* window) {
        int width = 0, height = 0;
        if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0)
            return;
        retroz::video::Frame frame;
        frame.width = static_cast<unsigned>(width);
        frame.height = static_cast<unsigned>(height);
        frame.pixels.resize(std::size_t{frame.width} * frame.height);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_FRONT);
        glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                     frame.pixels.data());
        glReadBuffer(GL_BACK);
        turned = frame;
        for (std::size_t y = 0; y < frame.height; ++y) {
            for (std::size_t x = 0; x < frame.width; ++x) {
                turned.pixels[y * frame.width + x] =
                    frame.pixels[(frame.height - 1 - y) * frame.width + x] | 0xFF000000u;
            }
        }
    });
    return turned;
}

void saveShot(std::string_view name, const retroz::video::Frame& frame) {
    const char* folder = SDL_getenv("RETROZ_SHOTS");
    if (!folder || frame.pixels.empty()) return;
    const auto path = retroz::platform::pathFromUtf8(folder) / (std::string(name) + ".png");
    if (auto error = retroz::png::write(path, frame); !error.empty()) std::cerr << error << '\n';
}

void picture(const std::string& name) {
    if (!SDL_getenv("RETROZ_SHOTS")) return;
    std::this_thread::sleep_for(300ms);
    saveShot(name, snapshot());
}

using Frame = retroz::video::Frame;

Frame waitForImage(const std::function<bool(const Frame&)>& ready,
                   std::chrono::milliseconds timeout) {
    const auto until = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < until) {
        auto frame = snapshot();
        if (!frame.pixels.empty() && ready(frame)) return frame;
        std::this_thread::sleep_for(60ms);
    }
    return {};
}

bool showsTitle(const Frame& frame) {
    return static_cast<std::size_t>(std::ranges::count(frame.pixels, 0xFF007C8Du)) >
           frame.pixels.size() / 30;
}

bool showsBoard(const Frame& frame) {
    // The menu has a teal heading and a small set of pink tiles. The board has 16 pink tiles.
    return !showsTitle(frame) &&
           static_cast<std::size_t>(std::ranges::count(frame.pixels, 0xFFFE8170u)) >
               frame.pixels.size() / 12;
}

bool sameBoard(const Frame& a, const Frame& b) {
    if (a.width != b.width || a.height != b.height) return false;
    // The board is centered. Exclude retroZ's status overlays at the edges.
    const std::size_t start = std::size_t{a.height / 7} * a.width;
    const std::size_t length = std::size_t{a.height * 2 / 3} * a.width;
    return std::ranges::equal(std::span(a.pixels).subspan(start, length),
                              std::span(b.pixels).subspan(start, length));
}

Frame waitForSettledScreen(const std::function<bool(const Frame&)>& ready,
                           std::chrono::milliseconds timeout, const Frame& previous = {}) {
    Frame candidate;
    auto stableSince = std::chrono::steady_clock::now();
    return waitForImage(
        [&](const Frame& frame) {
            if (!ready(frame) || (!previous.pixels.empty() && sameBoard(previous, frame))) {
                candidate = {};
                return false;
            }
            const auto now = std::chrono::steady_clock::now();
            if (candidate.pixels.empty() || !sameBoard(candidate, frame)) {
                candidate = frame;
                stableSince = now;
            }
            return now - stableSince >= 180ms;
        },
        timeout);
}

Frame waitForSettledBoard(const Frame& previous = {}) {
    return waitForSettledScreen(showsBoard, 1500ms, previous);
}

// Optional real-core test. It uses the caller's homebrew ROM and isolated copies of profile data.
int run2048(const retroz::test::TempDir& work, const fs::path& core, const fs::path& rom,
            std::string_view launch, std::string_view inputMode) {
    namespace platform = retroz::platform;
    const bool controllerShortcut = inputMode == "pad-shortcut";
    const bool controller = inputMode == "pad" || controllerShortcut;
    const bool shortTap = inputMode == "tap";
    const bool direct = launch == "direct";
    const bool classic = launch == "classic";
    const auto profile = work / "profile";
    const auto cores = profile / "cores";
    const auto games = work / "games" / "nes";
    fs::create_directories(cores);
    fs::create_directories(games);
    fs::copy_file(core, cores / ("mesen_libretro" + std::string(platform::dynamicLibraryExtension(
                                                        platform::currentOs()))));
    const auto game = games / "2048.nes";
    fs::copy_file(rom, game);
    const auto gamePath = platform::pathToUtf8(game);
    {
        std::ofstream config(profile / "retroz.cfg");
        if (classic) {
            config << "[gui]\nfrontend=zsnes\n[load]\ndir=" << platform::pathToUtf8(games) << '\n';
        } else {
            config << "[library]\nfolder0=" << platform::pathToUtf8(games)
                   << "\nwindow_width=850\nwindow_height=600\n";
        }
    }
    if (controller) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    Messages log;
    const auto sink = retroz::log::addSink([&](auto, std::string_view text) { log.add(text); });
    bool passed = false;
    const auto drive = [&] {
        if (direct) {
            if (!log.wait("State Loading -> Running")) return false;
        } else if (classic) {
            if (!log.wait("Listed 1 files")) return false;
        } else if (!log.wait("Library: 1 game")) {
            return false;
        }
        SDL_JoystickID id = 0;
        SDL_Joystick* joystick = nullptr;
        if (controller) {
            SDL_VirtualJoystickDesc desc;
            SDL_INIT_INTERFACE(&desc);
            desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            desc.name = "retroZ gameplay test controller";
            desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            id = SDL_AttachVirtualJoystick(&desc);
            if (!id || !log.wait("Gamepad connected on port 1: retroZ gameplay test controller"))
                return false;
            joystick = SDL_OpenJoystick(id);
            if (!joystick) return false;
        }
        const auto pad = [&](SDL_GamepadButton button) {
            const bool down =
                SDL_SetJoystickVirtualButton(joystick, static_cast<int>(button), true);
            std::this_thread::sleep_for(240ms);
            const bool up = SDL_SetJoystickVirtualButton(joystick, static_cast<int>(button), false);
            std::this_thread::sleep_for(180ms);
            return down && up;
        };
        const auto playTurn = [&](const Frame& before) {
            struct Move {
                SDL_Keycode key;
                SDL_Scancode scancode;
                SDL_GamepadButton button;
            };
            constexpr Move directions[] = {
                {SDLK_RIGHT, SDL_SCANCODE_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
                {SDLK_LEFT, SDL_SCANCODE_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
                {SDLK_DOWN, SDL_SCANCODE_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
                {SDLK_UP, SDL_SCANCODE_UP, SDL_GAMEPAD_BUTTON_DPAD_UP},
            };
            // An edge can be blocked by the current board. Try each direction until one moves.
            for (const auto& move : directions) {
                if (controller) {
                    if (!pad(move.button)) return Frame{};
                } else if (shortTap) {
                    if (!tapKey(move.key, move.scancode)) return Frame{};
                } else if (!sustainKey(move.key, move.scancode)) {
                    return Frame{};
                }
                auto after = waitForSettledBoard(before);
                if (!after.pixels.empty()) return after;
            }
            return Frame{};
        };
        const auto play = [&] {
            if (launch == "drop") {
                SDL_Event drop{};
                drop.type = SDL_EVENT_DROP_FILE;
                drop.drop.data = gamePath.c_str();
                if (!SDL_PushEvent(&drop)) return false;
            } else if (!direct) {
                if (controller) {
                    if (!pad(SDL_GAMEPAD_BUTTON_EAST)) return false;
                } else {
                    enter();
                }
            }
            if (!direct && !log.wait("State Loading -> Running")) return false;
            // The game draws the selection cursor after the title fades in.
            const auto title = waitForSettledScreen(showsTitle, 5s);
            if (title.pixels.empty()) {
                std::cerr << "The 2048 title screen did not render\n";
                return false;
            }
            saveShot("title", title);
            Frame board;
            const int startAttempts = shortTap ? 1 : 3;
            for (int attempt = 0; attempt < startAttempts && board.pixels.empty(); ++attempt) {
                if (controller) {
                    if (!pad(SDL_GAMEPAD_BUTTON_START)) return false;
                } else if (shortTap) {
                    if (!tapKey(SDLK_RETURN, SDL_SCANCODE_RETURN)) return false;
                } else {
                    enter();
                }
                board = waitForSettledBoard();
            }
            if (board.pixels.empty()) {
                std::cerr << "Start did not open the 2048 board\n";
                return false;
            }
            saveShot("board", board);
            const auto moved = playTurn(board);
            if (moved.pixels.empty()) {
                std::cerr << "The D-pad did not move a tile\n";
                return false;
            }
            saveShot("moved", moved);
            if (controllerShortcut) {
                if (!pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) || !pad(SDL_GAMEPAD_BUTTON_BACK) ||
                    log.count("State Running -> PausedGUI") != 0) {
                    std::cerr << "A single shortcut button must not pause the game\n";
                    return false;
                }
                if (!SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, true))
                    return false;
                std::this_thread::sleep_for(240ms);
                if (!pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ||
                    !SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, false))
                    return false;
            } else if (controller) {
                if (!pad(SDL_GAMEPAD_BUTTON_GUIDE)) return false;
            } else {
                escape();
            }
            if (!log.wait(classic ? "State Running -> PausedGUI" : "Library: drew pause menu"))
                return false;
            if (controllerShortcut &&
                log.count("State Running -> PausedGUI (controller shortcut)") != 1)
                return false;
            picture("paused");
            if (controller) {
                if (!pad(SDL_GAMEPAD_BUTTON_EAST)) return false;
            } else {
                escape();
            }
            if (!log.wait("State PausedGUI -> Running")) return false;
            const auto resumed = waitForSettledBoard();
            if (resumed.pixels.empty() || !sameBoard(moved, resumed)) {
                std::cerr << "The paused board was not restored\n";
                return false;
            }
            const auto after = playTurn(resumed);
            if (after.pixels.empty()) std::cerr << "The D-pad did not move a tile after resuming\n";
            saveShot("resumed", after);
            return !after.pixels.empty();
        };
        const bool ok = play();
        if (!ok) picture("failed");
        if (joystick) {
            SDL_CloseJoystick(joystick);
            SDL_DetachVirtualJoystick(id);
        }
        return ok;
    };
    std::jthread driver([&] {
        passed = drive();
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    });
    retroz::Options options;
    options.verbose = true;
    options.dataDir = profile;
    if (direct) options.romPath = game;
    const int result = retroz::App(options).run();
    driver.join();
    retroz::log::removeSink(sink);
    return result == 0 && passed ? 0 : 1;
}

#if defined(_WIN32)
bool postPowerEvent(WPARAM type) {
    bool posted = false;
    withWindow([&](SDL_Window* window) {
        const auto handle = static_cast<HWND>(SDL_GetPointerProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
        posted = handle && PostMessageW(handle, WM_POWERBROADCAST, type, 0);
    });
    return posted;
}

bool containsAudio(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    for (char sample; input.get(sample);) {
        if (sample != 0) return true;
    }
    std::cerr << "No audio samples in " << path << "\n";
    return false;
}

int runWindowsRecovery(const retroz::test::TempDir& work, const fs::path& core) {
    const auto profile = work / "profile";
    fs::create_directories(profile);
    std::ofstream(profile / "retroz.cfg") << "[options]\npause_in_background=1\n";
    const auto game = work / "recovery.nes";
    std::ofstream(game) << "test audio";
    const auto firstAudio = work / "attached.pcm";
    const auto resumedAudio = work / "resumed.pcm";
    const auto outputTo = [](const fs::path& path) {
        return SDL_SetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE,
                           retroz::platform::pathToUtf8(path).c_str());
    };
    if (!outputTo(work / "output unavailable/initial.pcm")) return 1;

    Messages log;
    const auto sink = retroz::log::addSink([&](auto, std::string_view text) { log.add(text); });
    const auto drive = [&] {
        if (!log.wait("State Loading -> Running") || !log.wait("Could not open audio device:"))
            return false;
        if (!outputTo(firstAudio)) return false;
        SDL_Event added{};
        added.type = SDL_EVENT_AUDIO_DEVICE_ADDED;
        if (!SDL_PushEvent(&added) || !log.wait("Audio: ")) return false;
        // Give the disk device time to prefill and consume samples.
        std::this_thread::sleep_for(300ms);
        if (!postPowerEvent(PBT_APMSUSPEND) || !log.wait("Windows suspended the session") ||
            !containsAudio(firstAudio) || !outputTo(resumedAudio))
            return false;
        SDL_Event focus{};
        focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        if (!SDL_PushEvent(&focus) || !postPowerEvent(PBT_APMRESUMEAUTOMATIC) ||
            !log.wait("Pacing: ") || !log.wait("Windows resumed the session"))
            return false;
        if (fs::exists(resumedAudio)) {
            std::cerr << "Audio restarted while the game was paused in the background\n";
            return false;
        }
        focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
        if (!SDL_PushEvent(&focus) || !log.wait("Audio: ")) return false;
        if (!sustainKey(SDLK_RETURN, SDL_SCANCODE_RETURN) ||
            !log.wait("[core] Test Start pressed") || !log.wait("[core] Test Start released"))
            return false;

        // Reproduce a driver that stops waiting for VSync while a game is in progress.
        bool activeVsync = false;
        bool changed = false;
        withWindow([&](SDL_Window*) {
            int interval = 0;
            activeVsync = SDL_GL_GetSwapInterval(&interval) && interval == 1;
            if (activeVsync) changed = SDL_GL_SetSwapInterval(0);
        });
        if (!activeVsync) return true; // this display is already paced with the timer
        if (!changed || !log.wait("VSync doesn't wait for this display", "Pacing: timer"))
            return false;
        // Returning to the window should try VSync again on the same display.
        return SDL_PushEvent(&focus) && log.wait("Pacing: VSync");
    };
    bool passed = false;
    std::jthread driver([&] {
        passed = drive();
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    });
    retroz::Options options;
    options.verbose = true;
    options.dataDir = profile;
    options.romPath = game;
    options.corePath = fs::absolute(core);
    const int result = retroz::App(options).run();
    driver.join();
    retroz::log::removeSink(sink);
    return result == 0 && passed && containsAudio(resumedAudio) ? 0 : 1;
}

int runWindowsPointer(const retroz::test::TempDir& work, const fs::path& core) {
    const auto profile = work / "profile";
    fs::create_directories(profile);
    std::ofstream(profile / "retroz.cfg")
        << "[options]\npause_in_background=0\n[video]\nkeep_4_3=1\ninteger_scale=0\n"
           "[library]\nwindow_width=720\nwindow_height=480\n";
    const auto game = work / "touch.nes";
    std::ofstream(game) << "test pointer";

    Messages log;
    const auto sink = retroz::log::addSink([&](auto, std::string_view text) { log.add(text); });
    const auto drive = [&] {
        if (!log.wait("State Loading -> Running") || !log.wait("[core] Test input ready"))
            return false;
        SDL_Event touch{};
        touch.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        touch.button.button = SDL_BUTTON_LEFT;
        touch.button.down = true;
        bool positioned = false;
        std::string position;
        const auto capturePosition = [&](SDL_Window* window, bool center) {
            int width = 0, height = 0;
            if (!SDL_GetWindowSizeInPixels(window, &width, &height)) return false;
            const float density = SDL_GetWindowPixelDensity(window);
            if (density <= 0) return false;
            const auto gameRect = retroz::video::computeViewport(
                width, height, 256, 224, 4.0 / 3.0, retroz::video::ScaleMode::AspectFit);
            if (center) {
                touch.button.windowID = SDL_GetWindowID(window);
                touch.button.x =
                    (static_cast<float>(gameRect.x) + static_cast<float>(gameRect.width) * 0.5f) /
                    density;
                touch.button.y =
                    (static_cast<float>(gameRect.y) + static_cast<float>(gameRect.height) * 0.5f) /
                    density;
            }
            const auto pointer = retroz::input::pointerAt(gameRect, touch.button.x * density,
                                                          touch.button.y * density, true);
            position = std::format("[core] Test pointer pressed {} {}", pointer.x, pointer.y);
            return pointer.inside;
        };
        withWindow([&](SDL_Window* window) {
            // Keep the test's pointer stationary even if Windows reports a cursor move on resize.
            SDL_SetEventEnabled(SDL_EVENT_MOUSE_MOTION, false);
            std::cout << "Windows display scale " << SDL_GetWindowDisplayScale(window)
                      << ", drawable pixel density " << SDL_GetWindowPixelDensity(window) << '\n';
            positioned = capturePosition(window, true);
        });
        if (!positioned || !SDL_PushEvent(&touch) || !log.wait(position)) return false;
        const auto initial = position;
        int wide = 0, tall = 0;
        withWindow([&](SDL_Window* window) {
            int width = 0, height = 0;
            positioned = SDL_GetWindowSize(window, &width, &height) &&
                         SDL_SetWindowSize(window, width + 120, height) && SDL_SyncWindow(window) &&
                         capturePosition(window, false) && SDL_GetWindowSize(window, &wide, &tall);
        });
        if (!positioned || initial == position || !log.wait(position)) return false;
        escape();
        if (!log.wait("Library: drew pause menu")) return false;
        SDL_Event release = touch;
        release.type = SDL_EVENT_MOUSE_BUTTON_UP;
        release.button.down = false;
        if (!SDL_PushEvent(&release)) return false;
        escape();
        if (!log.wait("State PausedGUI -> Running") || !log.wait("[core] Test pointer released"))
            return false;
        if (!SDL_PushEvent(&touch) || !log.wait(position)) return false;
        SDL_Event focus{};
        focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        focus.window.windowID = touch.button.windowID;
        if (!SDL_PushEvent(&focus) || !log.wait("[core] Test pointer released")) return false;

        const auto fullscreen = [&](bool expected) {
            bool matches = false;
            withWindow([&](SDL_Window* window) {
                int width = 0, height = 0;
                matches = SDL_SyncWindow(window) &&
                          ((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0) == expected &&
                          (expected || (SDL_GetWindowSize(window, &width, &height) &&
                                        width == wide && height == tall));
            });
            return matches;
        };
        press(SDLK_RETURN, SDL_SCANCODE_RETURN, 1, SDL_KMOD_ALT);
        if (!log.wait("Video mode: FULLSCREEN") || !fullscreen(true)) return false;
        press(SDLK_RETURN, SDL_SCANCODE_RETURN, 1, SDL_KMOD_ALT);
        if (!log.wait("Video mode: ") || !fullscreen(false)) return false;

        // Leave a real HWND larger than the work area, as when a larger desktop is removed.
        HWND hwnd = nullptr;
        SDL_DisplayID display = 0;
        withWindow([&](SDL_Window* window) {
            hwnd = static_cast<HWND>(SDL_GetPointerProperty(
                SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
            display = SDL_GetDisplayForWindow(window);
        });
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (!hwnd || !display ||
            !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) {
            return false;
        }
        const RECT workArea = monitor.rcWork;
        const auto fits = [&] {
            RECT bounds{};
            return GetWindowRect(hwnd, &bounds) && bounds.left >= workArea.left &&
                   bounds.top >= workArea.top && bounds.right <= workArea.right &&
                   bounds.bottom <= workArea.bottom;
        };
        const auto restoreAfter = [&](SDL_EventType type, SDL_DisplayID displayId) {
            SDL_Event event{};
            event.type = type;
            event.display.displayID = displayId;
            if (!SetWindowPos(hwnd, nullptr, workArea.left, workArea.top,
                              workArea.right - workArea.left + 80,
                              workArea.bottom - workArea.top + 80, SWP_NOACTIVATE | SWP_NOZORDER) ||
                fits() || !SDL_PushEvent(&event)) {
                std::cerr << "The test could not set up an oversized window\n";
                return false;
            }
            const auto deadline = std::chrono::steady_clock::now() + 3s;
            while (!fits() && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(10ms);
            if (fits()) return true;
            std::cerr << "The window did not fit the smaller display work area\n";
            return false;
        };
        return restoreAfter(SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED, display) &&
               restoreAfter(SDL_EVENT_DISPLAY_REMOVED, display + 1);
    };
    bool passed = false;
    std::jthread driver([&] {
        passed = drive();
        if (!passed) picture("windows-pointer-failed");
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    });
    retroz::Options options;
    options.verbose = true;
    options.dataDir = profile;
    options.romPath = game;
    options.corePath = fs::absolute(core);
    const int result = retroz::App(options).run();
    driver.join();
    retroz::log::removeSink(sink);
    return result == 0 && passed ? 0 : 1;
}
#endif

} // namespace

int main(int argc, char** argv) {
    const bool homebrew = argc == 6 && std::string_view(argv[1]) == "--2048";
    if (argc != 3 && !homebrew) {
        std::cerr
            << "Usage: retroz_library_session TEST_CORE SKYSCRAPER_STUB\n"
               "       retroz_library_session --2048 MESEN_CORE ROM direct|library|classic|drop "
               "keyboard|tap|pad|pad-shortcut (Windows)\n";
        return 1;
    }
    const auto os = retroz::platform::currentOs();
    const bool macos = os == retroz::platform::Os::MacOS;
    retroz::test::TempDir work;

    // Skip if SDL can't create a context on this runner, as the other window tests do.
    SDL_Init(SDL_INIT_VIDEO);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, macos ? 4 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, macos ? 1 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    auto* probe = SDL_CreateWindow("GL probe", 32, 32, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
    const auto gl = probe ? SDL_GL_CreateContext(probe) : nullptr;
    if (gl) SDL_GL_DestroyContext(gl);
    if (probe) SDL_DestroyWindow(probe);
    SDL_Quit();
    if (!gl) return 77;
#if defined(_WIN32)
    if (argc == 3 && std::string_view(argv[1]) == "--windows-recovery")
        return runWindowsRecovery(work, argv[2]);
    if (argc == 3 && std::string_view(argv[1]) == "--windows-pointer")
        return runWindowsPointer(work, argv[2]);
#endif
    if (homebrew) return run2048(work, argv[2], argv[3], argv[4], argv[5]);

    fs::create_directories(work / "cores");
    fs::copy_file(argv[1], work / ("cores/mesen_libretro" +
                                   std::string(retroz::platform::dynamicLibraryExtension(os))));
    fs::create_directories(work / "roms/nes");
    const auto first = work / "roms/nes/First.nes", second = work / "roms/nes/Second.nes";
    std::ofstream(first) << "first";
    std::ofstream(second) << "second";
    // Its video is for the stand-in for retroz-video that is beside this program, unless
    // RETROZ_TEST_VIDEO has one for the real library.
    fs::create_directories(work / "roms/nes/media");
    std::ofstream(work / "roms/nes/gamelist.xml")
        << "<gameList><game><path>./First.nes</path><name>First</name>"
           "<video>./media/First.mp4</video></game></gameList>";
    if (const char* video = SDL_getenv("RETROZ_TEST_VIDEO"))
        fs::copy_file(video, work / "roms/nes/media/First.mp4");
    else
        std::ofstream(work / "roms/nes/media/First.mp4") << "video 20 1 end";
    const auto bad = work / "notes.xyz";
    std::ofstream(bad) << "no game";
    const auto configDir = work / "profile";
    fs::create_directories(configDir);
    std::ofstream(configDir / "retroz.cfg")
        << "[paths]\ncores=" << retroz::platform::pathToUtf8(work / "cores")
        << "\nsaves=" << retroz::platform::pathToUtf8(work / "saves") << "\nskyscraper=" << argv[2]
        << "\n[library]\nfolder0=" << retroz::platform::pathToUtf8(work / "roms")
        << "\nwindow_width=1000\nwindow_height=640\n";

    Messages log;
    const auto sink =
        retroz::log::addSink([&](auto, std::string_view message) { log.add(message); });
    const auto badUtf8 = retroz::platform::pathToUtf8(bad);
    bool passed = false;
    const std::string running = "State Loading -> Running", resumed = "State PausedGUI -> Running";
    // Tab and the arrows navigate by the controls in the most recent layout.
    const auto waitForPause = [&] { return log.wait("Library: drew pause menu"); };
    const auto waitForGames = [&] { return log.wait("Library: drew games"); };
    // Another window may cover this one at any time; then none plays.
    const auto waitForVideo = [&] {
        if (videosCanPlay() && log.wait("Videos: playing ")) return true;
        if (videosCanPlay()) return false;
        std::cerr << "Videos can't play here now; not tested\n";
        return true;
    };
    const auto drive = [&] {
        if (!log.wait("Library: 2 games")) return false;
        picture("library");
        press(SDLK_RIGHT, SDL_SCANCODE_RIGHT);
        if (!waitForVideo()) return false;
        picture("video");
        withWindow([](SDL_Window* window) { SDL_HideWindow(window); });
        if (!log.waitForNoVideo()) return false;
        withWindow([](SDL_Window* window) {
            SDL_ShowWindow(window);
            SDL_RaiseWindow(window);
        });
        if (!waitForVideo()) return false;
        enter();
        if (!log.wait(running) || !log.waitForNoVideo()) return false;
        if (!log.wait("[core] Test input ready")) return false;
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = SDLK_RETURN;
        key.key.scancode = SDL_SCANCODE_RETURN;
        key.key.down = true;
        // Push both events before SDL can drain the queue. Neither updates SDL's held keys.
        SDL_Event release = key;
        release.type = SDL_EVENT_KEY_UP;
        release.key.down = false;
        SDL_Event tap[] = {key, release};
        if (SDL_PeepEvents(tap, 2, SDL_ADDEVENT, 0, 0) != 2) return false;
        if (!log.wait("[core] Test Start pressed") || !log.wait("[core] Test Start released"))
            return false;
        std::this_thread::sleep_for(1200ms); // long enough to count as play time
        if (!log.waitForNoVideo()) return false;
        escape();
        if (!waitForPause()) return false;
        picture("pause");
        if (!fs::exists(work / "saves/nes/First.srm")) {
            std::cerr << "The battery save wasn't written on pausing\n";
            return false;
        }
        // Back to the library, whose selected game is the paused one: playing it resumes it.
        press(SDLK_UP, SDL_SCANCODE_UP);
        enter();
        if (!waitForGames()) return false;
        picture("paused-library");
        if (!waitForVideo()) return false;
        enter();
        if (!log.wait(resumed) || !log.waitForNoVideo()) return false;

        // The classic menus go back to where they were opened.
        escape();
        if (!waitForPause()) return false;
        press(SDLK_DOWN, SDL_SCANCODE_DOWN, 4);
        enter();
        picture("classic");
        escape(); // to the pause menu
        if (!waitForPause()) return false;
        press(SDLK_DOWN, SDL_SCANCODE_DOWN, 6); // around to where it was
        enter();
        if (!log.wait(resumed)) return false;

        // A state is saved from the menu, and the game goes on.
        escape();
        if (!waitForPause()) return false;
        press(SDLK_DOWN, SDL_SCANCODE_DOWN);
        enter();
        if (!log.wait("Saved state", resumed)) return false;
        picture("state-saved");
        press(SDLK_F2, SDL_SCANCODE_F2);
        if (!log.wait("Saved state")) return false;
        press(SDLK_F4, SDL_SCANCODE_F4);
        if (!log.wait("Loaded state")) return false;

        // Another game replaces the paused one, and is closed.
        escape();
        if (!waitForPause()) return false;
        press(SDLK_UP, SDL_SCANCODE_UP);
        enter();
        if (!waitForGames()) return false;
        press(SDLK_RIGHT, SDL_SCANCODE_RIGHT);
        enter();
        if (!log.wait(running)) return false;
        std::this_thread::sleep_for(200ms);
        escape();
        if (!waitForPause()) return false;
        press(SDLK_UP, SDL_SCANCODE_UP);
        enter();
        if (!waitForGames()) return false;
        press(SDLK_TAB, SDL_SCANCODE_TAB, 2); // Resume, Close game…
        enter();
        if (!log.wait("Library: drew question")) return false;
        enter();
        if (!log.wait("State Loading -> NoGameGUI (game closed)") || !waitForGames()) return false;

        // Pictures are looked up: from the grid back to Settings…, then from Done to the button.
        const auto back = [](int times) {
            press(SDLK_TAB, SDL_SCANCODE_TAB, times, SDL_KMOD_LSHIFT);
        };
        bool narrow = false;
        withWindow([&](SDL_Window* window) {
            // The integration fixture uses the default 100% interface size.
            int width = 0;
            SDL_GetWindowSizeInPixels(window, &width, nullptr);
            narrow = static_cast<float>(width) <
                     retroz::library::ui::kSidebarMinWidth * SDL_GetWindowDisplayScale(window);
        });
        back(narrow ? 2 : 6);
        enter();
        if (narrow) {
            if (!log.wait("Library: drew places")) return false;
            back(2); // from All games around to Settings…
            enter();
        }
        if (!log.wait("Library: drew settings")) return false;
        if (os == retroz::platform::Os::Windows) {
            back(2); // from Done past Classic menus to Data folder…
            enter();
            if (!log.wait("Library: drew question")) return false;
            escape();
            if (!log.wait("Library: drew settings")) return false;
            press(SDLK_TAB, SDL_SCANCODE_TAB, 2);
        }
        back(os == retroz::platform::Os::Windows ? 7 : 6);
        picture("settings");
        enter();
        if (!log.wait("Library: drew get media")) return false;
        picture("get");
        enter();
        if (!log.wait("Skyscraper: 2 of 2 games found")) return false;
        picture("got");
        if (!fs::exists(configDir / "skyscraper/lists/nes/gamelist.xml")) {
            std::cerr << "The list of what was found isn't there\n";
            return false;
        }

        SDL_Event drop{};
        drop.type = SDL_EVENT_DROP_FILE;
        drop.drop.data = badUtf8.c_str();
        SDL_PushEvent(&drop);
        if (!log.wait(badUtf8 + ": ")) return false;
        picture("error");
        escape();
        enter();
        if (!log.wait(running)) return false;

        // An unavailable file should leave the current game available. Retry the same
        // dropped Unicode path once its directory is accessible again.
        const auto unavailable = work / "disconnected" / fs::path(u8"Café Cart.nes");
        const auto unavailableUtf8 = retroz::platform::pathToUtf8(unavailable);
        drop.drop.data = unavailableUtf8.c_str();
        SDL_PushEvent(&drop);
        if constexpr (retroz::platform::currentOs() == retroz::platform::Os::Windows) {
            if (!log.wait("State Running -> PausedGUI (opening game)") ||
                !log.wait(unavailableUtf8 + ": Could not open "))
                return false;
        } else {
            if (!log.wait(unavailableUtf8 + ": Could not open ") ||
                !log.wait("State Running -> PausedGUI (failed load)"))
                return false;
        }
        if (!log.wait("Library: offered file retry")) return false;
        picture("file-unavailable");
        fs::create_directories(unavailable.parent_path());
        fs::copy_file(first, unavailable);
        enter(); // Retry
        if (!log.wait("Loaded " + unavailableUtf8) || !log.wait(running)) return false;

        // The descriptor can be present when one of its tracks is unavailable.
        const auto cue = work / "disconnected" / "Disc.cue";
        const auto track = cue.parent_path() / fs::path(u8"Piste Café.iso");
        const auto cueUtf8 = retroz::platform::pathToUtf8(cue);
        const auto trackUtf8 = retroz::platform::pathToUtf8(track);
        std::ofstream(cue) << "FILE \"" << retroz::platform::pathToUtf8(track.filename())
                           << "\" BINARY\n"
                              "  TRACK 01 MODE1/2048\n"
                              "    INDEX 01 00:00:00\n";
        const auto priorLoads = log.count("State PausedGUI -> Loading");
        drop.drop.data = cueUtf8.c_str();
        SDL_PushEvent(&drop);
        if (!log.wait(cueUtf8 + ": Could not open " + trackUtf8) ||
            !log.wait("Library: offered file retry"))
            return false;
        escape(); // dismiss Retry
        if (!waitForGames()) return false;
        withWindow([](SDL_Window* window) {
            int width = 0, height = 0;
            SDL_GetWindowSize(window, &width, &height);
            const float scale =
                SDL_GetWindowDisplayScale(window) / SDL_GetWindowPixelDensity(window);
            // Resume sits to the left of Close game… in the paused-game bar.
            SDL_Event click{};
            click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            click.button.windowID = SDL_GetWindowID(window);
            click.button.button = SDL_BUTTON_LEFT;
            click.button.down = true;
            click.button.clicks = 1;
            click.button.x = static_cast<float>(width) - 166 * scale;
            click.button.y = static_cast<float>(height) - 55 * scale;
            SDL_PushEvent(&click);
            click.type = SDL_EVENT_MOUSE_BUTTON_UP;
            click.button.down = false;
            SDL_PushEvent(&click);
        });
        return log.wait(resumed) && log.count("State PausedGUI -> Loading") == priorLoads;
    };
    std::jthread driver([&] {
        passed = drive();
        if (!passed) {
            picture("failed");
            if (!videosCanPlay()) std::cerr << "The window can't be seen\n";
        }
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    });

    retroz::Options options;
    options.verbose = true;
    options.dataDir = configDir;
    const int result = retroz::App(options).run();
    driver.join();
    retroz::log::removeSink(sink);
    const retroz::library::History history(configDir / "history.txt");
    const bool kept = history.get({"nes", first}).seconds >= 1 &&
                      history.get({"nes", second}).lastPlayed > 0 &&
                      fs::exists(configDir / "library.idx");
    if (passed && !kept) std::cerr << "The history or the index wasn't kept\n";
    return result == 0 && passed && kept ? 0 : 1;
}
