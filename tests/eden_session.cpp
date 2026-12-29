// Drive the windowed app with SDL events. The external emulator and core are test doubles.
#include "TestUtil.h"
#include "app/App.h"
#include "library/History.h"
#include "platform/Platform.h"
#include "util/Log.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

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

int fakeEmulator(const fs::path& game) {
    const auto called = fs::path(game).concat(".calls");
    const auto release = fs::path(game).concat(".release");
    std::ofstream(called, std::ios::app) << retroz::platform::pathToUtf8(game) << '\n';
    if (!waitFor({}, [&] { return fs::exists(release); })) return 98;
    std::ofstream(fs::path(game).concat(".finished")).put('\n');
    return 23;
}

} // namespace

int main(int argc, char** argv) {
    // The installed stand-in for each emulator is this program, told apart by its arguments.
    const std::string_view first = argc > 1 ? argv[1] : "";
    if (argc == 3 && first == "--game")
        return fakeEmulator(retroz::platform::pathFromUtf8(argv[2]));
    if (argc == 4 && first == "-batch" && std::string_view(argv[2]) == "--")
        return fakeEmulator(retroz::platform::pathFromUtf8(argv[3]));
    if (argc == 2 && (first.ends_with(".3ds") || first.ends_with(".cci")))
        return fakeEmulator(retroz::platform::pathFromUtf8(argv[1]));
    if (argc != 2 && argc != 3) return 1;
    const std::string_view console = argc == 3 ? argv[2] : "switch";
    const bool ps2 = console == "ps2";
    const bool threeDs = console == "3ds";
    const std::string_view emulator = ps2 ? "PCSX2" : threeDs ? "Azahar" : "Eden";
    const std::string_view pathKey = ps2 ? "pcsx2" : threeDs ? "azahar" : "eden";
    const auto os = retroz::platform::currentOs();
    const bool macos = os == retroz::platform::Os::MacOS;
    retroz::test::TempDir work;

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
    fs::copy_file(retroz::platform::pathFromUtf8(argv[1]),
                  coreDir / ("mesen_libretro" + std::string(suffix)));
    if (ps2) std::ofstream(coreDir / ("pcsx2_libretro" + std::string(suffix))) << "unloadable";
    if (threeDs) std::ofstream(coreDir / ("azahar_libretro" + std::string(suffix))) << "unloadable";
    const auto fake = work / retroz::platform::pathFromUtf8("fake emulator 遊び.exe");
    fs::copy_file(retroz::platform::pathFromUtf8(argv[0]), fake);
    const auto title = work / retroz::platform::pathFromUtf8(std::string("遊び ; & (homebrew)") +
                                                             (ps2       ? ".zso"
                                                              : threeDs ? ".3ds"
                                                                        : ".NRO"));
    const auto detachedTitle = work / (ps2       ? "keep running.zso"
                                       : threeDs ? "keep running.cci"
                                                 : "keep running.nsp");
    const auto rom = work / "ongoing.nes";
    const auto sram = work / "saves/nes/ongoing.srm";
    const auto invoked = fs::path(title).concat(".calls");
    const auto release = fs::path(title).concat(".release");
    std::ofstream(rom) << "test";
    std::ofstream(title) << "test";
    std::ofstream(detachedTitle) << "test";
    const auto configDir = work / "profile";
    fs::create_directories(configDir);
    std::ofstream(configDir / "retroz.cfg")
        << "[paths]\ncores=" << retroz::platform::pathToUtf8(coreDir) << "\n"
        << pathKey << "=" << retroz::platform::pathToUtf8(fake)
        << "\nsaves=" << retroz::platform::pathToUtf8(work / "saves")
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
        // Windows checks a disc's files before it launches the emulator, with the game paused.
        if (message.starts_with("State Running -> PausedGUI (")) paused = true;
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
        if (!waitFor(stop, [&] { return launches == 1; })) { // until then, Escape cancels it
            if (!stop.stop_requested()) postQuit();
            return;
        }
        SDL_PushEvent(&drop);
        postEscape(); // must not resume the libretro game while Eden is alive
        if (!waitFor(stop, [&] { return paused && fs::exists(invoked) && fs::exists(sram); })) {
            if (!stop.stop_requested()) postQuit();
            return;
        }
        std::this_thread::sleep_for(150ms);
        std::ifstream calls(invoked);
        std::string received;
        std::getline(calls, received);
        const bool ignored = resumes == 0 && coreLoads == 1 && launches == 1 &&
                             received == titleUtf8 && calls.peek() == std::char_traits<char>::eof();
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
        passed = restored && waitFor(stop, [&] {
                     return fs::exists(fs::path(detachedTitle).concat(".calls"));
                 });
        postQuit();
    });

    retroz::Options options;
    options.romPath = rom;
    options.verbose = true;
    options.dataDir = configDir;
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
    std::ofstream(fs::path(detachedTitle).concat(".release")).put('\n');
    if (passed &&
        !waitFor({}, [&] { return fs::exists(fs::path(detachedTitle).concat(".finished")); })) {
        std::cerr << "Closing retroZ stopped its Eden process\n";
        return 1;
    }
    if (!passed) std::cerr << "Eden did not preserve and return control to the libretro session\n";
    return result == 0 && passed && kept ? 0 : 1;
}
