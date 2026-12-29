// The player's codes for GameCube and Wii games, through Dolphin's game settings files.
#include "TestUtil.h"
#include "emu/DolphinCheats.h"
#include "emu/Session.h"
#include "util/File.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <ranges>
#include <string>
#include <vector>

namespace emu = retroz::emu;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

std::vector<std::uint8_t> discRam(std::string_view id, bool wii) {
    std::vector<std::uint8_t> ram(0x100);
    std::ranges::copy(id, ram.begin());
    const std::array<std::uint8_t, 4> magic =
        wii ? std::array<std::uint8_t, 4>{0x5D, 0x1C, 0x9E, 0xA3}
            : std::array<std::uint8_t, 4>{0xC2, 0x33, 0x9F, 0x3D};
    std::ranges::copy(magic, ram.begin() + (wii ? 0x18 : 0x1C));
    return ram;
}

std::string text(const std::filesystem::path& path) {
    const auto read = retroz::file::readAll(path);
    return read ? std::string(read->begin(), read->end()) : std::string("no file");
}

} // namespace

TEST_CASE("Dolphin's game IDs: from RAM for discs, else from the file") {
    CHECK(emu::dolphinGameId("Game.rvz", discRam("GALE01", false)) == "GALE01");
    CHECK(emu::dolphinGameId("Game.wbfs", discRam("RMCP01", true)) == "RMCP01");
    CHECK(emu::dolphinGameId("Game.iso", {}).empty());
    CHECK(emu::dolphinGameId("Game.iso", std::vector<std::uint8_t>(0x100)).empty());
    CHECK(emu::dolphinGameId("Game.iso", discRam("../../", false)).empty());
    CHECK(emu::dolphinGameId("some/loop.v2.dol", {}) == "ID-loop.v2");

    // A WAD: a 0x20 header, 0x50 bytes of certificates and a 0x10-byte ticket, each padded.
    TempDir dir;
    std::vector<std::uint8_t> wad(0x100 + 0x200);
    wad[3] = 0x20;
    wad[11] = 0x50;
    wad[19] = 0x10;
    const std::size_t title = 0x40 + 0x80 + 0x40 + 0x18C;
    wad[title + 3] = 1;
    std::ranges::copy(std::string_view("WXYE"), wad.begin() + title + 4);
    std::ranges::copy(std::string_view("01"), wad.begin() + title + 12);
    REQUIRE(retroz::file::writeAtomic(dir / "Channel.wad", wad).empty());
    CHECK(emu::dolphinGameId(dir / "Channel.wad", {}) == "WXYE01");
    wad[title + 7] = 2; // the system menu's kind of ID
    REQUIRE(retroz::file::writeAtomic(dir / "Channel.wad", wad).empty());
    CHECK(emu::dolphinGameId(dir / "Channel.wad", {}) == "0000000157585902");
    CHECK(emu::dolphinGameId(dir / "Missing.wad", {}).empty());
}

TEST_CASE("codes go into a block of the game's settings, and come out again") {
    const std::vector<std::string> codes{"04123456 00000063+C2123456 00000001",
                                         "AR:02000100 0000FFFF", "1A2B-3C4D-5E6F7"};
    const std::string mine = "[Core]\r\nMMU = True\r\n[Gecko]\n$Mine\n04000000 00000001";
    const auto with = emu::withDolphinCheats(mine, codes);
    REQUIRE(with);
    CHECK(*with == mine + "\n"
                          "# retroZ's cheats: rewritten while a game runs\n"
                          "[Gecko]\n$retroZ 1\n04123456 00000063\nC2123456 00000001\n"
                          "[Gecko_Enabled]\n$retroZ 1\n"
                          "[ActionReplay]\n$retroZ 2\n02000100 0000FFFF\n"
                          "$retroZ 3\n1A2B-3C4D-5E6F7\n"
                          "[ActionReplay_Enabled]\n$retroZ 2\n$retroZ 3\n"
                          "# end of retroZ's cheats\n");
    CHECK(*emu::withDolphinCheats(*with, codes) == *with);
    CHECK(*emu::withDolphinCheats(*with, {}) == mine + "\n");
    // What the player adds below the block stays, and a damaged block is left alone.
    CHECK(*emu::withDolphinCheats(*with + "[Video]\n", {}) == mine + "\n[Video]\n");
    CHECK_FALSE(emu::withDolphinCheats(with->substr(0, with->size() - 5), codes));
}

TEST_CASE("Dolphin gets the codes after its first frame, through its settings file") {
    TempDir dir;
    const auto rom = dir / "Disc.rztest";
    REQUIRE(retroz::file::writeAtomic(rom, bytes("seed")).empty());
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    REQUIRE(session.load(RETROZ_DOLPHINCORE_PATH, rom).empty());
    const auto ini = dir / "saves" / "User" / "GameSettings" / "GALE01.ini";
    const auto ram = session.memory(RETRO_MEMORY_SYSTEM_RAM);

    // Without codes the core is left alone: cheat_reset would switch the game's patches off.
    ram[1] = 77;
    session.applyCheats({});
    session.runFrame();
    CHECK(ram[1] == 77);

    session.applyCheats(std::vector<std::string>{"AR:04123456 00000063"});
    CHECK(ram[1] == 77); // the game can't be told yet
    CHECK_FALSE(std::filesystem::exists(ini));
    std::ranges::copy(discRam("FALE01", false) | std::views::take(0x20), ram.begin());
    session.runFrame(); // the test core counts frames in the first byte: F becomes G
    CHECK(text(ini).find("[ActionReplay]\n$retroZ 1\n04123456 00000063\n") != std::string::npos);
    CHECK(ram[1] == 1);
    CHECK(std::strcmp(reinterpret_cast<const char*>(&ram[16]), "04123456 00000063") == 0);

    // From then on, changes apply at once.
    session.applyCheats(std::vector<std::string>{"04000000 00000001", "04000004 00000001"});
    CHECK(text(ini).find("[Gecko_Enabled]\n$retroZ 1\n$retroZ 2\n") != std::string::npos);
    session.applyCheats({});
    CHECK(ram[1] == 0);
    CHECK_FALSE(std::filesystem::exists(ini));

    // Nothing is left for the next time the game starts.
    session.applyCheats(std::vector<std::string>{"04000000 00000001"});
    CHECK(std::filesystem::exists(ini));
    session.unload();
    CHECK_FALSE(std::filesystem::exists(ini));

    // Nor after a crash.
    const std::string mine = "[Core]\nMMU = True\n";
    const auto left = emu::withDolphinCheats(mine, std::vector<std::string>{"04000000 00000001"});
    REQUIRE(retroz::file::writeAtomic(ini, bytes(*left)).empty());
    REQUIRE(session.load(RETROZ_DOLPHINCORE_PATH, rom).empty());
    CHECK(text(ini) == mine);
}
