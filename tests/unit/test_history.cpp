#include "TestUtil.h"

#include "library/History.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
namespace library = retroz::library;
namespace platform = retroz::platform;
using library::GameKey;
using library::History;
using library::PlayRecord;
using retroz::test::TempDir;

namespace {

constexpr std::uint64_t kSecond = 1'000'000'000;

std::string read(const fs::path& path) {
    const auto bytes = retroz::file::readAll(path);
    return bytes ? std::string(bytes->begin(), bytes->end()) : std::string();
}

void write(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

} // namespace

TEST_CASE("history: favourites, last played and play time are kept") {
    const TempDir dir;
    const fs::path file = dir / "data" / "history.txt"; // the folder is made when needed
    const GameKey mario("snes", "/games/snes/Mario.sfc");
    const GameKey odd("psx", platform::pathFromUtf8("tab\there \\ \xE3\x83\x9E\n.chd"));
    {
        History history(file);
        CHECK(history.all().empty());
        CHECK(history.save().empty());
        CHECK_FALSE(fs::exists(file)); // nothing to keep yet
        history.setFavourite(mario, true);
        history.started(odd, 1'800'000'000);
        history.addPlayTime(odd, 90);
        history.addPlayTime(odd, 30);
        CHECK(history.save().empty());
    }
    History history(file);
    CHECK(history.all().size() == 2);
    CHECK(history.get(mario) == PlayRecord{true, 0, 0});
    CHECK(history.get(odd) == PlayRecord{false, 1'800'000'000, 120});
    CHECK(history.get({"nes", "Mario.nes"}) == PlayRecord{});

    history.setFavourite(mario, false); // leaves nothing to remember about it
    CHECK(history.save().empty());
    CHECK(History(file).all().size() == 1);
}

TEST_CASE("history: a moved, renamed-folder or unpacked game is still the same game") {
    const GameKey before("gba", "/games/gba/Game (USA) v1.1.zip");
    CHECK(before == GameKey("gba", "/elsewhere/Handhelds/Game (USA) v1.1.gba"));
    CHECK(before != GameKey("gba", "/games/gba/Game (USA) v1.2.zip"));
    CHECK(before != GameKey("snes", "/games/gba/Game (USA) v1.1.zip"));

    library::Game listed;
    listed.console = "gba";
    listed.relative = fs::path("sub") / "Game (USA) v1.1.gba";
    CHECK(before == GameKey(listed));
}

TEST_CASE("history: an entry made before the console was known is taken over") {
    History history({});
    history.setFavourite({"", "Disc.chd"}, true);
    history.addPlayTime({"", "Disc.chd"}, 5);
    history.addPlayTime({"psp", "Disc.chd"}, 10);
    history.started({"psp", "Disc.chd"}, 100);
    CHECK(history.all().size() == 1);
    CHECK(history.get({"psp", "Disc.chd"}) == PlayRecord{true, 100, 15});
    history.started({"", "Other.chd"}, 100);
    CHECK(history.get({"", "Other.chd"}).lastPlayed == 100);
    CHECK(history.save().empty()); // in memory only
}

TEST_CASE("history: a damaged file gives what it can, and a copy of it is kept") {
    const TempDir dir;
    const fs::path file = dir / "history.txt";
    const std::string damaged = "retroz-history 1\n"
                                "snes\t1\t5\t60\tGood\n"
                                "snes\t2\t5\t60\tNo such favourite\n"
                                "snes\t1\tx\t60\tNo date\n"
                                "snes\t1\t5\t-1\tNegative\n"
                                "snes\t1\t5\t60\t\n"
                                "snes\t1\t5\t60\tBad \\escape\n"
                                "\n"
                                "nes\t0\t7\t3\tAlso good\n"
                                "nes\t0\t7";
    write(file, damaged);
    History history(file);
    CHECK(history.all().size() == 2);
    CHECK(history.get({"snes", "Good.sfc"}) == PlayRecord{true, 5, 60});
    CHECK(history.get({"nes", "Also good.nes"}) == PlayRecord{false, 7, 3});
    CHECK(read(file) == damaged); // reading changes nothing

    history.addPlayTime({"snes", "Good.sfc"}, 1);
    CHECK(history.save().empty());
    CHECK(read(dir / "history.txt.damaged") == damaged);
    CHECK(History(file).all().size() == 2);

    // A later version's file is kept the same way.
    write(file, "retroz-history 2\nsomething new\n");
    History later(file);
    later.addPlayTime({"nes", "Game.nes"}, 1);
    CHECK(later.save().empty());
    CHECK(read(dir / "history.txt.damaged") == "retroz-history 2\nsomething new\n");
}

TEST_CASE("history: a file that can't be read is never replaced") {
    const TempDir dir;
    fs::create_directories(dir / "history.txt" / "inside"); // a folder can't be read as a file
    History history(dir / "history.txt");
    history.setFavourite({"nes", "Game.nes"}, true);
    CHECK_FALSE(history.save().empty());
    CHECK(fs::exists(dir / "history.txt" / "inside"));
}

TEST_CASE("history: only time spent playing is counted") {
    const TempDir dir;
    const fs::path file = dir / "history.txt";
    const GameKey game("nes", "Game.nes");
    History history(file);
    library::PlayTimer timer(history);
    const auto saved = [&] { return History(file).get(game); };

    std::uint64_t now = 5 * kSecond;
    const auto run = [&](int frames, bool playing) {
        for (int i = 0; i < frames; ++i) timer.tick(now += kSecond / 50, playing);
    };
    run(100, true); // no game yet
    CHECK(history.all().empty());

    timer.start(game, 1'800'000'000);
    CHECK(saved() == PlayRecord{false, 1'800'000'000, 0}); // at once
    run(1, true);                                          // the clock starts here
    run(125, true);
    CHECK(saved().seconds == 0);
    run(500, false); // paused: 2.5 s so far, of which 2 are written
    CHECK(saved().seconds == 2);
    run(1, true);
    run(25, true); // and the half second wasn't lost
    timer.stop();
    CHECK(saved().seconds == 3);
    run(500, true);
    timer.stop();
    CHECK(saved().seconds == 3);

    // Saved every minute, in case retroZ doesn't get to close the game.
    timer.start(game, 1'800'000'100);
    run(1, true);
    run(61 * 50, true);
    CHECK(saved() == PlayRecord{false, 1'800'000'100, 63});

    // The computer slept for an hour.
    timer.tick(now += 3600 * kSecond, true);
    timer.stop();
    CHECK(saved().seconds == 65);
}
