// BIOS manifest and checks (M7), and the MD5 they use.
#include "TestUtil.h"
#include "platform/Platform.h"
#include "systems/Bios.h"
#include "util/File.h"
#include "util/Md5.h"

#include <doctest.h>

#include <string>

namespace sys = retroz::systems;
using retroz::test::bytes;
using retroz::test::TempDir;

TEST_CASE("MD5 matches RFC 1321's test suite") {
    CHECK(retroz::md5Hex(bytes("")) == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK(retroz::md5Hex(bytes("abc")) == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(retroz::md5Hex(bytes("message digest")) == "f96b697d7cb7938d525a2f31aaf161d0");
    CHECK(retroz::md5Hex(bytes("12345678901234567890123456789012345678901234567890123456789012345"
                               "678901234567890")) == "57edf4a22be3c955ac49da2e2107b67a");
    // 56 bytes: the length no longer fits the first padding block.
    CHECK(retroz::md5Hex(bytes(std::string(56, 'a'))) == "3b0c8ac703f828b04c6c197006d17218");
}

TEST_CASE("BIOS files in folders are found whatever the case of each folder") {
    TempDir dir;
    std::filesystem::create_directories(dir / "Dolphin-Emu/SYS/gc/USA");
    REQUIRE(
        retroz::file::writeAtomic(dir / "Dolphin-Emu/SYS/gc/USA/IPL.BIN", bytes("ipl")).empty());
    const auto found = sys::findBiosFile(dir.path(), "dolphin-emu/sys/gc/usa/ipl.bin");
    REQUIRE_FALSE(found.empty());
    CHECK(std::filesystem::equivalent(found, dir / "Dolphin-Emu/SYS/gc/USA/IPL.BIN"));
    CHECK(sys::findBiosFile(dir.path(), "dolphin-emu/sys/gc/eur/ipl.bin").empty());
    // The GameCube's IPLs are optional: Dolphin boots games without them.
    CHECK(sys::hasRequiredBios(dir.path(), retroz::systems::SystemId::GameCube));
}

TEST_CASE("PSX needs one of its BIOS files; the check ignores case and reports bad dumps") {
    TempDir dir;
    CHECK_FALSE(sys::hasRequiredBios(dir.path(), sys::SystemId::PSX));
    CHECK(sys::hasRequiredBios(dir.path(), sys::SystemId::SNES)); // needs none
    CHECK(sys::hasRequiredBios(dir.path(), sys::SystemId::GBA));  // its BIOS is optional
    const auto message = sys::missingBiosMessage(dir.path(), sys::SystemId::PSX);
    CHECK(message.find("SCPH5501.BIN (USA)") != std::string::npos);
    CHECK(message.find(dir.path().string()) != std::string::npos);

    REQUIRE(retroz::file::writeAtomic(dir / "SCPH5501.BIN", bytes("not a bios")).empty());
    CHECK(sys::hasRequiredBios(dir.path(), sys::SystemId::PSX));
    const auto& usa = sys::biosManifest()[1];
    REQUIRE(usa.file == "scph5501.bin");
    // The same file, whichever spelling a case-insensitive file system (macOS, Windows) gives.
    CHECK(
        std::filesystem::equivalent(sys::findBiosFile(dir.path(), usa.file), dir / "SCPH5501.BIN"));
    CHECK(sys::checkBios(dir.path(), usa) == sys::BiosStatus::BadHash);
    CHECK(sys::checkBios(dir.path(), sys::biosManifest()[0]) == sys::BiosStatus::Missing);
    CHECK(sys::biosStatusName(sys::BiosStatus::BadHash) == "BAD DUMP");
}

TEST_CASE("Sega CD asks for the BIOS that matches the disc region") {
    TempDir dir;
    const auto cd = sys::SystemId::SegaCD;
    const auto us = sys::SegaCdRegion::USA;
    const auto jp = sys::SegaCdRegion::Japan;
    REQUIRE(retroz::file::writeAtomic(dir / "bios_CD_U.bin", bytes("test")).empty());
    CHECK(sys::hasRequiredBios(dir.path(), cd, us));
    CHECK_FALSE(sys::hasRequiredBios(dir.path(), cd, jp));
    CHECK(sys::missingBiosMessage(dir.path(), cd, jp) ==
          "Put bios_CD_J.bin (JAPAN) in " + retroz::platform::pathToUtf8(dir.path()));
}

TEST_CASE("PC Engine CDs need a System Card and HuCards start without one") {
    TempDir dir;
    const auto cd = sys::SystemId::PCECD;
    CHECK(sys::hasRequiredBios(dir.path(), sys::SystemId::PCE));
    CHECK_FALSE(sys::hasRequiredBios(dir.path(), cd));
    CHECK(sys::missingBiosMessage(dir.path(), cd) ==
          "Put syscard3.pce (CD) in " + retroz::platform::pathToUtf8(dir.path()));
    REQUIRE(retroz::file::writeAtomic(dir / "syscard3.pce", bytes("test")).empty());
    CHECK(sys::hasRequiredBios(dir.path(), cd));
}

TEST_CASE("a Wii U disc image needs a key beside it or in Cemu's keys.txt") {
    TempDir dir;
    const auto image = dir / "Game.wux";
    const auto keys = dir / "Cemu/keys.txt";
    std::filesystem::create_directories(dir / "Cemu");
    CHECK_FALSE(sys::hasWiiUDiscKey(dir.path(), image));
    const auto write = [](const std::filesystem::path& path, std::string_view text) {
        REQUIRE(retroz::file::writeAtomic(path, bytes(std::string(text))).empty());
    };
    // What Cemu writes when there is no file: the example is no key.
    write(keys, "# 1 key per line\r\n541b9889519b27d363cd21604b97c67a # example key\r\n");
    CHECK_FALSE(sys::hasWiiUDiscKey(dir.path(), image));
    write(keys, "# 1 key per line\r\n00112233445566778899aabbccddeeff0 # too long\r\n");
    CHECK_FALSE(sys::hasWiiUDiscKey(dir.path(), image));
    write(keys, "# 1 key per line\r\n00112233445566778899AABBCCDDEEFF # Game\r\n");
    CHECK(sys::hasWiiUDiscKey(dir.path(), image));

    std::filesystem::remove(keys);
    CHECK(sys::hasRequiredBios(dir.path(), sys::SystemId::WiiU)); // other games need none

    write(dir / "Game.key", "0123456789abcdef");
    CHECK(sys::hasWiiUDiscKey(dir.path(), image));
}

TEST_CASE("Atari 7800 and Lynx firmware is optional and checked if installed") {
    using enum sys::SystemId;
    TempDir dir;
    CHECK(sys::hasRequiredBios(dir.path(), Atari7800));
    CHECK(sys::hasRequiredBios(dir.path(), Lynx));
    unsigned count = 0;
    for (const auto& bios : sys::biosManifest()) {
        if (bios.system != Atari7800 && bios.system != Lynx) continue;
        ++count;
        CAPTURE(bios.file);
        CHECK_FALSE(bios.required);
        CHECK(sys::checkBios(dir.path(), bios) == sys::BiosStatus::Missing);
        REQUIRE(retroz::file::writeAtomic(dir / bios.file, bytes("test")).empty());
        CHECK(sys::checkBios(dir.path(), bios) == sys::BiosStatus::BadHash);
    }
    CHECK(count == 3);
}
