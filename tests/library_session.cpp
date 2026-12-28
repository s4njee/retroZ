// The library in the running application, driven by keys: a game is started, paused, left and
// closed, and what goes wrong is said there. With RETROZ_SHOTS set to a folder, pictures of the
// window are written to it.
#include "TestUtil.h"
#include "app/App.h"
#include "library/History.h"
#include "platform/Platform.h"
#include "util/Log.h"
#include "util/Png.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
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
    // Waits for a message that starts with `text`, after the last one that was waited for.
    bool wait(std::string_view text) {
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        while (std::chrono::steady_clock::now() < deadline) {
            {
                const std::lock_guard lock(mutex_);
                for (std::size_t i = next_; i < all_.size(); ++i) {
                    if (!all_[i].starts_with(text)) continue;
                    next_ = i + 1;
                    return true;
                }
            }
            std::this_thread::sleep_for(10ms);
        }
        std::cerr << "Never logged: " << text << "\n";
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

// Runs `what` with the window, where windows are to be used.
void withWindow(void (*what)(SDL_Window*)) {
    SDL_RunOnMainThread(
        [](void* data) {
            int count = 0;
            SDL_Window** windows = SDL_GetWindows(&count);
            if (count > 0) reinterpret_cast<void (*)(SDL_Window*)>(data)(windows[0]);
            SDL_free(windows);
        },
        reinterpret_cast<void*>(what), true);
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

void picture(const std::string& name) {
    const char* folder = SDL_getenv("RETROZ_SHOTS");
    if (!folder) return;
    std::this_thread::sleep_for(300ms);
    std::string path = (fs::path(folder) / (name + ".png")).string();
    SDL_RunOnMainThread(
        [](void* data) {
            int width = 0, height = 0, count = 0;
            SDL_Window** windows = SDL_GetWindows(&count);
            if (count > 0) SDL_GetWindowSizeInPixels(windows[0], &width, &height);
            SDL_free(windows);
            retroz::video::Frame frame, turned;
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
            retroz::png::write(*static_cast<std::string*>(data), turned);
        },
        &path, true);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 1; // the test core and the stand-in for Skyscraper
    const auto os = retroz::platform::currentOs();
    const bool macos = os == retroz::platform::Os::MacOS;
    retroz::test::TempDir work;
    SDL_setenv_unsafe(macos ? "CFFIXED_USER_HOME" : "XDG_DATA_HOME", work.path().c_str(), 1);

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
    const auto configDir = retroz::platform::userDataDir();
    const auto expected =
        work / (macos ? "Library/Application Support/retroZ/retroZ" : "retroZ/retroZ");
    if (configDir.empty() || fs::weakly_canonical(configDir) != fs::weakly_canonical(expected)) {
        std::cerr << "Could not isolate retroZ's preferences for the test\n";
        return 1;
    }
    std::ofstream(configDir / "retroz.cfg")
        << "[paths]\ncores=" << (work / "cores").string() << "\nsaves=" << (work / "saves").string()
        << "\nskyscraper=" << argv[2] << "\n[library]\nfolder0=" << (work / "roms").string()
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
        if (!log.wait("Saved state") || !log.wait(resumed)) return false;
        picture("state-saved");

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
        back(6);
        enter();
        if (!log.wait("Library: drew settings")) return false;
        back(6);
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
        return log.wait(running);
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
