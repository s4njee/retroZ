// Golden images of the library's screens (Golden.h). The design they follow is the mock-up in
// docs/library-plan.md.
#include "Golden.h"
#include "LibraryFixture.h"

#include <doctest.h>

#include <string>

using retroz::test::checkGolden;
using retroz::test::LibraryFixture;
using Act = LibraryFixture::Act;
using Key = LibraryFixture::Key;

namespace {

// The fixture with a folder and games, in the Super Nintendo's.
struct Filled : LibraryFixture {
    Filled() {
        settings.folders = {"/games"};
        view.setItems(someGames());
        settings.place = "snes";
        view.setItems(someGames());
    }
};

// The pause menu is see-through: `frame` over a plain game.
retroz::video::Frame overGame(retroz::video::Frame frame) {
    for (auto& pixel : frame.pixels) {
        const std::uint32_t alpha = pixel >> 24u;
        std::uint32_t out = 0xFF;
        for (const unsigned shift : {16u, 8u, 0u}) {
            const std::uint32_t game = 0x6A8CB0u >> shift & 0xFFu;
            const std::uint32_t over = pixel >> shift & 0xFFu;
            out = out << 8u | (over * alpha + game * (255 - alpha) + 127) / 255;
        }
        pixel = out;
    }
    return frame;
}

} // namespace

TEST_CASE("golden: the library") {
    Filled f;
    f.draw();
    REQUIRE(f.click(Act::Tile, 2));
    checkGolden("library_main", f.draw());
    f.click(Act::Details);
    f.view.mouseLeft();
    checkGolden("library_details", f.draw());
}

TEST_CASE("golden: the library driven by keys shows the focus") {
    Filled f;
    f.settings.place = "all";
    f.view.setItems(f.someGames());
    f.draw();
    f.view.key(Key::Down);
    f.view.key(Key::Right);
    checkGolden("library_all_focus", f.draw(1000, 640));
}

TEST_CASE("golden: games without pictures, and in the cloud") {
    Filled f;
    auto items = f.someGames();
    for (std::size_t i = 0; i < items.size(); i += 2) items[i].media.screenshot.clear();
    items[2].media.cover = f.picture(41, 200, 280);
    items[1].local = items[3].local = items[4].local = false;
    f.view.setItems(std::move(items));
    checkGolden("library_missing_media", f.draw(1000, 640));
}

TEST_CASE("golden: the library's empty states") {
    LibraryFixture f;
    checkGolden("library_first_run", f.draw(1000, 640));

    f.settings.folders = {"/games"};
    f.view.setItems({});
    checkGolden("library_nothing_found", f.draw(1000, 640));
    f.view.setScanning(true, 128);
    checkGolden("library_scanning", f.draw(1000, 640));
    f.view.setScanning(false);

    f.settings.place = "gba";
    f.view.setItems(f.someGames());
    checkGolden("library_empty_console", f.draw(1000, 640));

    REQUIRE(f.click(Act::Place, 1));
    f.view.key(Key::Find);
    f.view.text("tide");
    checkGolden("library_no_match", f.draw(1000, 640));
}

TEST_CASE("golden: a narrow window, and its list of places") {
    Filled f;
    checkGolden("library_narrow", f.draw(560, 640));
    REQUIRE(f.click(Act::PlacePicker));
    checkGolden("library_narrow_places", f.draw(560, 640));
}

TEST_CASE("golden: the library at twice the scale, and larger") {
    Filled f;
    f.draw();
    f.click(Act::Tile, 1);
    checkGolden("library_2x", f.draw(1600, 1000, 2));
    f.settings.interfaceSize = 125;
    checkGolden("library_125", f.draw(1000, 640));
}

TEST_CASE("golden: a paused game, its menu and questions") {
    Filled f;
    f.view.setPaused({{f.someGames()[2].path, "Cinder Valley", "Super Nintendo"}});
    f.view.setStateShortcuts("F2", "F4");
    f.view.showPauseMenu();
    checkGolden("library_pause_menu", overGame(f.draw(1000, 640)));
    REQUIRE(f.click(Act::PauseItem, 5));
    f.view.mouseLeft();
    checkGolden("library_paused_game", f.draw(1000, 640));
    REQUIRE(f.click(Act::CloseGame));
    f.view.mouseLeft();
    checkGolden("library_question", f.draw(1000, 640));
}

TEST_CASE("golden: the library's settings and sort menu") {
    Filled f;
    f.draw(1000, 640);
    REQUIRE(f.click(Act::Settings));
    f.view.mouseLeft();
    checkGolden("library_settings", f.draw(1000, 640));
    REQUIRE(f.click(Act::CloseSettings));
    f.draw(1000, 640);
    REQUIRE(f.click(Act::Sort));
    f.view.mouseLeft();
    checkGolden("library_sort", f.draw(1000, 640));
}

TEST_CASE("golden: videos playing below the library, and their menu") {
    Filled f;
    auto items = f.someGames();
    std::vector<retroz::library::ui::View::Playing> playing;
    for (std::size_t i = 0; i < items.size(); i += 2) {
        items[i].media.video = "/videos/" + std::to_string(i) + ".mp4";
        playing.push_back({items[i].media.video, {i == 4 ? 854 : 640, 480}});
    }
    f.view.setItems(std::move(items));
    f.view.setPlaying(std::move(playing));
    f.draw();
    REQUIRE(f.click(Act::Tile, 2));
    f.click(Act::Details);
    f.view.mouseLeft();
    checkGolden("library_videos", overGame(f.draw(1100, 640)));
    REQUIRE(f.click(Act::Videos));
    f.view.mouseLeft();
    checkGolden("library_videos_menu", overGame(f.draw(1000, 640)));
}

TEST_CASE("golden: the library's settings in a low window, and without videos") {
    Filled f;
    f.settings.videoSound = true;
    f.draw(1500, 800, 2);
    REQUIRE(f.click(Act::Settings));
    f.view.mouseLeft();
    checkGolden("library_settings_low", f.draw(1500, 800, 2));
    f.view.setVideos(false, false);
    checkGolden("library_settings_no_videos", f.draw(1000, 640));
}

TEST_CASE("golden: getting pictures and videos") {
    Filled f;
    f.draw(1040, 680);
    REQUIRE(f.click(Act::Settings));
    REQUIRE(f.click(Act::GetMedia));
    f.view.mouseLeft();
    checkGolden("library_get", f.draw(1040, 680));
    f.view.key(Key::Escape);
    auto games = f.someGames();
    games[3].local = games[4].local = false;
    f.view.setItems(std::move(games));
    f.view.setGetting(
        retroz::library::ui::View::Getting{9, 24, "Super Nintendo", "Kite Battalion", false, {}});
    f.view.setPaused(
        retroz::library::ui::View::Paused{"/games/gb/Pocket Tide.gb", "Pocket Tide", "Game Boy"});
    checkGolden("library_getting", f.draw(1040, 680));
    f.view.setGetting(std::nullopt);
    f.draw(1040, 680);
    REQUIRE(f.click(Act::Settings));
    REQUIRE(f.click(Act::GetMedia));
    REQUIRE(f.click(Act::GetConsole));
    f.view.mouseLeft();
    checkGolden("library_get_consoles", f.draw(1040, 680));
}
