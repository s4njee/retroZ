#include "TestUtil.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <doctest.h>

#include <algorithm>
#include <vector>

namespace systems = retroz::systems;
using retroz::platform::Os;
using retroz::test::bytes;
using retroz::test::TempDir;

TEST_CASE("extensions route all eight systems") {
    using enum systems::SystemId;
    const std::pair<const char*, systems::SystemId> extensions[] = {
        {"sfc", SNES}, {"smc", SNES}, {"swc", SNES}, {"fig", SNES}, {"bs", SNES}, {"nes", NES},
        {"fds", NES},  {"unf", NES},  {"unif", NES}, {"gb", GB},    {"gbc", GBC}, {"cgb", GBC},
        {"gba", GBA},  {"cue", PSX},  {"chd", PSX},  {"pbp", PSX},  {"m3u", PSX}, {"iso", PSX},
        {"z64", N64},  {"n64", N64},  {"v64", N64},  {"nds", NDS},  {"dsi", NDS}};
    for (const auto& [ext, id] : extensions) {
        const auto* s = systems::forExtension(ext);
        REQUIRE(s);
        CHECK(s->id == id);
    }
    CHECK(systems::forExtension("txt") == nullptr);
    CHECK(systems::forExtension("") == nullptr);
}

TEST_CASE("header signatures distinguish ambiguous ROMs and PlayStation discs") {
    CHECK(systems::sniffExtension(bytes("NES\x1A")) == "nes");
    CHECK(systems::sniffExtension(bytes("FDS\x1A")) == "fds");
    CHECK(systems::sniffExtension(bytes("UNIF")) == "unif");
    CHECK(systems::sniffExtension(bytes("\x80\x37\x12\x40")) == "z64");
    CHECK(systems::sniffExtension(bytes("\x37\x80\x40\x12")) == "v64");
    CHECK(systems::sniffExtension(bytes("\x40\x12\x37\x80")) == "n64");
    CHECK(systems::sniffExtension(bytes("\x80\x37\x12")).empty());

    std::vector<std::uint8_t> gb(0x150);
    const std::uint8_t gbLogo[]{0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B,
                                0x03, 0x73, 0x00, 0x83, 0x00, 0x0C, 0x00, 0x0D};
    std::ranges::copy(gbLogo, gb.begin() + 0x104);
    CHECK(systems::sniffExtension(gb) == "gb");
    for (const auto flag : {0x80, 0xC0}) {
        gb[0x143] = static_cast<std::uint8_t>(flag);
        CHECK(systems::sniffExtension(gb) == "gbc");
    }

    std::vector<std::uint8_t> gba(0xC0);
    const auto gbaLogo = bytes("\x24\xFF\xAE\x51\x69\x9A\xA2\x21\x3D\x84\x82\x0A\x84\xE4\x09\xAD");
    std::ranges::copy(gbaLogo, gba.begin() + 4);
    CHECK(systems::sniffExtension(gba).empty());
    gba[0xB2] = 0x96;
    CHECK(systems::sniffExtension(gba) == "gba");

    // Nintendo DS: the same logo at 0xC0 and its CRC, 0xCF56, at 0x15C.
    std::vector<std::uint8_t> nds(0x200);
    std::ranges::copy(gbaLogo, nds.begin() + 0xC0);
    CHECK(systems::sniffExtension(nds).empty());
    nds[0x15C] = 0x56;
    nds[0x15D] = 0xCF;
    CHECK(systems::sniffExtension(nds) == "nds");
    CHECK(systems::forExtension("nds")->handheld());

    for (const auto pvdOffset : {16 * 2048, 16 * 2352 + 16, 16 * 2352 + 24}) {
        std::vector<std::uint8_t> disc(static_cast<std::size_t>(pvdOffset) + 512);
        std::ranges::copy(bytes("\x01"
                                "CD001\x01"),
                          disc.begin() + pvdOffset);
        CHECK(systems::sniffExtension(disc).empty()); // generic ISO 9660 isn't enough
        std::ranges::copy(bytes("PLAYSTATION"), disc.begin() + pvdOffset + 8);
        CHECK(systems::sniffExtension(disc) == "iso");
    }
    std::vector<std::uint8_t> licensed(5 * 2352);
    std::ranges::copy(bytes("Licensed  by"), licensed.begin() + 4 * 2352 + 24 + 10);
    std::ranges::copy(bytes("Sony Computer Entertainment"), licensed.begin() + 4 * 2352 + 24 + 32);
    CHECK(systems::sniffExtension(licensed) == "iso");

    std::vector<std::uint8_t> snes(systems::kHeaderBytes);
    constexpr std::size_t h = 0x7FC0 + 512;
    snes[h + 21] = 0x30; // FastROM LoROM
    snes[h + 61] = 0x80; // reset vector
    snes[h + 28] = 0x34;
    snes[h + 29] = 0x12;
    snes[h + 30] = 0xCB;
    snes[h + 31] = 0xED;
    CHECK(systems::sniffExtension(snes) == "sfc");
    snes[h + 28] = 0;
    CHECK(systems::sniffExtension(snes).empty());
}

TEST_CASE("core file names follow libretro naming per OS") {
    CHECK(systems::coreFileName("snes9x", Os::Linux) == "snes9x_libretro.so");
    CHECK(systems::coreFileName("snes9x", Os::Windows) == "snes9x_libretro.dll");
    CHECK(systems::coreFileName("snes9x", Os::MacOS) == "snes9x_libretro.dylib");
}

TEST_CASE("findCore prefers the first directory, then the preferred core in that directory") {
    TempDir a;
    TempDir b;
    const auto* snes = systems::forExtension("sfc");
    REQUIRE(snes);
    const std::vector<std::filesystem::path> paths = {a.path(), b.path()};

    CHECK_FALSE(systems::findCore(snes->cores, paths, Os::Linux));

    REQUIRE(retroz::file::writeAtomic(b / "bsnes_libretro.so", {}).empty());
    CHECK(*systems::findCore(snes->cores, paths, Os::Linux) == b / "bsnes_libretro.so");

    REQUIRE(retroz::file::writeAtomic(b / "snes9x_libretro.so", {}).empty());
    CHECK(*systems::findCore(snes->cores, paths, Os::Linux) == b / "snes9x_libretro.so");

    REQUIRE(retroz::file::writeAtomic(a / "bsnes_libretro.so", {}).empty());
    CHECK(*systems::findCore(snes->cores, paths, Os::Linux) == a / "bsnes_libretro.so");

    REQUIRE(retroz::file::writeAtomic(a / "snes9x_libretro.so", {}).empty());
    CHECK(*systems::findCore(snes->cores, paths, Os::Linux) == a / "snes9x_libretro.so");
}
