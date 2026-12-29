// Drive the windowed app with SDL events. The external emulator and core are test doubles.
#include "TestUtil.h"
#include "app/App.h"
#include "library/History.h"
#include "platform/Platform.h"
#include "util/Log.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {

bool waitFor(const std::stop_token& stop, const auto& predicate) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!stop.stop_requested() && std::chrono::steady_clock::now() < deadline) {
        if (predicate()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

void postEscape() {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_ESCAPE;
    key.key.scancode = SDL_SCANCODE_ESCAPE;
    SDL_PushEvent(&key);
}

void postQuit() {
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 1;
    const std::string_view console = argc == 3 ? argv[2] : "switch";
    const bool ps2 = console == "ps2";
    const bool threeDs = console == "3ds";
    const std::string_view emulator = ps2 ? "PCSX2" : threeDs ? "Azahar" : "Eden";
    const std::string_view pathKey = ps2 ? "pcsx2" : threeDs ? "azahar" : "eden";
    const auto os = retroz::platform::currentOs();
    const bool macos = os == retroz::platform::Os::MacOS;
    retroz::test::TempDir work;
    SDL_setenv_unsafe(macos ? "CFFIXED_USER_HOME" : "XDG_DATA_HOME", work.path().c_str(), 1);

    // Like the GL integration tests, skip if SDL cannot create a context on this runner.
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

    const auto coreDir = work / "cores";
    fs::create_directories(coreDir);
    const auto suffix = retroz::platform::dynamicLibraryExtension(os);
    fs::copy_file(argv[1], coreDir / ("mesen_libretro" + std::string(suffix)));
    if (ps2) std::ofstream(coreDir / ("pcsx2_libretro" + std::string(suffix))) << "unloadable";
    if (threeDs) std::ofstream(coreDir / ("azahar_libretro" + std::string(suffix))) << "unloadable";
    const auto fake = work / "fake emulator";
    const auto title = work / (ps2 ? "fake game.zso" : threeDs ? "fake game.3ds" : "fake game.NRO");
    const auto detachedTitle = work / (ps2       ? "keep running.zso"
                                       : threeDs ? "keep running.cci"
                                                 : "keep running.nsp");
    const auto rom = work / "ongoing.nes";
    const auto sram = work / "saves/nes/ongoing.srm";
    const auto invoked = title.string() + ".calls";
    const auto release = title.string() + ".release";
    std::ofstream(rom) << "test";
    std::ofstream(title) << "test";
    std::ofstream(detachedTitle) << "test";
    const auto argsCheck =
        ps2       ? "[ \"$#\" = 3 ] && [ \"$1\" = -batch ] && [ \"$2\" = -- ] || exit 99\n"
        : threeDs ? "[ \"$#\" = 1 ] || exit 99\n"
                  : "[ \"$#\" = 2 ] && [ \"$1\" = --game ] || exit 99\n";
    const auto titleArg = ps2 ? "game=$3\n" : threeDs ? "game=$1\n" : "game=$2\n";
    std::ofstream(fake) << "#!/bin/sh\n"
                        << argsCheck << titleArg
                        << "echo invoked >> \"$game.calls\"\n"
                           "for i in $(seq 1 200); do\n"
                           "    if [ -f \"$game.release\" ]; then\n"
                           "        echo finished > \"$game.finished\"\n"
                           "        exit 23\n"
                           "    fi\n"
                           "    sleep .05\n"
                           "done\n"
                           "exit 98\n";
    fs::permissions(fake, fs::perms::owner_exec, fs::perm_options::add);
    const auto configDir = retroz::platform::userDataDir();
    const auto expected =
        work / (macos ? "Library/Application Support/retroZ/retroZ" : "retroZ/retroZ");
    if (configDir.empty() || fs::weakly_canonical(configDir) != fs::weakly_canonical(expected)) {
        std::cerr << "Could not isolate retroZ's preferences for the test\n";
        return 1;
    }
    std::ofstream(configDir / "retroz.cfg")
        << "[paths]\ncores=" << coreDir.string() << "\n"
        << pathKey << "=" << fake.string() << "\nsaves=" << (work / "saves").string()
        << "\n"
        // The test pauses through the emulator handoff, regardless of desktop focus.
        << "[options]\npause_in_background=0\n"
        << "[gui]\nfrontend=zsnes\n"; // library_session.cpp has the library's side

    std::atomic<int> coreLoads{}, launches{}, resumes{};
    std::atomic<bool> started{}, paused{}, exited{};
    const auto sink = retroz::log::addSink([&](auto, std::string_view message) {
        if (message.starts_with("Core: retroZ Test Core")) ++coreLoads;
        if (message == "State Loading -> Running (loaded)") started = true;
        if (message.starts_with(std::string("Launched ") + std::string(emulator) + " for"))
            ++launches;
        if (message ==
            std::string("State Running -> PausedGUI (") + std::string(emulator) + " launched)") {
            paused = true;
        }
        if (message == "State PausedGUI -> Running (resume)") ++resumes;
        if (message == std::string(emulator) + " exited with status 23") exited = true;
    });
    std::atomic<bool> passed{};
    const auto titleUtf8 = retroz::platform::pathToUtf8(title);
    const auto detachedUtf8 = retroz::platform::pathToUtf8(detachedTitle);
    std::jthread driver([&](const std::stop_token& stop) {
        if (!waitFor(stop, [&] { return started.load(); })) {
            if (!stop.stop_requested()) postQuit();
            return;
        }
        // Let the core advance before losing control, for long enough to count as play time.
        std::this_thread::sleep_for(1500ms);
        SDL_Event drop{};
        drop.type = SDL_EVENT_DROP_FILE;
        drop.drop.data = titleUtf8.c_str();
        SDL_PushEvent(&drop);
        SDL_PushEvent(&drop);
        postEscape(); // must not resume the libretro game while Eden is alive
        if (!waitFor(stop, [&] { return paused && fs::exists(invoked) && fs::exists(sram); })) {
            if (!stop.stop_requested()) postQuit();
            return;
        }
        std::this_thread::sleep_for(150ms);
        const bool ignored = resumes == 0 && coreLoads == 1 && launches == 1;
        std::ofstream(release).put('\n');
        if (!waitFor(stop, [&] { return exited.load(); })) {
            if (!stop.stop_requested()) postQuit();
            return;
        }
        postEscape();
        const bool restored =
            ignored && waitFor(stop, [&] { return resumes == 1; }) && coreLoads == 1;
        drop.drop.data = detachedUtf8.c_str();
        SDL_PushEvent(&drop);
        passed = restored && waitFor(stop, [&] { return fs::exists(detachedUtf8 + ".calls"); });
        postQuit();
    });

    retroz::Options options;
    options.romPath = rom;
    options.verbose = true;
    const int result = retroz::App(options).run();
    driver.request_stop();
    driver.join();
    retroz::log::removeSink(sink);
    const retroz::library::History history(configDir / "history.txt");
    const auto played = history.get({"nes", rom});
    const bool kept = played.lastPlayed > 0 && played.seconds >= 1 && played.seconds < 20 &&
                      history.get({console, title}).lastPlayed > 0 &&
                      history.get({console, detachedTitle}).lastPlayed > 0;
    if (passed && !kept) std::cerr << "The games' play history wasn't kept\n";
    // App and SDL have shut down. The second Eden must still be able to finish on its own.
    std::ofstream(detachedUtf8 + ".release").put('\n');
    if (passed && !waitFor({}, [&] { return fs::exists(detachedUtf8 + ".finished"); })) {
        std::cerr << "Closing retroZ stopped its Eden process\n";
        return 1;
    }
    if (!passed) std::cerr << "Eden did not preserve and return control to the libretro session\n";
    return result == 0 && passed && kept ? 0 : 1;
}
