#include "TestUtil.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <doctest.h>

#include <algorithm>
#include <string_view>
#include <vector>

namespace systems = retroz::systems;
using retroz::platform::Os;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

void put32be(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4) b.resize(at + 4);
    for (int i = 0; i < 4; ++i)
        b[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}

void put32le(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4) b.resize(at + 4);
    for (int i = 0; i < 4; ++i)
        b[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
}

void putText(std::vector<std::uint8_t>& b, std::size_t at, std::string_view text) {
    if (b.size() < at + text.size()) b.resize(at + text.size());
    std::ranges::copy(text, b.begin() + static_cast<std::ptrdiff_t>(at));
}

// A plain disc image's first 0x400 bytes: the magic word at 0x1C (GameCube) or 0x18 (Wii).
std::vector<std::uint8_t> discHeader(bool wii, std::string_view title, std::size_t at = 0) {
    std::vector<std::uint8_t> b(at + 0x400, 0);
    putText(b, at, wii ? "RSBE01" : "GALE01");
    putText(b, at + 0x20, title);
    put32be(b, at + (wii ? 0x18 : 0x1C), wii ? 0x5D1C9EA3u : 0xC2339F3Du);
    return b;
}

// A DOL with one text section; `wii` puts an mfspr r3, HID4 in it.
std::vector<std::uint8_t> dol(bool wii) {
    std::vector<std::uint8_t> b(0x120, 0);
    put32be(b, 0x00, 0x100);
    put32be(b, 0x48, 0x80003100u);
    put32be(b, 0x90, 0x20);
    put32be(b, 0x100, 0x38600000u);          // li r3, 0
    if (wii) put32be(b, 0x104, 0x7C73FBA6u); // mfspr r3, HID4 (Dolphin's pattern)
    return b;
}

const systems::System* system(std::string_view ext, const std::vector<std::uint8_t>& header) {
    return systems::systemFor(ext, header);
}

} // namespace

TEST_CASE("GameCube and Wii: the header settles extensions they share with each other and PSX") {
    using enum systems::SystemId;
    // Plain images, by their magic words, whatever the extension says.
    CHECK(system("iso", discHeader(false, "Game"))->id == GameCube);
    CHECK(system("iso", discHeader(true, "Game"))->id == Wii);
    CHECK(system("gcm", discHeader(false, "Game"))->id == GameCube);
    // A PlayStation disc, or anything unrecognized, stays a PlayStation .iso, as before.
    std::vector<std::uint8_t> psx(16 * 2048 + 64, 0);
    putText(psx, 16 * 2048,
            std::string_view("\x01"
                             "CD001\x01",
                             7));
    putText(psx, 16 * 2048 + 8, "PLAYSTATION");
    CHECK(system("iso", psx)->id == PSX);
    CHECK(system("iso", std::vector<std::uint8_t>(4096, 0))->id == PSX);
    CHECK(system("m3u", {})->id == PSX);

    // Containers: RVZ and WIA keep a disc type at 0x48; GCZ a sub-type at 4; CISO the disc's
    // first block at 0x8000; WBFS is always Wii.
    for (const char* magic : {"RVZ\x01", "WIA\x01"}) {
        std::vector<std::uint8_t> b;
        putText(b, 0, magic);
        put32be(b, 0x48, 1);
        CHECK(system("rvz", b)->id == GameCube);
        put32be(b, 0x48, 2);
        CHECK(system("wia", b)->id == Wii);
    }
    std::vector<std::uint8_t> gcz;
    put32le(gcz, 0, 0xB10BC001u);
    put32le(gcz, 4, 1);
    CHECK(system("gcz", gcz)->id == Wii);
    put32le(gcz, 4, 0);
    CHECK(system("gcz", gcz)->id == GameCube);
    auto ciso = discHeader(true, "Game", 0x8000);
    putText(ciso, 0, "CISO");
    CHECK(system("ciso", ciso)->id == Wii);
    std::vector<std::uint8_t> wbfs;
    putText(wbfs, 0, "WBFS");
    CHECK(system("wbfs", wbfs)->id == Wii);
    CHECK(system("wad", {})->id == Wii);
    CHECK(system("tgc", {})->id == GameCube);

    // Homebrew: GameCube unless its code reads HID4, as Dolphin decides.
    CHECK(system("dol", dol(false))->id == GameCube);
    CHECK(system("dol", dol(true))->id == Wii);
    std::vector<std::uint8_t> elf(0x100, 0);
    putText(elf, 0,
            "\x7F"
            "ELF");
    elf[4] = 1;                      // 32-bit
    elf[5] = 2;                      // big-endian
    put32be(elf, 0x1C, 0x34);        // program headers
    elf[0x2D] = 1;                   // one of them
    put32be(elf, 0x34 + 4, 0x80);    // its offset
    put32be(elf, 0x34 + 16, 8);      // size
    put32be(elf, 0x34 + 24, 5);      // flags: readable, executable
    put32be(elf, 0x80, 0x7C13FBA6u); // mfspr r0, HID4
    CHECK(system("elf", elf)->id == Wii);
    put32be(elf, 0x80, 0x60000000u); // nop
    CHECK(system("elf", elf)->id == GameCube);

    // Disc titles for LOAD GAME.
    CHECK(systems::discTitle(discHeader(false, "The Legend of Zelda")) == "The Legend of Zelda");
    CHECK(systems::discTitle(psx).empty());

    // GameCube and Wii saves get folders of their own; Dolphin is their only core.
    const auto* gc = systems::forExtension("gcm");
    REQUIRE(gc);
    CHECK(gc->dataSubdirectory() == "gamecube");
    CHECK(gc->cores.size() == 1);
    CHECK(gc->cores.front() == "dolphin");
    CHECK_FALSE(gc->handheld());
}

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

TEST_CASE("PSP routing keeps PS1 PBP and CHD defaults and distinguishes Wii homebrew") {
    using enum systems::SystemId;
    CHECK(system("cso", {})->id == PSP);
    CHECK(system("prx", {})->id == PSP);
    CHECK(system("chd", {})->id == PSX);
    CHECK(system("cso", {})->handheld());
    CHECK(system("cso", {})->dataSubdirectory() == "psp");
    CHECK(system("cso", {})->cores.front() == "ppsspp");

    std::vector<std::uint8_t> elf(52, 0);
    putText(elf, 0,
            "\x7f"
            "ELF\x01\x01\x01");
    elf[18] = 8;
    CHECK(system("elf", elf)->id == PSP);
    CHECK(systems::sniffExtension(elf) == "prx");

    std::vector<std::uint8_t> pbp(120, 0);
    putText(pbp, 0, std::string_view("\0PBP", 4));
    put32le(pbp, 8, 40);
    put32le(pbp, 12, 120);
    putText(pbp, 40, std::string_view("\0PSF", 4));
    put32le(pbp, 48, 36); // key table relative to SFO
    put32le(pbp, 52, 48); // value table
    put32le(pbp, 56, 1);  // entry count
    put32le(pbp, 64, 3);  // CATEGORY string size
    putText(pbp, 76, "CATEGORY");
    putText(pbp, 88, "MG");
    CHECK(system("pbp", pbp)->id == PSP);
    putText(pbp, 88, "ME");
    CHECK(system("pbp", pbp)->id == PSX);
    put32le(pbp, 52, 0xFFFFFFFFu);
    CHECK(system("pbp", pbp)->id == PSX);
}

TEST_CASE("PSP ISO is identified by its system ID or ISO 9660 root, including a late extent") {
    using enum systems::SystemId;
    constexpr std::size_t pvd = 16 * 2048;
    constexpr std::size_t root = pvd + 156;
    constexpr std::uint32_t extent = 48;
    std::vector<std::uint8_t> iso((extent + 1) * 2048);
    putText(iso, pvd,
            "\x01"
            "CD001\x01");
    putText(iso, pvd + 8, "PSP GAME");
    CHECK(system("iso", iso)->id == PSP);
    putText(iso, pvd + 8, "        ");
    iso[root] = 34;
    iso[root + 25] = 2;
    put32le(iso, root + 2, extent);
    put32le(iso, root + 10, 2048);
    CHECK(system("iso", iso)->id == PSX); // a generic ISO still keeps the old default
    const auto dir = extent * 2048;
    iso[dir] = 42;
    iso[dir + 25] = 2;
    iso[dir + 32] = 8;
    putText(iso, dir + 33, "PSP_GAME");
    CHECK(system("iso", iso)->id == PSP);
    TempDir work;
    const auto path = work.path() / "PSP disc.iso";
    REQUIRE(retroz::file::writeAtomic(path, iso).empty());
    CHECK(systems::identifyFile(path, "iso").system->id == PSP);
    put32le(iso, root + 2, 0xFFFFFFFFu);
    REQUIRE(retroz::file::writeAtomic(path, iso).empty());
    CHECK(systems::identifyFile(path, "iso").system->id == PCECD);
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

TEST_CASE("PS2 boot config and Nintendo 3DS file types identify their systems") {
    using enum systems::SystemId;
    constexpr std::size_t sector = 2048;
    constexpr std::size_t record = 19 * sector;
    constexpr std::size_t boot = 58 * sector;
    constexpr std::size_t rootRecord = 16 * sector + 156;
    constexpr std::string_view config = "BOOT2 = cdrom0:\\RZTEST.ELF;1\r\nVER = 1.00\r\n";
    std::vector<std::uint8_t> iso(64 * sector);
    putText(iso, 16 * sector,
            "\x01"
            "CD001\x01");
    iso[rootRecord] = 34;
    iso[rootRecord + 25] = 2;
    put32le(iso, rootRecord + 2, 19);
    put32le(iso, rootRecord + 10, sector);
    iso[record] = 46;
    iso[record + 32] = 12;
    putText(iso, record + 33, "SYSTEM.CNF;1");
    put32le(iso, record + 2, 58);
    put32le(iso, record + 10, static_cast<std::uint32_t>(config.size()));
    putText(iso, boot, config);
    CHECK(system("iso", iso)->id == PS2);
    TempDir work;
    const auto path = work / "PS2 original homebrew.iso";
    REQUIRE(retroz::file::writeAtomic(path, iso).empty());
    CHECK(systems::identifyFile(path, "iso").system->id == PS2);
    putText(iso, boot, "BOOT  = cdrom0:\\RZTEST.ELF;1\r\nVER = 1.00\r\n");
    REQUIRE(retroz::file::writeAtomic(path, iso).empty());
    CHECK(systems::identifyFile(path, "iso").system->id != PS2);
    CHECK(systems::forExtension("3ds")->id == N3DS);
    CHECK(systems::forExtension("cci")->id == N3DS);
    CHECK(systems::forExtension("cxi")->id == N3DS);
    CHECK(systems::sniffExtension(bytes("3DSX")) == "3dsx");
}

TEST_CASE("core file names follow libretro naming per OS") {
    CHECK(systems::coreFileName("snes9x", Os::Linux) == "snes9x_libretro.so");
    CHECK(systems::coreFileName("snes9x", Os::Windows) == "snes9x_libretro.dll");
    CHECK(systems::coreFileName("snes9x", Os::MacOS) == "snes9x_libretro.dylib");
}

TEST_CASE("Sega cartridge signatures settle ambiguous names and select the right core") {
    using enum systems::SystemId;
    for (const auto ext : {"md", "gen", "smd"}) {
        REQUIRE(systems::forExtension(ext));
        CHECK(systems::forExtension(ext)->id == Genesis);
    }
    CHECK(system("sms", {})->id == MasterSystem);
    CHECK(system("gg", {})->id == GameGear);
    CHECK(system("32x", {})->id == Sega32X);
    CHECK(systems::forId(Genesis)->cores.front() == "genesis_plus_gx");
    CHECK(systems::forId(Sega32X)->cores.front() == "picodrive");
    CHECK(systems::forId(GameGear)->handheld());

    std::vector<std::uint8_t> header;
    putText(header, 0x100, "SEGA GENESIS");
    CHECK(system("bin", header)->id == Genesis);
    putText(header, 0x100, "SEGA 32X");
    CHECK(system("bin", header)->id == Sega32X);
    header.assign(0x8000, 0);
    putText(header, 0x7ff0, "TMR SEGA");
    header[0x7fff] = 0x4c;
    CHECK(system("bin", header)->id == MasterSystem);
    header[0x7fff] = 0x6c;
    CHECK(system("bin", header)->id == GameGear);
    CHECK(system("bin", {}) == nullptr);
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

TEST_CASE("melonDS DS draws on one thread on macOS") {
    const auto defaults = systems::optionDefaults("melonDS DS", Os::MacOS);
    REQUIRE(defaults.size() == 1);
    CHECK(defaults[0].key == "melonds_threaded_renderer");
    CHECK(defaults[0].value == "disabled");
    CHECK(systems::optionDefaults("melonDS DS", Os::Linux).empty());
    CHECK(systems::optionDefaults("Snes9x", Os::MacOS).empty());
}

TEST_CASE("Dolphin starts with cheat codes allowed") {
    const auto defaults = systems::optionDefaults("dolphin-emu", Os::Linux);
    REQUIRE(defaults.size() == 1);
    CHECK(defaults[0].key == "dolphin_cheats_enabled");
    CHECK(defaults[0].value == "enabled");
}

TEST_CASE("Wii U files open in Cemu, and .elf stays the Wii's") {
    for (const char* ext : {"wua", "wux", "wud", "rpx", "tmd"}) {
        CAPTURE(ext);
        REQUIRE(system(ext, {}));
        CHECK(system(ext, {})->id == systems::SystemId::WiiU);
    }
    CHECK(system("elf", {})->id != systems::SystemId::WiiU);
    CHECK(system("wua", {})->cores.front() == "cemu");
    CHECK(systems::knownCoreLicense("Cemu") == "MPLV2");
}

TEST_CASE("a Wii U game that is a folder of files goes by the folder's name") {
    CHECK(systems::gameName("/games/Splat (USA)/code/Gambit.rpx") == "Splat (USA)");
    CHECK(systems::gameName("/games/Splat (USA)/title.tmd") == "Splat (USA)");
    CHECK(systems::gameName("/games/homebrew.rpx") == "homebrew");
    CHECK(systems::gameName("code/Gambit.rpx") == "Gambit"); // no folder to name it after
    CHECK(systems::gameName("title.tmd") == "title");
    CHECK(systems::gameName("/games/Mario v1.1.sfc") == "Mario v1.1");
}

TEST_CASE("classic handheld and Atari cartridge extensions select their default cores") {
    using enum systems::SystemId;
    struct Case {
        std::string_view extension, core;
        systems::SystemId id;
        bool handheld;
    };
    for (const Case fixture :
         {Case{"ngp", "mednafen_ngp", NGP, true}, Case{"ngc", "mednafen_ngp", NGP, true},
          Case{"ws", "mednafen_wswan", WonderSwan, true},
          Case{"wsc", "mednafen_wswan", WonderSwan, true},
          Case{"vb", "mednafen_vb", VirtualBoy, true}, Case{"a26", "stella", Atari2600, false},
          Case{"a78", "prosystem", Atari7800, false}, Case{"lnx", "handy", Lynx, true}}) {
        const auto* found = system(fixture.extension, {});
        REQUIRE(found);
        CHECK(found->id == fixture.id);
        CHECK(found->cores.front() == fixture.core);
        CHECK(found->handheld() == fixture.handheld);
    }
    std::vector<std::uint8_t> header(128);
    header[0] = 1;
    putText(header, 1, "ATARI7800");
    CHECK(system("bin", header)->id == Atari7800);
    CHECK(system("rom", header)->id == Atari7800);
    header[0] = 0;
    CHECK(system("bin", header) == nullptr);
}
