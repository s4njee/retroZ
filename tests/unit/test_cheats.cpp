// Cheat lists, .cht files and ZSNES's RAM search (M5).
#include "TestUtil.h"
#include "emu/CheatCodes.h"
#include "emu/Cheats.h"
#include "util/File.h"

#include <doctest.h>

#include <array>
#include <chrono>
#include <cstring>

#include <libretro.h>

namespace emu = retroz::emu;
using retroz::systems::SystemId;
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
    CHECK(text.find("cheat1_retroz_address = 0xDBF") != std::string::npos);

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
    cheats[2].address = 0x7E0002;
    cheats[2].value = 0xA1B2C3;
    cheats[2].bytes = 3;
    CHECK(emu::coreCodes(cheats) == std::vector<std::string>{"AAAA-BBBB"});
    std::array<std::uint8_t, 4> ram{};
    const emu::CheatMemory memory(SystemId::SNES, {{0x7E0000, ram}});
    emu::applyRamCheats(memory, cheats);
    CHECK(ram == std::array<std::uint8_t, 4>{0, 0, 0xC3, 0xB2}); // clipped at the end
}

TEST_CASE("exact value search narrows candidates, also matching value - 1 the first time") {
    std::array<std::uint8_t, 8> ram{5, 4, 5, 9, 0, 5, 1, 2};
    const emu::CheatMemory memory(std::nullopt, {{0, ram}});
    emu::CheatSearch search;
    search.start(memory, 1);
    CHECK(search.count() == 8);
    search.searchExact(memory, 5);
    CHECK(search.results(0, 10) == std::vector<std::uint32_t>{0, 1, 2, 5}); // 4 = 5 - 1
    CHECK(search.waiting());
    search.guiOpened();
    ram = {4, 3, 6, 9, 0, 4, 1, 2};
    search.searchExact(memory, 4);
    // 0 and 5 still match exactly; 1 was a "minus one" match and still is (3 = 4 - 1).
    CHECK(search.results(0, 10) == std::vector<std::uint32_t>{0, 1, 5});
    CHECK(search.results(1, 1) == std::vector<std::uint32_t>{1});
}

TEST_CASE("comparative search uses the RAM when the game last resumed") {
    std::array<std::uint8_t, 6> ram{10, 10, 10, 0x34, 0x12, 0};
    const emu::CheatMemory memory(std::nullopt, {{0, ram}});
    emu::CheatSearch search;
    search.start(memory, 2);
    CHECK(search.count() == 5); // the last byte can't start a 2-byte value
    CHECK(memory.read(3, 2) == 0x1234);
    ram = {11, 9, 10, 0x35, 0x12, 0};
    search.searchCompare(memory, emu::CheatSearch::Compare::Greater);
    CHECK(search.snapshotPending());
    // 1: 9|10<<8 vs 10|10<<8 is less; 0: 11|9<<8 vs 10|10<<8 is less; 3: 0x1235 > 0x1234.
    CHECK(search.results(0, 10) == std::vector<std::uint32_t>{2, 3});
    search.snapshot(memory);
    CHECK(search.previous(3) == 0x1235);
    search.searchCompare(memory, emu::CheatSearch::Compare::Equal);
    CHECK(search.count() == 2);
}

TEST_CASE("cheat memory: Mesen's NES map gives internal RAM and cartridge WRAM, not mirrors") {
    std::vector<std::uint8_t> internal(0x800), wram(0x2000), sysRam(0x800);
    // Mesen maps every RAM page of the 64 KB address space, mirrors included.
    std::vector<emu::MemoryDescriptor> maps;
    for (std::size_t page = 0; page < 0x2000; page += 0x100)
        maps.push_back({0, internal.data() + (page & 0x7FF), 0, page, 0x100});
    for (std::size_t page = 0x6000; page < 0x8000; page += 0x100)
        maps.push_back({0, wram.data() + (page - 0x6000), 0, page, 0x100});
    const auto memory = emu::buildCheatMemory(SystemId::NES, maps, sysRam);
    REQUIRE(memory.regions().size() == 2);
    CHECK(memory.regions()[0].address == 0x0000);
    CHECK(memory.regions()[0].data.data() == internal.data());
    CHECK(memory.regions()[0].data.size() == 0x800);
    CHECK(memory.regions()[1].address == 0x6000);
    CHECK(memory.regions()[1].data.size() == 0x2000);
    CHECK(memory.size() == 0x2800);
    CHECK(memory.addressDigits() == 4);
    CHECK(memory.address(0x7FF) == 0x07FFu);
    CHECK(memory.address(0x800) == 0x6000u);
    CHECK(memory.offset(0x6010) == 0x810u);
    CHECK_FALSE(memory.offset(0x0800));
    CHECK_FALSE(memory.fits(0x7FF, 2)); // a value can't run from one region into the next

    // Without a map, RETRO_MEMORY_SYSTEM_RAM at the system's RAM address.
    const auto plain = emu::buildCheatMemory(SystemId::NES, {}, sysRam);
    REQUIRE(plain.regions().size() == 1);
    CHECK(plain.regions()[0].data.data() == sysRam.data());
}

TEST_CASE("cheat memory: mGBA's GBA map gives EWRAM and IWRAM; search spans both") {
    std::vector<std::uint8_t> iwram(0x8000), ewram(0x40000), rom(0x100);
    const std::vector<emu::MemoryDescriptor> maps{
        {0, iwram.data(), 0, 0x03000000, iwram.size()},
        {0, ewram.data(), 0, 0x02000000, ewram.size()},
        {RETRO_MEMDESC_CONST, rom.data(), 0, 0x08000000, rom.size()},
    };
    const auto memory = emu::buildCheatMemory(SystemId::GBA, maps, {});
    REQUIRE(memory.regions().size() == 2);
    CHECK(memory.regions()[0].address == 0x02000000); // in address order
    CHECK(memory.addressDigits() == 8);
    ewram[0x10] = 77;
    iwram[0x20] = 77;
    emu::CheatSearch search;
    search.start(memory, 1);
    search.searchExact(memory, 78); // 77 = 78 - 1 matches the first time
    std::vector<std::uint32_t> found;
    for (auto offset : search.results(0, 10)) found.push_back(*memory.address(offset));
    CHECK(found == std::vector<std::uint32_t>{0x02000010, 0x03000020});

    emu::Cheat cheat;
    cheat.ram = true;
    cheat.address = 0x03000020;
    cheat.value = 99;
    emu::applyRamCheats(memory, std::span(&cheat, 1));
    CHECK(iwram[0x20] == 99);
    CHECK(emu::codeEquivalent(SystemId::GBA, cheat, false) ==
          std::vector<std::string>{"33000020 0063"});
}

TEST_CASE("cheat memory: N64 RDRAM is big-endian words kept in host order") {
    // Mupen64Plus keeps RDRAM as host-endian 32-bit words: N64 bytes 12 34 56 78 at 0x80000000
    // are the host word 0x12345678.
    std::vector<std::uint8_t> rdram(16);
    const std::uint32_t word = 0x12345678;
    std::memcpy(rdram.data(), &word, 4);
    const auto memory = emu::buildCheatMemory(SystemId::N64, {}, rdram);
    REQUIRE(memory.regions().size() == 1);
    CHECK(memory.bigEndian());
    CHECK(memory.byte(0) == 0x12);
    CHECK(memory.byte(3) == 0x78);
    CHECK(memory.read(0, 2) == 0x1234);
    CHECK(memory.read(1, 3) == 0x345678);
    CHECK(memory.snapshot()[1] == 0x34);

    memory.write(0x80000002, 0xABCD, 2);
    std::uint32_t after = 0;
    std::memcpy(&after, rdram.data(), 4);
    CHECK(after == 0x1234ABCD);

    // USE ONLY UPPER BYTE: the top byte of a big-endian value is at the lowest address.
    const auto upper = emu::ramCheat(memory, 4, 0x0063, 2, true);
    CHECK(upper.address == 0x80000005);
    CHECK(upper.value == 0x63);
    const auto both = emu::ramCheat(memory, 4, 0x1263, 2, false);
    CHECK(emu::codeEquivalent(SystemId::N64, both, true) ==
          std::vector<std::string>{"80000004 0012", "80000005 0063"});
}

TEST_CASE("cheat memory: gambatte's GB map and the code equivalents") {
    std::vector<std::uint8_t> wram(0x8000), hram(0x80);
    const std::vector<emu::MemoryDescriptor> maps{
        {RETRO_MEMDESC_SYSTEM_RAM, wram.data(), 0, 0xC000, 0x1000},
        {RETRO_MEMDESC_SYSTEM_RAM, wram.data() + 0x1000, 0, 0xD000, 0x1000},
        {RETRO_MEMDESC_SYSTEM_RAM, hram.data(), 0, 0xFF80, 0x80},
        {RETRO_MEMDESC_SYSTEM_RAM, wram.data() + 0x2000, 0, 0x10000, 0x6000},
    };
    const auto memory = emu::buildCheatMemory(SystemId::GBC, maps, wram);
    REQUIRE(memory.regions().size() == 3); // C000-DFFF are one block
    CHECK(memory.regions()[0].data.size() == 0x2000);
    CHECK(memory.offset(0xFF80) == 0x2000u);

    const auto lives = emu::ramCheat(memory, 0x0DBF, 0x63, 1, false);
    CHECK(lives.address == 0xCDBF);
    CHECK(emu::codeEquivalent(SystemId::GBC, lives, false) == std::vector<std::string>{"0163BFCD"});
    const auto banked = emu::ramCheat(memory, 0x207F, 1, 1, false); // HRAM is FF80-FFFE
    CHECK(banked.address == 0x10000);
    CHECK(emu::codeEquivalent(SystemId::GBC, banked, false).empty());

    emu::Cheat c;
    c.ram = true;
    c.address = 0x7E0DBF;
    c.value = 0x1263;
    c.bytes = 2;
    CHECK(emu::codeEquivalent(SystemId::SNES, c, false) ==
          std::vector<std::string>{"7E0DBF63", "7E0DC012"});
    c.address = 0x6010;
    CHECK(emu::codeEquivalent(SystemId::NES, c, false) ==
          std::vector<std::string>{"6010:63", "6011:12"});
    c.address = 0x800DBF00;
    c.bytes = 1;
    c.value = 0x63;
    CHECK(emu::codeEquivalent(SystemId::PSX, c, false) ==
          std::vector<std::string>{"300DBF00 0063"});
}

TEST_CASE(".cht RAM cheats keep system addresses; older files' offsets are mapped") {
    std::vector<std::uint8_t> internal(0x800), wram(0x2000);
    const std::vector<emu::MemoryDescriptor> maps{
        {0, internal.data(), 0, 0x0000, internal.size()},
        {0, wram.data(), 0, 0x6000, wram.size()},
    };
    const auto memory = emu::buildCheatMemory(SystemId::NES, maps, {});
    std::vector<emu::Cheat> cheats(1);
    cheats[0].ram = true;
    cheats[0].address = 0x6010;
    cheats[0].value = 5;
    const auto text = emu::serializeCheats(cheats, &memory);
    CHECK(text.find("cheat0_address = 2064") != std::string::npos); // 0x800 + 0x10
    CHECK(text.find("cheat0_retroz_address = 0x6010") != std::string::npos);
    CHECK(emu::parseCheats(text, &memory) == cheats);

    // RetroArch's (and older retroZ's) offset alone.
    const auto old = emu::parseCheats("cheats = 1\ncheat0_code = \"\"\ncheat0_enable = true\n"
                                      "cheat0_handler = 1\ncheat0_address = 2064\n"
                                      "cheat0_value = 5\n",
                                      &memory);
    REQUIRE(old.size() == 1);
    CHECK(old[0].address == 0x6010);
}

TEST_CASE("cheat search covers all 8 MB of N64 RAM") {
    std::vector<std::uint8_t> rdram(8u << 20u, 0);
    rdram[0x1234] = 42;
    rdram[rdram.size() - 4] = 42;
    const auto memory = emu::buildCheatMemory(SystemId::N64, {}, rdram);
    const auto t0 = std::chrono::steady_clock::now();
    emu::CheatSearch search;
    search.start(memory, 2);
    search.searchCompare(memory, emu::CheatSearch::Compare::Equal);
    search.snapshot(memory);
    search.searchExact(memory, 42);
    const auto ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0);
    MESSAGE("start, compare, snapshot and exact search over 8 MB: ", ms.count(), " ms");
    // The last byte in each word is stored first. Each 16-bit big-endian match starts
    // one byte before the 42, including the last possible match in RDRAM.
    REQUIRE(search.count() == 2);
    const auto matches = search.results(0, 2);
    REQUIRE(matches.size() == 2);
    CHECK(memory.address(matches[0]) == 0x80001236u);
    CHECK(memory.address(matches[1]) == 0x807ffffeu);
}

TEST_CASE("codes are checked and normalized per system") {
    const auto code = [](std::optional<SystemId> system, std::string_view text) {
        const auto c = emu::checkCode(system, text);
        return c ? c->code + " [" + c->type + "]" : std::string("invalid");
    };
    // SNES: Game Genie (with the dash), PAR, snes9x's AAAAAA:VV.
    CHECK(code(SystemId::SNES, "c2a6-d4dd") == "C2A6-D4DD [GAME GENIE]");
    CHECK(code(SystemId::SNES, "7E0DBF63 + 7e0dc00f") == "7E0DBF63+7E0DC00F [PAR]");
    CHECK(code(SystemId::SNES, "7E0DBF:63") == "7E0DBF:63 [PAR]");
    CHECK(code(SystemId::SNES, "C2A6D4DD1") == "invalid");
    CHECK(code(SystemId::SNES, "SXIOPO") == "invalid");
    // NES: Game Genie letters, PAR, Mesen's RAM codes; parts joined with "+".
    CHECK(code(SystemId::NES, "sxiopo") == "SXIOPO [GAME GENIE]");
    CHECK(code(SystemId::NES, "AEUZZAZE+SXIOPO") == "AEUZZAZE+SXIOPO [GAME GENIE]");
    CHECK(code(SystemId::NES, "0075:09") == "0075:09 [RAM CODE]");
    CHECK(code(SystemId::NES, "8123?45:67") == "8123?45:67 [RAM CODE]");
    CHECK(code(SystemId::NES, "01234567") == "01234567 [PAR]");
    CHECK(code(SystemId::NES, "C2A6-D4DD") == "invalid");
    // Game Boy: Game Genie with dashes, GameShark.
    CHECK(code(SystemId::GB, "00A-17B-C49") == "00A-17B-C49 [GAME GENIE]");
    CHECK(code(SystemId::GBC, "00a-17b") == "00A-17B [GAME GENIE]");
    CHECK(code(SystemId::GB, "010FC2D0+0199C3D0") == "010FC2D0+0199C3D0 [GAMESHARK]");
    CHECK(code(SystemId::GB, "010FC2D") == "invalid");
    // GBA: 8+8 (GameShark / Action Replay) and 8+4 (CodeBreaker), however they're separated.
    CHECK(code(SystemId::GBA, "0123ABCD 4567EF01") == "0123ABCD 4567EF01 [GAMESHARK/AR]");
    CHECK(code(SystemId::GBA, "0123abcd4567ef01") == "0123ABCD 4567EF01 [GAMESHARK/AR]");
    CHECK(code(SystemId::GBA, "0123ABCD+4567EF01") == "0123ABCD 4567EF01 [GAMESHARK/AR]");
    CHECK(code(SystemId::GBA, "3200A4C3 0063 + 8200A4C4 0063") ==
          "3200A4C3 0063+8200A4C4 0063 [CODEBREAKER]");
    CHECK(code(SystemId::GBA, "0123ABCD") == "invalid");
    CHECK(code(SystemId::GBA, "0123ABCD 456") == "invalid");
    // PlayStation and N64: GameShark address/value pairs.
    CHECK(code(SystemId::PSX, "8009C6E4 0FFF") == "8009C6E4 0FFF [GAMESHARK]");
    CHECK(code(SystemId::N64, "D00C7BF5 0020 81369C70 4200") ==
          "D00C7BF5 0020+81369C70 4200 [GAMESHARK]");
    CHECK(code(SystemId::N64, "8033B21E0064") == "8033B21E 0064 [GAMESHARK]");
    CHECK(code(SystemId::N64, "8033B21E 00640") == "invalid");
    CHECK(code(SystemId::PSX, "C2A6-D4DD") == "invalid");
    // Nintendo DS: Action Replay DS, lines of two 8-digit words.
    CHECK(code(SystemId::NDS, "94000130 FFFB0000+02000100 0000FFFF") ==
          "94000130 FFFB0000+02000100 0000FFFF [ACTION REPLAY]");
    CHECK(code(SystemId::NDS, "2212345600000063") == "22123456 00000063 [ACTION REPLAY]");
    CHECK(code(SystemId::NDS, "22123456 0063") == "invalid");
    // GameCube and Wii: Gecko unless the code says it is Action Replay's.
    CHECK(code(SystemId::GameCube, "04123456 00000063 + c212345600000001") ==
          "04123456 00000063+C2123456 00000001 [GECKO]");
    CHECK(code(SystemId::Wii, "ar:04123456 00000063+02000100 0000FFFF") ==
          "AR:04123456 00000063+02000100 0000FFFF [ACTION REPLAY]");
    CHECK(code(SystemId::GameCube, "AR 04123456 00000063") ==
          "AR:04123456 00000063 [ACTION REPLAY]");
    CHECK(code(SystemId::GameCube, "AR:04123456 00000063") ==
          code(SystemId::GameCube, "AR: 0412345600000063")); // loaded again, it stays the same
    CHECK(code(SystemId::GameCube, "1a2b-3c4d-5e6f7 ZZZZ-0000-11111") ==
          "1A2B-3C4D-5E6F7+ZZZZ-0000-11111 [ACTION REPLAY]");
    CHECK(code(SystemId::GameCube, "1A2B-3C4D-5E6F") == "invalid");
    CHECK(code(SystemId::GameCube, "1A2B-3C4D-5E6FI") == "invalid");
    CHECK(code(SystemId::GameCube, "AR:") == "invalid");
    CHECK(code(SystemId::Wii, "04123456 0063") == "invalid");
    // An unknown system: anything goes to the core as typed.
    CHECK(code(std::nullopt, "whatever 1") == "WHATEVER 1 [CODE]");
    CHECK(code(SystemId::SNES, "  ") == "invalid");

    CHECK(emu::corePartsSeparately(SystemId::NES));
    CHECK_FALSE(emu::corePartsSeparately(SystemId::PSX)); // a part may depend on the one before
    std::vector<emu::Cheat> cheats(2);
    cheats[0].code = "AEUZZAZE+SXIOPO";
    cheats[1].code = "0075:09";
    CHECK(emu::coreCodes(cheats, true) ==
          std::vector<std::string>{"AEUZZAZE", "SXIOPO", "0075:09"});
    CHECK(emu::coreCodes(cheats, false).front() == "AEUZZAZE+SXIOPO");
}

TEST_CASE("cheat memory: the DS's main RAM from melonDS DS's map, and Action Replay codes") {
    std::vector<std::uint8_t> main(4u << 20u), itcm(0x8000);
    // melonDS DS maps main RAM (with mirrors over 16 MB), the ITCM and the DTCM.
    const std::vector<emu::MemoryDescriptor> maps{
        {RETRO_MEMDESC_SYSTEM_RAM, main.data(), 0, 0x02000000, main.size()},
        {RETRO_MEMDESC_SYSTEM_RAM, itcm.data(), 0, 0x01000000, itcm.size()},
    };
    const auto memory = emu::buildCheatMemory(SystemId::NDS, maps, main);
    REQUIRE(memory.regions().size() == 1);
    CHECK(memory.regions()[0].address == 0x02000000);
    CHECK(memory.size() == main.size());
    CHECK(memory.addressDigits() == 8);
    const auto lives = emu::ramCheat(memory, 0x123456, 0x63, 1, false);
    CHECK(lives.address == 0x02123456);
    CHECK(emu::codeEquivalent(SystemId::NDS, lives, false) ==
          std::vector<std::string>{"22123456 00000063"});
}

TEST_CASE("cheat memory: the Wii's two memories from Dolphin's map, in big-endian order") {
    std::vector<std::uint8_t> mem1(24u << 20u), mem2(64u << 20u);
    const std::vector<emu::MemoryDescriptor> maps{
        {RETRO_MEMDESC_BIGENDIAN, mem1.data(), 0, 0x80000000, mem1.size()},
        {RETRO_MEMDESC_BIGENDIAN, mem2.data(), 0, 0x90000000, mem2.size()},
    };
    // 1000 is 03 E8, the high byte first.
    mem1[0x123456] = 0x03;
    mem1[0x123457] = 0xE8;
    mem2[0x10] = 0x03;
    mem2[0x11] = 0xE8;

    const auto wii = emu::buildCheatMemory(SystemId::Wii, maps, mem1);
    REQUIRE(wii.regions().size() == 2);
    CHECK(wii.bigEndian());
    emu::CheatSearch search;
    search.start(wii, 2);
    CHECK(search.count() == wii.size() - 2);
    search.searchExact(wii, 1000);
    REQUIRE(search.count() == 2);
    const auto found = search.results(0, 10);
    REQUIRE(found.size() == 2);
    CHECK(*wii.address(found[0]) == 0x80123456u);
    CHECK(*wii.address(found[1]) == 0x90000010u);
    CHECK(search.results(1, 10) == std::vector<std::uint32_t>{found[1]});
    CHECK(search.results(2, 10).empty());

    const auto money = emu::ramCheat(wii, found[0], 9999, 2, false);
    emu::applyRamCheats(wii, std::vector{money});
    CHECK(mem1[0x123456] == 0x27);
    CHECK(mem1[0x123457] == 0x0F);
    CHECK(emu::codeEquivalent(SystemId::Wii, money, true) ==
          std::vector<std::string>{"00123456 00000027", "00123457 0000000F"});
    // Gecko's plain writes don't reach the second memory.
    CHECK(emu::codeEquivalent(SystemId::Wii, emu::ramCheat(wii, found[1], 1, 1, false), true)
              .empty());

    const auto gameCube = emu::buildCheatMemory(SystemId::GameCube, std::span(maps).first(1), mem1);
    CHECK(gameCube.size() == mem1.size());
    CHECK(gameCube.bigEndian());
}
