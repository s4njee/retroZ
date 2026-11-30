// Cheat lists, .cht files and ZSNES's RAM search (M5).
#include "TestUtil.h"
#include "emu/Cheats.h"
#include "util/File.h"

#include <doctest.h>

#include <array>

namespace emu = retroz::emu;
using retroz::test::TempDir;

TEST_CASE(".cht files use RetroArch's format and round-trip") {
    std::vector<emu::Cheat> cheats(2);
    cheats[0].description = "Infinite \"lives\"";
    cheats[0].code = "C2A6-D4DD";
    cheats[1].description = "Max money";
    cheats[1].ram = true;
    cheats[1].address = 0x0DBF;
    cheats[1].value = 0x1234;
    cheats[1].bytes = 2;
    cheats[1].enabled = false;
    const auto text = emu::serializeCheats(cheats);
    CHECK(text.starts_with("cheats = 2\n"));
    CHECK(text.find("cheat0_code = \"C2A6-D4DD\"") != std::string::npos);
    CHECK(emu::parseCheats(text) == cheats);

    // A RetroArch file without retroZ's fields.
    const auto ra = emu::parseCheats("cheats = 1\ncheat0_desc = \"x\"\ncheat0_code = \"\"\n"
                                     "cheat0_enable = true\ncheat0_handler = 1\n"
                                     "cheat0_address = 16\ncheat0_value = 99\n"
                                     "cheat0_memory_search_size = 4\n");
    REQUIRE(ra.size() == 1);
    CHECK(ra[0].ram);
    CHECK(ra[0].bytes == 2);
    CHECK(ra[0].address == 16);
}

TEST_CASE("ZSNES binary .cht files become PAR codes") {
    std::array<std::uint8_t, 28> e{};
    e[0] = 0x00; // on
    e[1] = 0x63; // value
    e[2] = 0xBF;
    e[3] = 0x0D;
    e[4] = 0x7E; // $7E0DBF
    const char desc[] = "99 LIVES";
    std::copy(desc, desc + 8, e.begin() + 8);
    const auto cheats = emu::parseZsnesCheats(e);
    REQUIRE(cheats);
    REQUIRE(cheats->size() == 1);
    CHECK((*cheats)[0].code == "7E0DBF63");
    CHECK((*cheats)[0].description == "99 LIVES");
    CHECK((*cheats)[0].enabled);
    e[0] = 0x04; // off
    CHECK_FALSE((*emu::parseZsnesCheats(e))[0].enabled);
    CHECK_FALSE(emu::parseZsnesCheats(std::span(e).first(27)));

    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "game.cht", e).empty());
    CHECK(emu::loadCheats(dir / "game.cht")->size() == 1);
    REQUIRE(emu::saveCheats(dir / "game.cht", *cheats).empty());
    CHECK(emu::loadCheats(dir / "game.cht") == cheats);
}

TEST_CASE("codes go to the core; RAM cheats are written into RAM") {
    std::vector<emu::Cheat> cheats(3);
    cheats[0].code = "AAAA-BBBB";
    cheats[1].code = "CCCC-DDDD";
    cheats[1].enabled = false;
    cheats[2].ram = true;
    cheats[2].address = 2;
    cheats[2].value = 0xA1B2C3;
    cheats[2].bytes = 3;
    CHECK(emu::coreCodes(cheats) == std::vector<std::string>{"AAAA-BBBB"});
    std::array<std::uint8_t, 4> ram{};
    emu::applyRamCheats(ram, cheats);
    CHECK(ram == std::array<std::uint8_t, 4>{0, 0, 0xC3, 0xB2}); // clipped at the end
    CHECK(emu::displayAddress(0x0DBF, true) == 0x7E0DBF);
    CHECK(emu::displayAddress(0x0DBF, false) == 0x0DBF);
}

TEST_CASE("exact value search narrows candidates, also matching value - 1 the first time") {
    std::array<std::uint8_t, 8> ram{5, 4, 5, 9, 0, 5, 1, 2};
    emu::CheatSearch search;
    search.start(ram, 1);
    CHECK(search.count() == 8);
    search.searchExact(ram, 5);
    CHECK(search.results(0, 10) == std::vector<std::uint32_t>{0, 1, 2, 5}); // 4 = 5 - 1
    CHECK(search.waiting());
    search.guiOpened();
    ram = {4, 3, 6, 9, 0, 4, 1, 2};
    search.searchExact(ram, 4);
    // 0 and 5 still match exactly; 1 was a "minus one" match and still is (3 = 4 - 1).
    CHECK(search.results(0, 10) == std::vector<std::uint32_t>{0, 1, 5});
    CHECK(search.results(1, 1) == std::vector<std::uint32_t>{1});
}

TEST_CASE("comparative search uses the RAM when the game last resumed") {
    std::array<std::uint8_t, 6> ram{10, 10, 10, 0x34, 0x12, 0};
    emu::CheatSearch search;
    search.start(ram, 2);
    CHECK(search.count() == 5); // the last byte can't start a 2-byte value
    CHECK(search.read(ram, 3) == 0x1234);
    ram = {11, 9, 10, 0x35, 0x12, 0};
    search.searchCompare(ram, emu::CheatSearch::Compare::Greater);
    CHECK(search.snapshotPending());
    // 1: 9|10<<8 vs 10|10<<8 is less; 0: 11|9<<8 vs 10|10<<8 is less; 3: 0x1235 > 0x1234.
    CHECK(search.results(0, 10) == std::vector<std::uint32_t>{2, 3});
    search.snapshot(ram);
    CHECK(search.previous(3) == 0x1235);
    search.searchCompare(ram, emu::CheatSearch::Compare::Equal);
    CHECK(search.count() == 2);
}
