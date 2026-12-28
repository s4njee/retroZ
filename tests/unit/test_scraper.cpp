#include "TestUtil.h"
#include "library/Media.h"
#include "library/Scraper.h"
#include "library/Shelf.h"
#include "platform/Platform.h"
#include "platform/Program.h"

#include <doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace library = retroz::library;
namespace platform = retroz::platform;
using library::ScrapeEnd;
using retroz::test::TempDir;
using namespace std::chrono_literals;

namespace {

void put(const fs::path& path, const std::string& text = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

// Copied files run on every system; links to a program don't on all.
fs::path makeProgram(const fs::path& path) {
    fs::create_directories(path.parent_path());
    fs::copy_file(RETROZ_TESTSKYSCRAPER_PATH, path);
    return path;
}

struct Fixture {
    TempDir dir;
    library::Scraper scraper;
    library::ScrapeOrder order;
    Fixture() {
        order.program = platform::pathFromUtf8(RETROZ_TESTSKYSCRAPER_PATH);
        order.folder = dir / "data/skyscraper";
    }
    void game(const std::string& console, const std::string& name, const std::string& text = "x") {
        const auto path = dir / "roms" / platform::pathFromUtf8(name);
        put(path, text);
        order.games.push_back({console, path, platform::pathToUtf8(path.stem())});
    }
    library::ScrapeProgress wait() {
        for (int i = 0; i < 2000 && scraper.progress().running; ++i) {
            std::this_thread::sleep_for(5ms);
        }
        REQUIRE_FALSE(scraper.progress().running);
        return scraper.progress();
    }
    library::ScrapeProgress run() {
        scraper.start(order);
        return wait();
    }
    std::vector<library::GameMedia> media() const {
        library::Index index;
        index.folders = {dir / "roms"};
        for (const auto& game : order.games) {
            library::Game entry;
            entry.relative = game.path.lexically_relative(dir / "roms");
            entry.console = game.console;
            index.games.push_back(entry);
        }
        const std::atomic<bool> cancel = false;
        return library::findMedia(index, {}, cancel, order.folder);
    }
};

} // namespace

TEST_CASE("Skyscraper is found where it is usually installed") {
    const TempDir dir;
    const std::string name =
        platform::currentOs() == platform::Os::Windows ? "Skyscraper.exe" : "Skyscraper";
    CHECK(platform::findSkyscraper({}, dir / "home", "", {dir / "usual"}).empty());
    const auto inPath = makeProgram(dir / "path" / name);
    const std::string between = platform::currentOs() == platform::Os::Windows ? ";" : ":";
    const auto searchPath =
        between + platform::pathToUtf8(dir / "none") + between + platform::pathToUtf8(dir / "path");
    CHECK(platform::findSkyscraper({}, dir / "home", searchPath, {}) == inPath);
    const auto usual = makeProgram(dir / "usual" / name);
    CHECK(platform::findSkyscraper({}, dir / "home", searchPath, {dir / "usual"}) == usual);
    const auto home = makeProgram(dir / "home/.local/bin" / name);
    CHECK(platform::findSkyscraper({}, dir / "home", searchPath, {dir / "usual"}) == home);
    // What the settings say counts alone.
    const auto own =
        makeProgram(dir / "own" / ("scraper" + std::string(home.extension().string())));
    CHECK(platform::findSkyscraper(own, dir / "home", searchPath, {}) == own);
    CHECK(platform::findSkyscraper(dir / "gone", dir / "home", searchPath, {}).empty());
    CHECK(platform::findSkyscraper("Skyscraper", dir / "home", searchPath, {}).empty());
    if (platform::currentOs() == platform::Os::Linux) {
        makeProgram(dir / "images/Skyscraper-3.20.0-x86_64.AppImage");
        const auto newer = makeProgram(dir / "images/Skyscraper-3.21.2-x86_64.AppImage");
        CHECK(platform::findSkyscraper({}, {}, "", {dir / "images"}) == newer);
    }
}

TEST_CASE("a program that can't be started says why") {
    platform::Program program;
    CHECK_FALSE(program.start({"/no/such/program"}).empty());
    CHECK_FALSE(program.running());
    CHECK_FALSE(program.pollExit());
    CHECK(program.read(0ms).empty());
}

TEST_CASE("a written game list reads the same") {
    library::ListedGame game;
    game.path = "/roms/Tom & <Jerry>  \"2\".sfc";
    game.details = {"Tom & Jerry", "Two\nlines", "Dev", "Pub", "Action", "1-2", 19940401, 0.85f};
    game.video = "../a/b.mp4";
    game.screenshot = "../a/b.png";
    game.cover = "../a/c.png";
    game.logo = "../a/d.png";
    library::ListedGame bare;
    bare.path = "/roms/Pokémon.gb";
    const std::vector games{game, bare};
    const auto read = library::parseGameList(library::writeGameList(games));
    CHECK(read.error.empty());
    REQUIRE(read.games.size() == 2);
    CHECK(read.games[0].path == game.path);
    CHECK(read.games[0].details == game.details);
    CHECK(read.games[0].video == game.video);
    CHECK(read.games[0].screenshot == game.screenshot);
    CHECK(read.games[0].cover == game.cover);
    CHECK(read.games[0].logo == game.logo);
    CHECK(read.games[1].path == bare.path);
    CHECK(read.games[1].details == library::GameDetails{});
}

TEST_CASE("Skyscraper's output is understood however it is cut up") {
    // From version 3.21.2, with a game whose name is one of its messages.
    const std::string text =
        "\033[0;32m#1/3\033[0m \033[1;33m(T1)\033[0m \033[1;34m---- Game 'Kite' found! :) "
        "----\033[0m\r\n"
        "\033[1;34m#1/3\033[0m, (\033[1;32m1\033[0m/\033[1;33m0\033[0m)\r\n"
        "Elapsed time   : \033[1;33m00:00:17\033[0m\r\n"
        " \033[1;32m 3\033[0mResponse delayed for 3s\r"
        "\033[0;32m#2/3\033[0m \033[1;33m(T1)\033[0m \033[1;33m---- Game 'been blacklisted at "
        "ScreenScraper' not found :( ----\033[0m\r\n"
        "\033[1;34m#2/3\033[0m, (\033[1;32m1\033[0m/\033[1;33m1\033[0m)\r\n";
    for (std::size_t cut = 0; cut <= text.size(); ++cut) {
        library::SkyscraperOutput output;
        output.take(std::string_view(text).substr(0, cut));
        output.take(std::string_view(text).substr(cut));
        REQUIRE(output.done == 2);
        REQUIRE(output.found == 1);
        REQUIRE(output.trouble == ScrapeEnd::Done);
        REQUIRE(output.lastLine == "#2/3, (1/1)");
    }
    const auto after = [](std::string_view line) {
        library::SkyscraperOutput output;
        output.take(line);
        output.take("\n");
        return output;
    };
    CHECK(after("Your daily ScreenScraper request limit has been reached, exiting nicely...")
              .trouble == ScrapeEnd::DailyLimit);
    CHECK(after("The ScreenScraper API is currently closed, exiting nicely...").trouble ==
          ScrapeEnd::ServiceDown);
    CHECK(after("Skyscraper has apparently been blacklisted at ScreenScraper, exiting nicely...")
              .trouble == ScrapeEnd::Blocked);
    CHECK(after("You have very little disk space left on the Skyscraper media export storage")
              .trouble == ScrapeEnd::DiskFull);
    CHECK(after("Retrying request with timeout of 60s...").noAnswers == 1);
    // Being turned away once doesn't matter if the next try is let in.
    library::SkyscraperOutput output;
    output.take("The screenscraper service is currently closed or too busy to handle requests from "
                "unregistered and inactive users. … in '/home/me/.skyscraper/config.ini'.\n");
    CHECK(output.trouble == ScrapeEnd::NeedsAccount);
    CHECK(output.settingsFile == "/home/me/.skyscraper/config.ini");
    output.take("#1/1, (1/0)\n");
    CHECK(output.trouble == ScrapeEnd::Done);
}

TEST_CASE("the command for Skyscraper") {
    const TempDir dir;
    library::ScrapeOrder order;
    order.program = dir / "bin/Skyscraper";
    order.folder = dir / "data";
    const auto roms = dir / "roms" / "gc";
    const std::vector<library::ScrapeGame> games{{"gamecube", roms / "A  B.tgc", "A"}};
    const auto has = [](const std::vector<std::string>& command, std::string_view option,
                        std::string_view value) {
        const auto it = std::ranges::find(command, option);
        return it != command.end() && it + 1 != command.end() && *(it + 1) == value;
    };
    auto command = library::skyscraperCommand(order, games, true);
    CHECK(command.front() == platform::pathToUtf8(order.program));
    CHECK(command.back() == platform::pathToUtf8(games[0].path));
    CHECK(has(command, "-p", "gc"));
    CHECK(has(command, "-s", "screenscraper"));
    CHECK(has(command, "-i", platform::pathToUtf8(roms)));
    CHECK(has(command, "-d", platform::pathToUtf8(order.folder / "cache" / "gamecube")));
    CHECK(has(command, "--flags", "unattend,nohints,nosubdirs,videos,nomarquees,notextures"));
    CHECK(has(command, "--addext", "*.gcm *.tgc *.iso *.rvz *.gcz *.wia *.ciso *.dol *.elf *.m3u"));
    order.videos = false;
    command = library::skyscraperCommand(order, games, false);
    CHECK(std::ranges::find(command, "-s") == command.end());
    CHECK(has(command, "-a", platform::pathToUtf8(order.folder / "artwork.xml")));
    // Every console has a name there; these differ.
    CHECK(library::skyscraperPlatform("genesis") == "megadrive");
    CHECK(library::skyscraperPlatform("sms") == "mastersystem");
    CHECK(library::skyscraperPlatform("gg") == "gamegear");
    CHECK(library::skyscraperPlatform("32x") == "sega32x");
    CHECK(library::skyscraperPlatform("snes") == "snes");
}

TEST_CASE("new results are added to a list and don't take away what it had") {
    const TempDir dir;
    const auto roms = dir / "roms", data = dir / "data";
    std::vector<library::ListedGame> games(1);
    games[0].path = platform::pathToUtf8(roms / "Kite.sfc");
    games[0].details.name = "Kite";
    games[0].video = "../../media/snes/1/Kite.mp4";
    std::vector<library::ListedGame> written(3);
    written[0].path = "./Kite.sfc"; // Skyscraper's settings can ask for relative paths
    written[0].screenshot = platform::pathToUtf8(data / "media/snes/1/Kite.png");
    written[1].path = platform::pathToUtf8(roms / "Tide.sfc");
    written[1].details.name = "Tide";
    written[2].path = platform::pathToUtf8(roms / "folder");
    written[2].folder = true;
    library::mergeGames(games, written, roms, data / "lists/snes");
    REQUIRE(games.size() == 2);
    CHECK(games[0].details.name == "Kite");
    CHECK(games[0].video == "../../media/snes/1/Kite.mp4");
    CHECK(platform::pathFromUtf8(games[0].screenshot) == fs::path("../../media/snes/1/Kite.png"));
    CHECK(games[1].details.name == "Tide");
}

TEST_CASE("games are looked up and their pictures found") {
    Fixture f;
    f.game("snes", "snes/Kite & Co  (USA).sfc");
    f.game("snes", "snes/Tide.sfc", "unknown");
    f.game("psx", "psx/One/disc.cue");
    f.game("psx", "psx/Two/disc.cue"); // the same name as the other
    f.game("genesis", "md/Pokémon.md");
    for (int i = 0; i < 8; ++i) f.game("gb", "gb/" + std::to_string(i) + ".gb");
    const auto end = f.run();
    CHECK(end.end == ScrapeEnd::Done);
    CHECK(end.done == 13);
    CHECK(end.found == 12);
    CHECK(library::describe(end).line == "12 of 13 games found.");
    CHECK(library::describe(end).message.empty());
    CHECK(f.scraper.takeResults());
    CHECK_FALSE(f.scraper.takeResults());
    const auto media = f.media();
    for (std::size_t i = 0; i < media.size(); ++i) {
        CAPTURE(i);
        CHECK(media[i].screenshot.empty() == (i == 1));
        CHECK(media[i].cover.empty() == (i == 1));
        CHECK(media[i].video.empty() == (i == 1));
    }
    CHECK(media[0].details.name == "Kite & Co  (USA) & Friends");
    CHECK(media[0].details.released == 19940401);
    CHECK(media[2].screenshot != media[3].screenshot);
    CHECK(media[4].details.name == "Pokémon & Friends");
    // Nothing is written beside the games.
    CHECK(std::distance(fs::recursive_directory_iterator(f.dir / "roms"), {}) == 19);
}

TEST_CASE("only what was asked for is looked up, and it adds to what is there") {
    Fixture f;
    f.game("snes", "snes/Kite.sfc");
    f.order.videos = false;
    f.run();
    CHECK(f.media()[0].video.empty());
    const auto picture = f.media()[0].screenshot;
    CHECK_FALSE(picture.empty());
    f.order.videos = true;
    f.order.pictures = false;
    f.run();
    CHECK_FALSE(f.media()[0].video.empty());
    CHECK(f.media()[0].screenshot == picture);
}

TEST_CASE("what ScreenScraper refuses is explained, and what was found stays") {
    struct Row {
        const char* kind;
        ScrapeEnd end;
        std::size_t found;
        const char* title;
    };
    for (const auto& [kind, reason, found, title] :
         {Row{"limit", ScrapeEnd::DailyLimit, 1, "That was all for today"},
          Row{"anonymous", ScrapeEnd::DailyLimit, 1, "ScreenScraper wants an account"},
          Row{"account", ScrapeEnd::NeedsAccount, 1, "ScreenScraper wants an account"}}) {
        CAPTURE(kind);
        Fixture f;
        f.game("snes", "snes/Kite.sfc");
        f.game("snes", "snes/Tide.sfc", kind);
        f.game("gb", "gb/Never asked.gb");
        const auto end = f.run();
        CHECK(end.end == reason);
        CHECK(end.found == found);
        CHECK(end.done == 2);
        CHECK(library::describe(end).title == title);
        CHECK_FALSE(f.media()[0].screenshot.empty());
        CHECK(f.media()[2].screenshot.empty());
    }
    Fixture f;
    f.game("snes", "snes/Kite.sfc", "login");
    const auto login = f.run();
    CHECK(login.end == ScrapeEnd::WrongAccount);
    const auto message = library::describe(login).message;
    CAPTURE(message);
    CHECK(message.find("/home/me/.skyscraper/config.ini") != std::string::npos);
    // In a new file even the section is commented out.
    CHECK(message.find("Remove the ;") != std::string::npos);

    Fixture down;
    down.game("snes", "snes/Kite.sfc", "down");
    down.game("snes", "snes/Tide.sfc", "down");
    CHECK(down.run().end == ScrapeEnd::ServiceDown);
}

TEST_CASE("the next run starts with the games that weren't looked up yet") {
    Fixture f;
    f.game("snes", "snes/A.sfc", "unknown");
    f.game("snes", "snes/B.sfc", "limit");
    f.game("snes", "snes/C.sfc");
    CHECK(f.run().found == 0);
    CHECK(f.media()[2].screenshot.empty());
    // A second time, the limit comes after C.
    CHECK(f.run().found == 1);
    CHECK_FALSE(f.media()[2].screenshot.empty());
}

TEST_CASE("a game Skyscraper trips over doesn't end it, and one that is gone is left out") {
    Fixture f;
    f.game("snes", "a/Crash.sfc", "crash");
    f.game("snes", "b/Kite.sfc");
    f.game("snes", "b/Gone.sfc");
    fs::remove(f.order.games.back().path);
    const auto end = f.run();
    CHECK(end.end == ScrapeEnd::Done);
    CHECK(end.found == 1);
    CHECK(end.done == 3);
    // If nothing works, it says so.
    Fixture bad;
    bad.game("snes", "a/Crash.sfc", "crash");
    bad.game("snes", "b/Crash.sfc", "crash");
    bad.game("snes", "c/Kite.sfc");
    const auto failed = bad.run();
    CHECK(failed.end == ScrapeEnd::Failed);
    CHECK(failed.problem == "Something is wrong with this game.");
    bad.order.program = "/no/such/program";
    CHECK(bad.run().end == ScrapeEnd::Failed);
}

TEST_CASE("stopping keeps what was found, and a played game makes the rest wait") {
    Fixture f;
    f.game("snes", "snes/Kite.sfc");
    f.game("snes", "snes/Slow.sfc", "slow");
    f.game("gb", "gb/Later.gb");
    f.scraper.hold(true);
    f.scraper.start(f.order);
    std::this_thread::sleep_for(100ms);
    CHECK(f.scraper.progress().running);
    CHECK(f.scraper.progress().done == 0);
    f.scraper.hold(false);
    if (platform::currentOs() != platform::Os::Windows) {
        // It shows while Skyscraper is still at the next one.
        for (int i = 0; i < 1000 && f.scraper.progress().done == 0; ++i) {
            std::this_thread::sleep_for(5ms);
        }
        CHECK(f.scraper.progress().done == 1);
        CHECK(f.scraper.progress().title == "Slow");
    }
    f.scraper.stop();
    CHECK(f.scraper.progress().stopping);
    const auto end = f.wait();
    CHECK(end.end == ScrapeEnd::Stopped);
    CHECK(end.done < 3);
    if (platform::currentOs() != platform::Os::Windows) {
        CHECK(end.found == 2);
        CHECK_FALSE(f.media()[0].screenshot.empty());
    }
    CHECK(f.media()[2].screenshot.empty());
}

TEST_CASE("leaving retroZ doesn't wait for Skyscraper") {
    const auto start = std::chrono::steady_clock::now();
    {
        Fixture f;
        f.game("snes", "snes/Slow.sfc", "slow");
        f.scraper.start(f.order);
        std::this_thread::sleep_for(200ms);
    }
    CHECK(std::chrono::steady_clock::now() - start < 3s);
}
