#include "TestUtil.h"
#include "gui/screens/FileList.h"
#include "util/File.h"

#include <doctest.h>

#include <chrono>
#include <format>
#include <fstream>

namespace fs = std::filesystem;
using retroz::gui::centeredView;
using retroz::gui::jumpTo;
using retroz::gui::listDirectory;
using retroz::gui::ListOptions;

namespace {

ListOptions snesOnly() {
    ListOptions o;
    o.isGame = [](const std::filesystem::path& path) {
        const auto ext = retroz::file::extensionLower(path);
        return ext == "sfc" || ext == "smc" || ext == "zip";
    };
    return o;
}

void touch(const fs::path& p) { std::ofstream(p) << "x"; }

} // namespace

TEST_CASE("listDirectory sorts case-insensitively, filters and hides dot files") {
    retroz::test::TempDir dir;
    for (const char* name :
         {"zelda.sfc", "Mario.smc", "actraiser.SFC", "notes.txt", ".hidden.sfc", "Bonus.zip"}) {
        touch(dir / name);
    }
    for (const char* sub : {"roms", "Archive", ".cache"}) fs::create_directory(dir / sub);

    const auto list = listDirectory(dir.path(), snesOnly());
    CHECK(list.names ==
          std::vector<std::string>{"actraiser.SFC", "Bonus.zip", "Mario.smc", "zelda.sfc"});
    CHECK(list.shown == list.names);
    REQUIRE(list.dirs.size() == 3);
    CHECK(list.dirs[0].label == "..");
    CHECK(list.dirs[0].target == dir.path().parent_path());
    CHECK(list.dirs[1].label == "Archive");
    CHECK(list.dirs[2].label == "roms");

    ListOptions all = snesOnly();
    all.showAllExtensions = true;
    CHECK(listDirectory(dir.path(), all).names.size() == 5); // notes.txt too, still no dot files
}

TEST_CASE("listDirectory appends drives or volumes after the folders") {
    retroz::test::TempDir dir;
    fs::create_directory(dir / "sub");
    ListOptions o = snesOnly();
    o.volumes = {{"C:", fs::path("C:/")}, {"Data", fs::path("/Volumes/Data")}};
    const auto list = listDirectory(dir.path(), o);
    REQUIRE(list.dirs.size() == 4);
    CHECK(list.dirs[2].label == "[C:]");
    CHECK(list.dirs[3].label == "[Data]");
    CHECK(list.dirs[3].target == fs::path("/Volumes/Data"));
}

TEST_CASE("a missing directory lists nothing instead of failing") {
    retroz::test::TempDir dir;
    const auto list = listDirectory(dir / "gone", snesOnly());
    CHECK(list.names.empty());
}

TEST_CASE("jumpTo finds the first entry with a prefix, ignoring case") {
    const std::vector<std::string> sorted{"Aladdin", "Super Mario Kart", "super mario world",
                                          "Super Metroid", "Zelda"};
    CHECK(jumpTo(sorted, "super m") == 1);
    CHECK(jumpTo(sorted, "SUPER MARIO W") == 2);
    CHECK(jumpTo(sorted, "zel") == 4);
    CHECK(jumpTo(sorted, "a") == 0);
    CHECK_FALSE(jumpTo(sorted, "q"));
    CHECK(jumpTo(sorted, "") == 0);
}

TEST_CASE("centeredView puts the target mid-list, clamped like GUIGenericJumpTo") {
    CHECK(centeredView(50, 100, 15) == 43);
    CHECK(centeredView(2, 100, 15) == 0);
    CHECK(centeredView(98, 100, 15) == 85);
    CHECK(centeredView(1, 2, 5) == 0);
}

TEST_CASE("internal names: a GameCube or Wii image shows its disc's title") {
    retroz::test::TempDir dir;
    std::vector<std::uint8_t> disc(0x400, 0);
    const std::string title = "Super Test Adventure";
    std::ranges::copy(title, disc.begin() + 0x20);
    disc[0x18] = 0x5D; // the Wii's magic word
    disc[0x19] = 0x1C;
    disc[0x1A] = 0x9E;
    disc[0x1B] = 0xA3;
    REQUIRE(retroz::file::writeAtomic(dir / "game.iso", disc).empty());
    CHECK(retroz::gui::snesHeaderName(dir / "game.iso") == title);
    REQUIRE(
        retroz::file::writeAtomic(dir / "other.iso", std::vector<std::uint8_t>(0x400, 0)).empty());
    CHECK(retroz::gui::snesHeaderName(dir / "other.iso") == "other.iso");
}

TEST_CASE("snesHeaderName reads the internal name ZSNES's scoring picks") {
    // A 64 KiB LoROM image with a valid header at 0x7FC0.
    std::vector<std::uint8_t> rom(0x10000, 0);
    const char title[] = "SUPER TEST GAME      ";
    std::copy(title, title + 21, rom.begin() + 0x7FC0);
    rom[0x7FC0 + 23] = 9;    // ROM size
    rom[0x7FC0 + 25] = 1;    // country
    rom[0x7FC0 + 26] = 0x33; // company
    rom[0x7FC0 + 28] = 0xCB; // checksum complement 0xEDCB
    rom[0x7FC0 + 29] = 0xED;
    rom[0x7FC0 + 30] = 0x34; // checksum 0x1234
    rom[0x7FC0 + 31] = 0x12;
    rom[0x7FC0 + 60] = 0x00; // reset vector 0x8000
    rom[0x7FC0 + 61] = 0x80;
    CHECK(retroz::gui::snesHeaderName(rom) == "SUPER TEST GAME      ");

    CHECK(retroz::gui::snesHeaderName(std::vector<std::uint8_t>(100, 0)) == "** INVALID FILE **");
}

TEST_CASE("a directory of 10,000 games lists quickly") {
    retroz::test::TempDir dir;
    for (int i = 0; i < 10000; ++i) touch(dir / std::format("Game {:05}.sfc", 9999 - i));
    const auto start = std::chrono::steady_clock::now();
    const auto list = listDirectory(dir.path(), snesOnly());
    const auto ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    CHECK(list.names.size() == 10000);
    CHECK(list.names.front() == "Game 00000.sfc");
    MESSAGE("listed 10,000 files in " << ms << " ms");
    // plan.md asks for 200 ms; CI machines and sanitizer builds get more room.
    CHECK(ms < 2000.0);
}
