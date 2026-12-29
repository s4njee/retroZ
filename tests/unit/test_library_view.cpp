// The library's screens without a window: what keys and the mouse do, and the pieces they are
// drawn with.
#include "LibraryFixture.h"
#include "library/ui/Pictures.h"
#include "systems/Systems.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <memory>
#include <set>
#include <string>

namespace ui = retroz::library::ui;
using retroz::config::LibrarySort;
using retroz::test::LibraryFixture;
using retroz::video::Frame;
using Act = LibraryFixture::Act;
using Key = LibraryFixture::Key;
using Titles = std::vector<std::string>;

namespace {

struct Filled : LibraryFixture {
    Filled() {
        settings.folders = {"/games", "/more"};
        view.setItems(someGames());
        draw();
    }
    std::string selected() const { return view.selected() ? view.selected()->title : ""; }
    void press(Key key, int times = 1) {
        for (int i = 0; i < times; ++i) {
            view.key(key);
            view.render(1280, 800, 1);
        }
    }
};

} // namespace

TEST_CASE("every system has a console in the library, with a glyph") {
    std::set<ui::Icon> icons;
    for (const auto& system : retroz::systems::all()) {
        const auto* console = ui::console(system.key);
        REQUIRE_MESSAGE(console, std::string(system.key));
        CHECK(console->handheld == system.handheld());
        icons.insert(console->icon);
        CHECK(ui::extensionList(system.key).starts_with("."));
    }
    CHECK(ui::console("switch"));
    CHECK(ui::console("nope") == nullptr);
    CHECK(icons.size() == retroz::systems::all().size());
    CHECK(ui::extensionList("switch") == ".nsp and .xci");
    const auto all = ui::consoles();
    CHECK(std::ranges::is_sorted(
        all, {}, [](const ui::Console& c) { return std::pair(c.handheld, c.year); }));
}

TEST_CASE("icons are drawn inside their box at every size") {
    for (int i = 0; i < static_cast<int>(ui::Icon::Count); ++i) {
        for (const int side : {14, 16, 32}) {
            const auto& mask = ui::iconMask(static_cast<ui::Icon>(i), side);
            REQUIRE(mask.size() == static_cast<std::size_t>(side * side));
            CHECK_MESSAGE(std::ranges::count_if(mask, [](auto c) { return c > 100; }) > side / 4,
                          i);
        }
    }
    // Arcs end where they should: a circle in two halves keeps its distance from the centre.
    for (const auto& s : ui::pathSegments("M12 3a9 9 0 0 1 0 18a9 9 0 0 1 0-18")) {
        CHECK(std::hypot(s.bx - 12, s.by - 12) == doctest::Approx(9).epsilon(0.001));
    }
    const auto corner = ui::pathSegments("M15 2h-5a2 2 0 0 0-2 2v6");
    CHECK(corner.back().bx == doctest::Approx(8));
    CHECK(corner.back().by == doctest::Approx(10));
}

TEST_CASE("resizing a picture averages what each pixel covers") {
    Frame f;
    f.width = f.height = 2;
    f.pixels = {0xFF000000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFF000000};
    CHECK(ui::resize(f, {1, 1}).pixels == std::vector<std::uint32_t>{0xFF808080});
    const auto big = ui::resize(f, {4, 4});
    CHECK(big.pixels[0] == 0xFF000000);
    CHECK(big.pixels[1] == 0xFF000000);
    CHECK(big.pixels[2] == 0xFFFFFFFF);
    // A see-through pixel's color doesn't bleed into its neighbours.
    f.pixels = {0x00FF0000, 0xFF0000FF, 0x00FF0000, 0xFF0000FF};
    CHECK(ui::resize(f, {1, 1}).pixels[0] == 0x800000FF);
    CHECK(ui::fitted({256, 224}, {168, 126}) == ui::Size{144, 126});
    CHECK(ui::fitted({200, 100}, {168, 126}) == ui::Size{168, 84});
    CHECK(ui::fitted({4000, 1}, {100, 100}) == ui::Size{100, 1});
}

TEST_CASE("damaged pictures are refused, and shown as a page") {
    CHECK_FALSE(ui::decodePicture({}));
    const std::vector<std::uint8_t> junk(500, 0x89);
    CHECK_FALSE(ui::decodePicture(junk));
    Filled f;
    ui::Pictures pictures;
    pictures.beginDrawing();
    CHECK_FALSE(pictures.get(f.dir.path() / "none.png", {10, 10}).failed);
    pictures.waitForAll();
    pictures.poll();
    CHECK(pictures.get(f.dir.path() / "none.png", {10, 10}).failed);
}

TEST_CASE("pictures arrive fitted, stand in for other sizes, and are dropped when old") {
    LibraryFixture f;
    const auto file = f.picture(3);
    ui::Pictures pictures(1000);
    pictures.beginDrawing();
    CHECK(pictures.get(file, {168, 126}).picture == nullptr);
    pictures.waitForAll();
    CHECK(pictures.poll());
    pictures.beginDrawing();
    const auto* picture = pictures.get(file, {168, 126}).picture;
    REQUIRE(picture);
    CHECK(picture->width == 144);
    // Another size shows this one until it is made.
    CHECK(pictures.get(file, {320, 240}).picture == picture);
    pictures.waitForAll();
    pictures.poll();
    // Not asked for in one drawing, and over the budget: gone in the next.
    pictures.beginDrawing();
    pictures.beginDrawing();
    CHECK(pictures.get(file, {168, 126}).picture == nullptr);
}

TEST_CASE("a blocked thumbnail read does not delay closing the library") {
    using namespace std::chrono_literals;
    auto entered = std::make_shared<std::promise<void>>();
    auto finished = std::make_shared<std::promise<void>>();
    auto started = entered->get_future();
    auto returned = finished->get_future();
    std::promise<void> release;
    const auto blocked = release.get_future().share();
    {
        ui::Pictures pictures(1024, [entered, finished, blocked](const std::filesystem::path&) {
            entered->set_value();
            blocked.wait_for(5s);
            finished->set_value();
            return std::optional<Frame>{};
        });
        CHECK_FALSE(pictures.get("delayed.png", {32, 32}).failed);
        REQUIRE(started.wait_for(3s) == std::future_status::ready);
    }
    CHECK(returned.wait_for(0ms) == std::future_status::timeout);
    release.set_value();
    REQUIRE(returned.wait_for(3s) == std::future_status::ready);
}

TEST_CASE("the library's places count their games and hide empty consoles") {
    Filled f;
    CHECK(f.view.shownTitles().size() == 15);
    CHECK(f.view.find(Act::Place, 5)); // all, favourites, recent, snes, psx, gb
    CHECK_FALSE(f.view.find(Act::Place, 6));
    REQUIRE(f.click(Act::Place, 1));
    CHECK(f.view.shownTitles() == Titles{"Dunewalker Zero", "Velvet Static"});
    REQUIRE(f.click(Act::Place, 2));
    CHECK(f.view.shownTitles() == Titles{"Cinder Valley"});
    REQUIRE(f.click(Act::Place, 4));
    CHECK(f.settings.place == "psx");
    CHECK(f.view.shownTitles() == Titles{"Tin Orchard", "Velvet Static"});
    f.press(Key::PreviousPlace);
    CHECK(f.settings.place == "snes");
    f.press(Key::NextPlace, 9);
    CHECK(f.settings.place == "gb");
    // A place that is gone from a settings file made elsewhere.
    f.settings.place = "whatever";
    f.view.setItems(f.someGames());
    CHECK(f.settings.place == "all");
}

TEST_CASE("the library sorts") {
    Filled f;
    f.settings.place = "snes";
    const auto first = [&](LibrarySort sort) {
        f.settings.sort = sort;
        f.view.setItems(f.someGames());
        return f.view.shownTitles();
    };
    CHECK(first(LibrarySort::Name)[0] == "Ash and Anchor");
    CHECK(first(LibrarySort::Played)[0] == "Cinder Valley");
    CHECK(first(LibrarySort::Rating)[0] == "Cinder Valley");
    CHECK(first(LibrarySort::Year)[0] == "Comet Courier");
    CHECK(first(LibrarySort::Year).back() == "Mossy Depths"); // those without a year come last

    f.draw();
    REQUIRE(f.click(Act::Sort));
    f.press(Key::Up, 2);
    f.press(Key::Enter);
    CHECK(f.settings.sort == LibrarySort::Name);
    REQUIRE(f.click(Act::Sort));
    f.press(Key::Down);
    f.press(Key::Escape);
    CHECK(f.settings.sort == LibrarySort::Name);
}

TEST_CASE("keys move through the grid and play a game") {
    Filled f; // five games to a row
    f.press(Key::Right);
    CHECK(f.selected() == "Ash and Anchor");
    f.press(Key::Right, 2);
    CHECK(f.selected() == "Cinder Valley");
    f.press(Key::Left);
    CHECK(f.selected() == "Brass Meridian");
    f.press(Key::End);
    CHECK(f.selected() == "Velvet Static");
    f.press(Key::Down);
    CHECK(f.selected() == "Velvet Static");
    f.press(Key::Home);
    f.press(Key::Up);
    CHECK(f.selected() == "Ash and Anchor");
    f.press(Key::PageDown);
    CHECK(f.selected() == "Velvet Static");
    f.press(Key::PageUp);
    CHECK(f.selected() == "Copper Canyon Run"); // the same column of the first row
    f.view.text("c");
    CHECK(f.selected() == "Cinder Valley");
    f.view.text("C");
    CHECK(f.selected() == "Comet Courier");
    f.press(Key::Favourite);
    f.press(Key::Enter);
    CHECK(f.log == Titles{"favourite Comet Courier", "play Comet Courier"});
    CHECK(f.selected() == "Comet Courier");
}

TEST_CASE("searching the library") {
    Filled f;
    f.settings.place = "psx";
    f.view.setItems(f.someGames());
    f.draw();
    f.press(Key::Find);
    f.view.text("ve");
    CHECK(f.view.shownTitles() == Titles{"Velvet Static"});
    f.view.text("ry LONG");
    f.draw();
    CHECK(f.view.shownTitles().empty());
    REQUIRE(f.click(Act::SearchAll));
    CHECK(f.view.query() == "very LONG");
    CHECK(f.view.shownTitles() == Titles{"Lantern Keep and the Very Long Way Back Home"});
    f.press(Key::Find);
    f.view.text("é");
    f.press(Key::Backspace);
    CHECK(f.view.query() == "very LONG");
    f.press(Key::Down);
    CHECK(f.selected() == "Lantern Keep and the Very Long Way Back Home");
    f.press(Key::Escape);
    CHECK(f.view.query().empty());
    CHECK(f.view.shownTitles().size() == 15);
    CHECK(f.selected() == "Lantern Keep and the Very Long Way Back Home");
}

TEST_CASE("the mouse selects, plays on a double click, scrolls and drags") {
    Filled f;
    REQUIRE(f.click(Act::Tile, 3));
    CHECK(f.selected() == "Comet Courier");
    CHECK(f.log.empty());
    f.click(Act::Tile, 3, 2);
    CHECK(f.log == Titles{"play Comet Courier"});

    f.view.wheel(-3);
    f.view.render(1280, 800, 1);
    const float scrolled = f.view.scrollPosition();
    f.settings.tileSize = 320;
    f.view.setItems(f.someGames());
    f.draw();
    f.view.wheel(-100);
    f.draw();
    const float end = f.view.scrollPosition();
    CHECK(end > scrolled);
    f.view.wheel(-1);
    CHECK(f.view.scrollPosition() == end);
    const auto bar = f.view.find(Act::Scrollbar);
    REQUIRE(bar);
    f.view.mouseMoved(bar->first, bar->second);
    f.view.mousePressed(1);
    f.view.mouseMoved(bar->first, -500);
    CHECK(f.view.scrollPosition() == 0);
    f.view.mouseReleased();

    const auto slider = f.view.find(Act::TileSize);
    REQUIRE(slider);
    f.view.mouseMoved(slider->first, slider->second);
    f.view.mousePressed(1);
    f.view.mouseMoved(0, slider->second);
    f.view.mouseReleased();
    CHECK(f.settings.tileSize == 140);
    // Letting go elsewhere takes a click back.
    f.draw();
    const auto place = f.view.find(Act::Place, 1);
    f.view.mouseMoved(place->first, place->second);
    f.view.mousePressed(1);
    f.view.mouseMoved(slider->first, slider->second);
    f.view.mouseReleased();
    CHECK(f.settings.place == "all");
}

TEST_CASE("Tab reaches everything, and the selected game stays in sight") {
    Filled f;
    std::string places;
    f.press(Key::BackTab); // from the grid to the search field
    f.view.text("ve");
    CHECK(f.view.query() == "ve");
    f.press(Key::Escape);
    f.press(Key::Tab); // the tile size
    f.press(Key::Right);
    CHECK(f.settings.tileSize == 196);
    f.press(Key::Tab); // around to the first place
    f.press(Key::Down);
    f.press(Key::Enter);
    CHECK(f.settings.place == "favourites");

    f.settings.place = "all";
    f.settings.tileSize = 320;
    f.view.setItems(f.someGames());
    f.press(Key::Escape);
    f.press(Key::End);
    CHECK(f.view.scrollPosition() > 0);
    CHECK(f.view.find(Act::Tile, 14));
}

TEST_CASE("the paused game's menu") {
    Filled f;
    f.view.setPaused({{f.someGames()[2].path, "Cinder Valley", "Super Nintendo"}});
    f.view.showPauseMenu();
    f.draw();
    f.press(Key::Down);
    f.press(Key::Enter);
    f.press(Key::Down);
    f.press(Key::Enter);
    CHECK(f.log == Titles{"save", "load"});
    f.log.clear();
    // Reset asks first, and Esc says no.
    f.press(Key::Down);
    f.press(Key::Enter);
    REQUIRE(f.view.asking());
    f.press(Key::Escape);
    CHECK_FALSE(f.view.asking());
    CHECK(f.log.empty());
    f.press(Key::Enter);
    f.press(Key::Enter);
    CHECK(f.log == Titles{"reset"});
    f.press(Key::Escape);
    CHECK(f.log.back() == "resume");
    // Back to the library, on the game's tile.
    f.press(Key::Up, 4);
    f.press(Key::Enter);
    CHECK_FALSE(f.view.pauseMenu());
    CHECK(f.selected() == "Cinder Valley");
    REQUIRE(f.click(Act::CloseGame));
    REQUIRE(f.click(Act::PromptButton, 1));
    CHECK(f.log.back() == "close");
    REQUIRE(f.click(Act::Resume));
    CHECK(f.log.back() == "resume");
}

TEST_CASE("all pause menu actions fit a short window at 200 percent display scaling") {
    Filled f;
    f.view.setPaused({{f.someGames()[2].path, "Cinder Valley", "Super Nintendo"}});
    f.view.showPauseMenu();
    constexpr int width = 720, height = 480;
    REQUIRE(f.view.render(width, height, 2.0f));
    for (std::size_t row = 0; row < 6; ++row) {
        const auto hit = f.view.find(Act::PauseItem, row);
        REQUIRE(hit);
        CHECK(hit->first >= 0);
        CHECK(hit->first < width);
        CHECK(hit->second >= 0);
        CHECK(hit->second < height);
    }
    const auto last = f.view.find(Act::PauseItem, 5);
    REQUIRE(last);
    f.view.mouseMoved(last->first, last->second);
    f.view.mousePressed(1);
    f.view.mouseReleased();
    CHECK_FALSE(f.view.pauseMenu());
}

TEST_CASE("the library's settings and questions") {
    Filled f;
    REQUIRE(f.click(Act::Settings));
    // What is behind the dialog can't be clicked.
    CHECK_FALSE(f.view.find(Act::Place, 1));
    REQUIRE(f.click(Act::RemoveFolder, 1));
    REQUIRE(f.click(Act::AddFolder));
    REQUIRE(f.click(Act::Scan));
    CHECK(f.log == Titles{"remove /more", "add folder", "scan"});
    REQUIRE(f.click(Act::InterfaceSize, 1));
    CHECK(f.settings.interfaceSize == 125);
    f.press(Key::Escape);
    CHECK(f.view.find(Act::Place, 1));

    // A game that isn't downloaded is asked about.
    f.settings.interfaceSize = 100;
    f.settings.place = "gb";
    f.view.setItems(f.someGames());
    f.draw();
    f.log.clear();
    REQUIRE(f.click(Act::Tile, 0, 2));
    REQUIRE(f.view.asking());
    CHECK(f.log.empty());
    f.press(Key::Enter);
    CHECK(f.log == Titles{"play Pocket Tide"});

    std::string answer;
    f.view.ask({"Which one?",
                "",
                {{"One", [&] { answer = "one"; }}, {"Two", [&] { answer = "two"; }}},
                true});
    f.draw();
    f.press(Key::Down);
    f.press(Key::Enter);
    CHECK(answer == "two");
}

TEST_CASE("the library keeps its place when the games change") {
    Filled f;
    f.click(Act::Tile, 5);
    auto items = f.someGames();
    items.insert(items.begin(), LibraryFixture::game("snes", "Aardvark"));
    f.view.setItems(std::move(items));
    CHECK(f.selected() == "Dunewalker Zero");
    // Too small for anything, and every size on the way.
    for (int size = 1; size < 900; size += 37) f.view.render(size, size, 1.25f);
    f.view.showPauseMenu();
    f.view.render(40, 40, 2);
}

TEST_CASE("when a game was played, as text") {
    CHECK(ui::playedText(0, 1'000'000'000) == "Never");
    const std::int64_t now = 1'765'000'000; // the time zone doesn't matter for these
    CHECK(ui::playedText(now, now).starts_with("Today "));
    CHECK(ui::playedText(now - 86400, now).starts_with("Yesterday "));
    CHECK(ui::playedText(1'000'000'000, now).ends_with(" Sep 2001"));
}

TEST_CASE("scrolling 5,000 games draws only what is in sight") {
    LibraryFixture f;
    std::vector<ui::Item> items;
    std::vector<std::filesystem::path> pictures;
    for (unsigned i = 0; i < 24; ++i) pictures.push_back(f.picture(i));
    for (int i = 0; i < 5000; ++i) {
        items.push_back(LibraryFixture::game("snes", "Game " + std::to_string(i), 1990, "Action"));
        items.back().media.screenshot = pictures[static_cast<std::size_t>(i) % pictures.size()];
    }
    f.settings.folders = {"/games"};
    f.view.setItems(std::move(items));
    f.draw(2560, 1600, 2);
    const auto start = std::chrono::steady_clock::now();
    constexpr int kFrames = 60;
    for (int i = 0; i < kFrames; ++i) {
        f.view.wheel(-1);
        f.view.render(2560, 1600, 2);
    }
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    MESSAGE("a 2560x1600 drawing takes " << took.count() / kFrames << " ms");
    CHECK(f.view.scrollPosition() == doctest::Approx(3600));
    CHECK(took.count() / kFrames < 100); // far above the goal: machines under load, debug builds
}

TEST_CASE("which videos the library wants") {
    LibraryFixture f;
    auto items = f.someGames();
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i != 3) items[i].media.video = "/videos/" + std::to_string(i) + ".mp4";
    }
    f.settings.folders = {"/games"};
    f.settings.place = "snes";
    f.view.setItems(items);
    const auto files = [&] {
        std::string out;
        for (const auto& want : f.view.videosWanted()) {
            out += want.file.stem().string() + (want.sound ? "! " : " ");
        }
        return out;
    };
    f.draw();
    CHECK(files().empty()); // nothing is selected
    f.view.key(Key::Right);
    f.view.key(Key::Right);
    f.draw();
    CHECK(files() == "1 ");
    f.settings.videoSound = true;
    f.view.key(Key::Right);
    f.draw();
    CHECK(files() == "2! ");

    // The mouse previews another, without its sound. One without a video changes nothing.
    f.view.mouseMoved(f.view.find(Act::Tile, 5)->first, f.view.find(Act::Tile, 5)->second);
    f.draw();
    CHECK(files() == "5 ");
    f.view.mouseMoved(f.view.find(Act::Tile, 3)->first, f.view.find(Act::Tile, 3)->second);
    f.draw();
    CHECK(files() == "2! ");
    f.view.mouseMoved(f.view.find(Act::Tile, 5)->first, f.view.find(Act::Tile, 5)->second);
    f.view.key(Key::Right); // a key takes over from a mouse that lies there
    f.view.key(Key::Left);
    f.draw();
    CHECK(files() == "2! ");

    // All in sight, the selected one first
    f.view.mouseLeft();
    REQUIRE(f.click(Act::Videos));
    REQUIRE(f.click(Act::PopupItem, 1));
    CHECK(f.settings.videos == retroz::config::LibraryVideos::Visible);
    f.view.mouseLeft();
    f.draw();
    CHECK(files() == "2! 0 1 4 5 6 7 8 9 10 11 ");
    f.draw(1280, 300);
    CHECK(files() == "2! 0 1 4 ");

    // In the panel, the selected one plays wherever the grid is.
    f.settings.videos = retroz::config::LibraryVideos::Selected;
    f.settings.details = true;
    f.draw(1280, 400);
    f.view.wheel(-20);
    f.draw(1280, 400);
    CHECK(files() == "2! ");
    f.settings.details = false;
    f.view.wheel(-20);
    f.draw(1280, 400);
    CHECK(files().empty());

    f.view.setVideos(true, true); // less motion
    f.view.wheel(20);
    f.draw();
    CHECK(files().empty());
    f.view.setVideos(true, false);
    f.draw();
    CHECK(files() == "2! ");
    f.view.setPaused({{items[2].path, "Cinder Valley", "Super Nintendo"}});
    f.view.showPauseMenu();
    f.draw();
    CHECK(files().empty());
    f.view.showLibrary();
    f.settings.videos = retroz::config::LibraryVideos::None;
    f.view.wheel(1);
    f.draw();
    CHECK(files().empty());
    f.view.setVideos(false, false);
    f.draw();
    CHECK_FALSE(f.view.find(Act::Videos));
}

TEST_CASE("a playing video shows through the library where its picture would be") {
    LibraryFixture f;
    auto items = f.someGames();
    items[2].media.video = "/videos/2.mp4";
    f.settings.folders = {"/games"};
    f.settings.place = "snes";
    f.settings.details = true;
    f.view.setItems(items);
    f.draw();
    REQUIRE(f.click(Act::Tile, 2));
    CHECK(f.view.videoSpots().empty());
    f.view.setPlaying({{"/videos/2.mp4", {640, 480}}});
    const auto& frame = f.draw();
    REQUIRE(f.view.videoSpots().size() == 2); // in the grid and the panel
    const auto alphaAt = [&](float x, float y) {
        return frame.pixels[static_cast<std::size_t>(y) * frame.width +
                            static_cast<std::size_t>(x)] >>
               24u;
    };
    for (const auto& spot : f.view.videoSpots()) {
        CHECK(spot.box.w / spot.box.h == doctest::Approx(4.0 / 3).epsilon(0.02));
        CHECK(alphaAt(spot.box.x + spot.box.w / 2, spot.box.y + spot.box.h / 2) == 0);
        CHECK(alphaAt(spot.box.x, spot.box.y) > 200); // the corner is round
        CHECK(alphaAt(spot.box.x - 1, spot.box.y + 20) == 255);
        CHECK(alphaAt(spot.box.x + 20, spot.box.bottom()) == 255);
    }
    // A wide one leaves room above and below, as a picture does.
    f.view.setPlaying({{"/videos/2.mp4", {960, 480}}});
    f.draw();
    CHECK(f.view.videoSpots()[0].box.w / f.view.videoSpots()[0].box.h ==
          doctest::Approx(2.0).epsilon(0.02));
    f.view.setPlaying({});
    f.draw();
    CHECK(f.view.videoSpots().empty());
    for (const auto pixel : frame.pixels) REQUIRE((pixel >> 24u) == 255);
}

TEST_CASE("the videos' settings") {
    LibraryFixture f;
    f.settings.folders = {"/games"};
    f.view.setItems(f.someGames());
    // Also with everything at 200% in the default window: all of it is in reach.
    for (const float scale : {1.0f, 2.0f}) {
        CAPTURE(scale);
        f.settings.videos = retroz::config::LibraryVideos::Selected;
        f.settings.videoSound = false;
        f.draw(1600, 800, scale);
        REQUIRE(f.click(Act::Settings));
        REQUIRE(f.click(Act::VideosFor, 1));
        CHECK(f.settings.videos == retroz::config::LibraryVideos::Visible);
        REQUIRE(f.click(Act::VideoSound));
        CHECK(f.settings.videoSound);
        const auto done = f.view.find(Act::CloseSettings);
        REQUIRE(done);
        CHECK(done->second < 800 - 14 * scale);
        REQUIRE(f.click(Act::CloseSettings));
    }
    f.view.setVideos(true, true);
    f.draw();
    REQUIRE(f.click(Act::Settings));
    CHECK_FALSE(f.view.find(Act::VideoSound));
}

TEST_CASE("the dialog for getting pictures and videos") {
    LibraryFixture f;
    f.settings.folders = {"/games"};
    f.settings.place = "snes";
    f.view.setItems(f.someGames());
    f.draw();
    REQUIRE(f.click(Act::Settings));
    REQUIRE(f.click(Act::GetMedia));
    CHECK(f.view.modal());
    // Every game has a picture and none a video; the console is the one that was shown.
    REQUIRE(f.click(Act::StartGet));
    CHECK(f.log.back() == "get pictures videos for 12 of snes");
    CHECK_FALSE(f.view.modal());

    const auto open = [&] {
        REQUIRE(f.click(Act::Settings));
        REQUIRE(f.click(Act::GetMedia));
    };
    open();
    REQUIRE(f.click(Act::GetVideos));
    CHECK_FALSE(f.view.find(Act::StartGet)); // nothing is missing
    f.view.key(Key::Enter);
    CHECK(f.log.size() == 1);
    REQUIRE(f.click(Act::GetMissing));
    REQUIRE(f.click(Act::GetConsole));
    REQUIRE(f.click(Act::PopupItem, 0)); // all consoles
    // One game is only in the cloud.
    REQUIRE(f.click(Act::StartGet));
    CHECK(f.log.back() == "get pictures for 14 of all");
    open();
    REQUIRE(f.click(Act::GetPictures));
    CHECK_FALSE(f.view.find(Act::StartGet)); // nothing is chosen
    REQUIRE(f.click(Act::GetVideos));
    REQUIRE(f.click(Act::GetConsole));
    // Escape closes the menu, then the dialog.
    f.view.key(Key::Escape);
    f.draw();
    REQUIRE(f.view.find(Act::StartGet));
    f.view.key(Key::Escape);
    f.draw();
    CHECK_FALSE(f.view.modal());
    CHECK(f.log.size() == 2);
}

TEST_CASE("the dialog for getting pictures and videos works by keys and in small windows") {
    LibraryFixture f;
    f.settings.folders = {"/games"};
    f.view.setItems(f.someGames());
    f.draw(1600, 800, 2);
    REQUIRE(f.click(Act::Settings));
    REQUIRE(f.click(Act::GetMedia));
    f.draw(1600, 800, 2);
    for (const auto act : {Act::GetConsole, Act::GetMissing, Act::StartGet, Act::CancelGet}) {
        const auto at = f.view.find(act);
        REQUIRE(at);
        CHECK(at->second < 800 - 28);
    }
    f.view.key(Key::Tab); // around to the first
    f.draw(1600, 800, 2);
    f.view.key(Key::Enter);
    f.draw(1600, 800, 2);
    f.view.key(Key::Down);
    f.draw(1600, 800, 2);
    f.view.key(Key::Enter); // the first console with games
    f.draw(1600, 800, 2);
    f.view.key(Key::BackTab);
    f.draw(1600, 800, 2);
    f.view.key(Key::Enter);
    REQUIRE(f.log.size() == 1);
    CHECK(f.log.back() == "get pictures videos for 12 of snes");
}

TEST_CASE("without Skyscraper, the settings say how to get it") {
    LibraryFixture f;
    f.scraper = false;
    f.settings.folders = {"/games"};
    f.view.setItems(f.someGames());
    f.draw();
    REQUIRE(f.click(Act::Settings));
    REQUIRE(f.click(Act::GetMedia));
    CHECK(f.log.back() == "how to get Skyscraper");
    // Installed in the meantime.
    f.scraper = true;
    REQUIRE(f.click(Act::GetMedia));
    CHECK(f.view.find(Act::StartGet));
}

TEST_CASE("the bar shows how far getting pictures is") {
    LibraryFixture f;
    f.settings.folders = {"/games"};
    f.view.setItems(f.someGames());
    f.draw();
    CHECK_FALSE(f.view.find(Act::StopGetting));
    f.view.setGetting(
        retroz::library::ui::View::Getting{3, 12, "Super Nintendo", "Kite", false, {}});
    f.draw();
    REQUIRE(f.click(Act::Settings));
    CHECK_FALSE(f.view.find(Act::GetMedia)); // one at a time
    f.view.key(Key::Escape);
    f.draw();
    REQUIRE(f.click(Act::StopGetting));
    CHECK(f.log.back() == "stop getting");
    f.view.setGetting(
        retroz::library::ui::View::Getting{3, 12, "Super Nintendo", "Kite", true, {}});
    f.draw();
    CHECK_FALSE(f.view.find(Act::StopGetting));
    f.view.setGetting(
        retroz::library::ui::View::Getting{4, 12, "", "", false, "Stopped. 4 of 12 games found."});
    f.draw();
    REQUIRE(f.click(Act::StopGetting));
    CHECK(f.log.size() == 1); // that only closed it
    f.draw();
    CHECK_FALSE(f.view.find(Act::StopGetting));
}
