#include "TestUtil.h"
#include "app/LibraryScreen.h"
#include "library/Shelf.h"
#include "platform/Platform.h"

#include <SDL3/SDL.h>
#include <doctest.h>

#include <chrono>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace library = retroz::library;
using retroz::test::TempDir;
using Titles = std::vector<std::string>;

namespace {

void put(const fs::path& path, const std::string& text = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

template <typename T, typename Done>
bool wait(T& what, Done done) {
    for (int i = 0; i < 1000; ++i) {
        what();
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

constexpr std::string_view kList = "<gameList><game><path>./Kite.sfc</path><name>Kite Battalion"
                                   "</name><image>./media/kite.png</image></game></gameList>";

} // namespace

TEST_CASE("a portable shelf keeps its cached game paths after relocation") {
    const TempDir dir;
    const auto oldRoot = dir / "old";
    const auto newRoot = dir / "new";
    const auto rom = fs::path("roms/nes/Portable.nes");
    put(oldRoot / rom);
    const auto cache = fs::path("data/library.idx");
    library::History history{fs::path{}};
    std::vector<std::string> folders;
    {
        library::Shelf shelf(folders, history, oldRoot / cache, {}, {}, oldRoot);
        REQUIRE(shelf.add(oldRoot / "roms"));
        auto poll = [&] { shelf.poll(); };
        REQUIRE(wait(poll, [&] { return fs::is_regular_file(oldRoot / cache); }));
    }

    fs::rename(oldRoot, newRoot);
    folders = {retroz::platform::pathToUtf8(newRoot / "roms")};
    library::Shelf shelf(folders, history, newRoot / cache, {}, {}, newRoot);
    REQUIRE(shelf.index().games.size() == 1);
    CHECK(shelf.index().pathOf(shelf.index().games.front()) == newRoot / rom);
}

TEST_CASE("the shelf finds games and their names, and remembers them") {
    const TempDir dir;
    put(dir / "roms/snes/Kite.sfc");
    put(dir / "roms/snes/Tide.sfc");
    put(dir / "roms/snes/gamelist.xml", std::string(kList));
    put(dir / "roms/snes/media/kite.png");
    put(dir / "more/gb/Pocket.gb");
    const auto file = dir / "library.idx";
    library::History history{fs::path{}};
    std::vector<std::string> folders;
    {
        library::Shelf shelf(folders, history, file, {});
        auto poll = [&] { shelf.poll(); };
        CHECK_FALSE(shelf.scanning());
        CHECK(shelf.add(dir / "roms"));
        CHECK(shelf.add(dir / "more"));
        CHECK_FALSE(shelf.add(dir / "roms/snes")); // in the first one
        REQUIRE(wait(poll, [&] {
            return shelf.media().size() == 3 && !shelf.media()[0].screenshot.empty();
        }));
        CHECK(shelf.media()[0].details.name == "Kite Battalion");
        // Its pictures stay while another folder goes.
        shelf.remove(folders[1]);
        REQUIRE(shelf.index().games.size() == 2);
        CHECK(shelf.media()[0].details.name == "Kite Battalion");
    }
    CHECK(folders.size() == 1);
    // The next start has the games before anything is scanned.
    library::Shelf shelf(folders, history, file, {});
    CHECK(shelf.index().games.size() == 2);
    auto poll = [&] { shelf.poll(); };
    REQUIRE(wait(poll, [&] { return !shelf.media()[0].screenshot.empty(); }));
    put(dir / "roms/snes/Late.sfc");
    shelf.scan();
    REQUIRE(wait(poll, [&] { return shelf.index().games.size() == 3; }));
}

TEST_CASE("the library screen plays, pauses and keeps favourites") {
    const TempDir dir;
    put(dir / "roms/snes/Kite.sfc");
    put(dir / "roms/snes/Tide.sfc");
    retroz::config::Settings settings;
    settings.library.folders = {retroz::platform::pathToUtf8(dir / "roms")};
    library::History history(dir / "history.txt");
    Titles log;
    const auto note = [&](const char* what) { return [&log, what] { log.emplace_back(what); }; };
    retroz::LibraryScreen screen(
        settings, history, dir / "library.idx",
        {[&](const fs::path& game) { log.push_back("play " + game.stem().string()); },
         note("classic"),
         note("resume"),
         note("save"),
         note("load"),
         note("reset"),
         note("close"),
         {}});
    screen.scan();
    auto update = [&] { screen.update(); };
    REQUIRE(wait(update, [&] { return screen.view().shownTitles() == Titles{"Kite", "Tide"}; }));
    screen.view().render(1280, 800, 1);

    const auto press = [&](SDL_Keycode key, SDL_Keymod mod = SDL_KMOD_NONE, bool repeat = false) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = key;
        event.key.mod = mod;
        event.key.repeat = repeat;
        screen.handleEvent(event, nullptr);
        screen.view().render(1280, 800, 1);
    };
    const auto command = retroz::platform::currentOs() == retroz::platform::Os::MacOS
                             ? SDL_KMOD_LGUI
                             : SDL_KMOD_LCTRL;
    press(SDLK_END);
    press(SDLK_D, command);
    press(SDLK_RETURN);
    press(SDLK_RETURN, SDL_KMOD_NONE, true); // still held
    CHECK(log == Titles{"play Tide"});
    CHECK(history.get({"snes", "Tide.sfc"}).favourite);
    CHECK(library::History(dir / "history.txt").get({"snes", "Tide.sfc"}).favourite);

    screen.setPaused(dir / "roms/snes/Tide.sfc", "snes", "");
    screen.view().showPauseMenu();
    screen.view().render(1280, 800, 1);
    press(SDLK_ESCAPE);
    CHECK(log.back() == "resume");
    screen.view().showLibrary();
    screen.view().render(1280, 800, 1);

    SDL_Event text{};
    press(SDLK_F, command);
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.text = "kit";
    screen.handleEvent(text, nullptr);
    CHECK(screen.view().shownTitles() == Titles{"Kite"});
}

TEST_CASE("the keypad moves in the library only without Num Lock") {
    SDL_KeyboardEvent key{};
    key.key = SDLK_KP_8;
    CHECK(retroz::libraryKeyFor(key) == library::ui::Key::Up);
    key.mod = SDL_KMOD_NUM;
    CHECK_FALSE(retroz::libraryKeyFor(key));
    key.key = SDLK_TAB;
    key.mod = SDL_KMOD_LSHIFT;
    CHECK(retroz::libraryKeyFor(key) == library::ui::Key::BackTab);
}
