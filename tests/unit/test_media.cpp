#include "TestUtil.h"

#include "library/GameList.h"
#include "library/Media.h"
#include "library/Names.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>

#include <atomic>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
namespace library = retroz::library;
namespace platform = retroz::platform;
using retroz::test::TempDir;

namespace {

void put(const fs::path& path, std::string_view text = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

fs::path utf8(std::string_view name) { return platform::pathFromUtf8(name); }

// One console's games in one folder, as the scan would list them.
library::Index indexOf(const fs::path& folder, const std::vector<std::string>& games,
                       const std::string& console) {
    library::Index index;
    index.folders = {folder};
    for (const auto& game : games) index.games.push_back({0, utf8(game), console, 1, 1, true});
    return index;
}

std::vector<library::GameMedia> media(const library::Index& index, const fs::path& esDe = {}) {
    const std::atomic<bool> cancel = false;
    auto out = library::findMedia(index, esDe, cancel);
    REQUIRE(out.size() == index.games.size());
    return out;
}

std::string entry(std::string_view path, std::string_view name, std::string_view more = "") {
    return std::format("<game><path>{}</path><name>{}</name>{}</game>\n", path, name, more);
}
std::string gameList(std::string_view entries) {
    return std::format("<?xml version=\"1.0\"?>\n<gameList>\n{}</gameList>\n", entries);
}

// The same file, however its name is spelled on the way there.
bool same(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    return !a.empty() && fs::equivalent(a, b, ec);
}

} // namespace

TEST_CASE("media: names match in any case and Unicode form") {
    CHECK(library::matchKey("Pok\xC3\xA9mon.GBA") == library::matchKey("poke\xCC\x81mon.gba"));
    CHECK(library::matchKey("\xC3\x9C"
                            "BER") == library::matchKey("u\xCC\x88"
                                                        "ber"));
    // Voiced kana, Hangul syllables and Cyrillic short i, whole and in parts.
    CHECK(library::matchKey("\xE3\x81\x8C") == library::matchKey("\xE3\x81\x8B\xE3\x82\x99"));
    CHECK(library::matchKey("\xE3\x83\x91") == library::matchKey("\xE3\x83\x8F\xE3\x82\x9A"));
    CHECK(library::matchKey("\xED\x95\x9C") ==
          library::matchKey("\xE1\x84\x92\xE1\x85\xA1\xE1\x86\xAB"));
    CHECK(library::matchKey("\xD0\x99") == library::matchKey("\xD0\xB8\xCC\x86"));
    CHECK(library::matchKey("a\\b") == "a/b");
    CHECK(library::matchKey("\xFFz\xC3") == "\xFFz\xC3");
    CHECK(library::matchKey("\xE3\x81\x8B") != library::matchKey("\xE3\x81\x8C"));
    CHECK(library::matchKey("Game 1") != library::matchKey("Game 2"));
}

TEST_CASE("media: a game list is read") {
    const auto list = library::parseGameList(R"(<?xml version="1.0"?>
<gameList>
  <game>
    <path>./Test &amp; Game (U).gba</path>
    <name>Test : Game</name>
    <thumbnail>./media/covers/T.png</thumbnail>
    <image>./media/screenshots/T.png</image>
    <marquee>./media/marquees/T.png</marquee>
    <texture/>
    <video>./media/videos/T.mp4</video>
    <rating>0.75</rating>
    <desc>One line.

Another.
</desc>
    <releasedate>20031205T000000</releasedate>
    <developer>Somebody</developer>
    <publisher>Somebody Else</publisher>
    <genre>Puzzle</genre>
    <players>1-2</players>
  </game>
  <folder><path>./Disc</path><name>A disc</name></folder>
  <game><name>No path</name></game>
</gameList>)");
    CHECK(list.error.empty());
    REQUIRE(list.games.size() == 2);
    const auto& game = list.games[0];
    CHECK_FALSE(game.folder);
    CHECK(game.path == "./Test & Game (U).gba");
    CHECK(game.details == library::GameDetails{"Test : Game", "One line.\n\nAnother.", "Somebody",
                                               "Somebody Else", "Puzzle", "1-2", 20031205, 0.75f});
    CHECK(game.video == "./media/videos/T.mp4");
    CHECK(game.screenshot == "./media/screenshots/T.png");
    CHECK(game.cover == "./media/covers/T.png");
    CHECK(game.logo == "./media/marquees/T.png");
    CHECK(list.games[1].folder);
    CHECK(list.games[1].details.name == "A disc");
}

TEST_CASE("media: ES-DE's second root and broken lists are coped with") {
    const auto two = library::parseGameList(
        "<?xml version=\"1.0\"?><alternativeEmulator><label>X</label></alternativeEmulator>" +
        gameList(entry("./a.sfc", "A")).substr(21));
    CHECK(two.error.empty());
    CHECK(two.games.size() == 1);

    const auto cut = library::parseGameList("<gameList>" + entry("./a.sfc", "A") +
                                            entry("./b.sfc", "B") + "<game><path>./c");
    CHECK_FALSE(cut.error.empty());
    REQUIRE(cut.games.size() >= 2);
    CHECK(cut.games[1].details.name == "B");

    CHECK_FALSE(library::parseGameList("").error.empty());
    CHECK(library::parseGameList("not xml").games.empty());
    CHECK(library::parseGameList("<other><game><path>a</path></game></other>").games.empty());
}

TEST_CASE("media: odd dates and ratings are left out") {
    const auto details = [](std::string_view more) {
        const auto list = library::parseGameList(gameList(entry("a", "A", more)));
        REQUIRE(list.games.size() == 1);
        return list.games[0].details;
    };
    CHECK(details("<releasedate>19911121T000000</releasedate>").released == 19911121);
    CHECK(details("<releasedate>1991</releasedate>").released == 19910000);
    for (const char* bad : {"", "soon", "199111", "19911321T000000", "00000000T000000"}) {
        CHECK(details(std::format("<releasedate>{}</releasedate>", bad)).released == 0);
    }
    CHECK(details("<rating>1</rating>").rating == 1);
    CHECK(details("<rating>7</rating>").rating == 1);
    CHECK(details("<rating>-1</rating>").rating == 0);
    CHECK(details("<rating>nan</rating>").rating == 0);
}

TEST_CASE("media: EmulationStation's layout") {
    const TempDir dir;
    const auto gba = dir / "roms/gba";
    const std::string text =
        gameList(entry("./One.gba", "Game One",
                       "<video>./media/videos/One.mp4</video>"
                       "<image>./media/screenshots/One.png</image>"
                       "<thumbnail>./media/covers/One.png</thumbnail>"
                       "<marquee>./media/marquees/Gone.png</marquee>") +
                 entry("./TWO.zip", "Game Two", "<video>./media/videos/two.mp4</video>"));
    put(gba / "gamelist.xml", text);
    for (const char* file :
         {"videos/One.mp4", "screenshots/One.png", "covers/One.png", "wheels/One.png",
          "videos/Two.mp4", "covers/Three.jpg", "covers/Three.txt", "screenshots/Four.mp4"}) {
        put(gba / "media" / file);
    }
    const auto found = media(indexOf(
        dir / "roms", {"gba/One.gba", "gba/Two.gba", "gba/Three.gba", "gba/Four.gba"}, "gba"));
    CHECK(found[0].details.name == "Game One");
    CHECK(same(found[0].video, gba / "media/videos/One.mp4"));
    CHECK(same(found[0].screenshot, gba / "media/screenshots/One.png"));
    CHECK(same(found[0].cover, gba / "media/covers/One.png"));
    CHECK(same(found[0].logo, gba / "media/wheels/One.png")); // the listed one is missing
    // In the list as a .zip, in another case.
    CHECK(found[1].details.name == "Game Two");
    CHECK(same(found[1].video, gba / "media/videos/Two.mp4"));
    CHECK(found[1].cover.empty());
    // Not in the list: by the media's own name.
    CHECK(found[2].details == library::GameDetails{});
    CHECK(same(found[2].cover, gba / "media/covers/Three.jpg"));
    CHECK(found[3] == library::GameMedia{});

    // Adding the console's own folder gives the same.
    const auto own = media(indexOf(gba, {"One.gba"}, "gba"));
    CHECK(own[0] == found[0]);

    // Skyscraper's file is as it was.
    const auto after = retroz::file::readAll(gba / "gamelist.xml");
    REQUIRE(after);
    CHECK(std::string(after->begin(), after->end()) == text);
}

TEST_CASE("media: the path comes before the name, and an unclear name isn't guessed") {
    const TempDir dir;
    const auto snes = dir / "snes";
    put(snes / "gamelist.xml",
        gameList(entry("./usa/Game.sfc", "American") + entry("./japan/Game.sfc", "Japanese") +
                 entry("./Old/Moved.sfc", "Moved") +
                 entry("/home/other/roms/snes/Absolute.sfc", "Absolute")));
    const auto found = media(indexOf(dir.path(),
                                     {"snes/japan/Game.sfc", "snes/usa/Game.sfc", "snes/Game.sfc",
                                      "snes/new/Moved.sfc", "snes/Absolute.sfc"},
                                     "snes"));
    CHECK(found[0].details.name == "Japanese");
    CHECK(found[1].details.name == "American");
    CHECK(found[2].details.name.empty());
    CHECK(found[3].details.name == "Moved");
    CHECK(found[4].details.name == "Absolute");
}

TEST_CASE("media: media in subfolders belongs to the game in the same subfolder") {
    const TempDir dir;
    const auto snes = dir / "snes";
    for (const char* file : {"usa/Game.png", "japan/Game.png", "Flat.png"}) {
        put(snes / "media/covers" / file);
    }
    const auto found = media(indexOf(
        dir.path(), {"snes/japan/Game.sfc", "snes/usa/Game.sfc", "snes/usa/Flat.sfc"}, "snes"));
    CHECK(same(found[0].cover, snes / "media/covers/japan/Game.png"));
    CHECK(same(found[1].cover, snes / "media/covers/usa/Game.png"));
    CHECK(same(found[2].cover, snes / "media/covers/Flat.png"));
}

TEST_CASE("media: a folder's entry counts for the one disc inside it") {
    const TempDir dir;
    put(dir / "wii/gamelist.xml",
        gameList("<folder><path>./Sports</path><name>Sports!</name></folder>"
                 "<folder><path>./Several</path><name>Several</name></folder>"));
    const auto found = media(indexOf(
        dir.path(), {"wii/Sports/RSPE01.wbfs", "wii/Several/A.wbfs", "wii/Several/B.wbfs"}, "wii"));
    CHECK(found[0].details.name == "Sports!");
    CHECK(found[1].details.name.empty());
    CHECK(found[2].details.name.empty());
}

TEST_CASE("media: ES-DE's layout") {
    const TempDir dir;
    const auto esDe = dir / "ES-DE";
    put(esDe / "gamelists/megadrive/gamelist.xml",
        gameList(entry("./One.md", "One") + entry("./sub/Two.md", "Two")));
    put(esDe / "gamelists/snes/gamelist.xml", gameList(entry("./One.sfc", "Another console's")));
    put(esDe / "downloaded_media/megadrive/videos/One.mp4");
    put(esDe / "downloaded_media/megadrive/covers/sub/Two.png");
    put(esDe / "downloaded_media/megadrive/marquees/One.png");
    put(esDe / "downloaded_media/snes/screenshots/One.png");
    const auto found =
        media(indexOf(dir / "roms", {"genesis/One.md", "genesis/sub/Two.md"}, "genesis"), esDe);
    CHECK(found[0].details.name == "One");
    CHECK(same(found[0].video, esDe / "downloaded_media/megadrive/videos/One.mp4"));
    CHECK(same(found[0].logo, esDe / "downloaded_media/megadrive/marquees/One.png"));
    CHECK(found[0].screenshot.empty());
    CHECK(found[1].details.name == "Two");
    CHECK(same(found[1].cover, esDe / "downloaded_media/megadrive/covers/sub/Two.png"));
}

TEST_CASE("media: accents in a list from another computer") {
    const TempDir dir;
    put(dir / "gba" / utf8("Poke\xCC\x81mon.gba"));
    put(dir / "gba/media/covers" / utf8("Pok\xC3\xA9mon.png"));
    put(dir / "gba/gamelist.xml",
        gameList(entry("./Pok\xC3\xA9mon.gba", "P",
                       "<thumbnail>.\\media\\covers\\POKE\xCC\x81MON.png</thumbnail>")));
    const auto found = media(indexOf(dir.path(), {"gba/Poke\xCC\x81mon.gba"}, "gba"));
    CHECK(found[0].details.name == "P");
    CHECK_FALSE(found[0].cover.empty());
    CHECK(fs::exists(found[0].cover));
}

TEST_CASE("media: missing folders and a cancelled search do no harm") {
    const TempDir dir;
    const auto index = indexOf(dir / "gone", {"snes/A.sfc"}, "snes");
    CHECK(media(index, dir / "gone too")[0] == library::GameMedia{});
    const std::atomic<bool> cancel = true;
    CHECK(library::findMedia(index, {}, cancel).size() == 1);
}
