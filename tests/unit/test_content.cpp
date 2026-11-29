#include "TestUtil.h"
#include "emu/Content.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>
#include <miniz.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace emu = retroz::emu;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

std::vector<std::uint8_t> makeZip(const std::vector<std::pair<std::string, std::string>>& files) {
    mz_zip_archive zip{};
    mz_zip_zero_struct(&zip);
    REQUIRE(mz_zip_writer_init_heap(&zip, 0, 0));
    for (const auto& [name, contents] : files) {
        REQUIRE(mz_zip_writer_add_mem(&zip, name.c_str(), contents.data(), contents.size(),
                                      MZ_DEFAULT_COMPRESSION));
    }
    void* buffer = nullptr;
    std::size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size));
    const auto* begin = static_cast<const std::uint8_t*>(buffer);
    std::vector<std::uint8_t> out(begin, begin + size);
    mz_free(buffer);
    mz_zip_writer_end(&zip);
    return out;
}

auto acceptsSfc = [](std::string_view ext) { return ext == "sfc" || ext == "smc"; };

} // namespace

TEST_CASE("splitExtensions lowercases and skips empties") {
    CHECK(emu::splitExtensions("sfc|SMC||bs") == std::vector<std::string>{"sfc", "smc", "bs"});
    CHECK(emu::splitExtensions("").empty());
}

TEST_CASE("listZip and extractZip round-trip") {
    const auto zip = makeZip({{"readme.txt", "hi"}, {"roms/Game.SFC", "ROMDATA"}});
    const auto names = emu::listZip(zip);
    REQUIRE(names);
    CHECK(*names == std::vector<std::string>{"readme.txt", "roms/Game.SFC"});
    CHECK(*emu::extractZip(zip, "roms/Game.SFC") == bytes("ROMDATA"));
    CHECK_FALSE(emu::extractZip(zip, "nope"));
    CHECK_FALSE(emu::listZip(bytes("definitely not a zip")));
}

TEST_CASE("plain files are read into memory") {
    TempDir dir;
    const auto rom = dir / "game.sfc";
    REQUIRE(retroz::file::writeAtomic(rom, bytes("ROM")).empty());

    emu::Content c;
    REQUIRE(emu::openContent(rom, acceptsSfc, false, dir.path(), c).empty());
    CHECK(c.data == bytes("ROM"));
    CHECK(c.corePath == rom);
    CHECK(c.extension == "sfc");
    CHECK_FALSE(c.fromArchive());
}

TEST_CASE("need_fullpath cores get the path only") {
    TempDir dir;
    const auto rom = dir / "game.sfc";
    REQUIRE(retroz::file::writeAtomic(rom, bytes("ROM")).empty());

    emu::Content c;
    REQUIRE(emu::openContent(rom, acceptsSfc, true, dir.path(), c).empty());
    CHECK(c.data.empty());
    CHECK(c.corePath == rom);
}

TEST_CASE("wrong extensions and missing files are rejected") {
    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "game.nes", bytes("x")).empty());
    emu::Content c;
    CHECK(emu::openContent(dir / "game.nes", acceptsSfc, false, dir.path(), c).find(".nes") !=
          std::string::npos);
    CHECK_FALSE(emu::openContent(dir / "missing.sfc", acceptsSfc, false, dir.path(), c).empty());
}

TEST_CASE("zips: first playable entry is loaded into memory") {
    TempDir dir;
    const auto zipPath = dir / "Game (USA).zip";
    REQUIRE(retroz::file::writeAtomic(zipPath, makeZip({{"info.txt", "x"}, {"Game.smc", "SNES"}}))
                .empty());

    emu::Content c;
    REQUIRE(emu::openContent(zipPath, acceptsSfc, false, dir.path(), c).empty());
    CHECK(c.fromArchive());
    CHECK(c.entryName == "Game.smc");
    CHECK(c.extension == "smc");
    CHECK(c.data == bytes("SNES"));
    CHECK(retroz::platform::pathToUtf8(c.corePath).ends_with(".zip#Game.smc"));
}

TEST_CASE("zips: need_fullpath extracts to the temp dir and release deletes it") {
    TempDir dir;
    const auto zipPath = dir / "pack.zip";
    REQUIRE(retroz::file::writeAtomic(zipPath, makeZip({{"sub/Game.sfc", "SNES"}})).empty());

    emu::Content c;
    REQUIRE(emu::openContent(zipPath, acceptsSfc, true, dir / "tmp", c).empty());
    CHECK(c.tempFile);
    CHECK(c.corePath == dir / "tmp" / "Game.sfc");
    CHECK(*retroz::file::readAll(c.corePath) == bytes("SNES"));

    emu::releaseContent(c);
    CHECK_FALSE(std::filesystem::exists(dir / "tmp" / "Game.sfc"));
}

TEST_CASE("zips without a playable file are rejected") {
    TempDir dir;
    const auto zipPath = dir / "docs.zip";
    REQUIRE(retroz::file::writeAtomic(zipPath, makeZip({{"manual.pdf", "x"}})).empty());
    emu::Content c;
    CHECK_FALSE(emu::openContent(zipPath, acceptsSfc, false, dir.path(), c).empty());
}

TEST_CASE("cores that accept zips get the zip itself") {
    TempDir dir;
    const auto zipPath = dir / "arcade.zip";
    REQUIRE(retroz::file::writeAtomic(zipPath, makeZip({{"a.bin", "x"}})).empty());
    emu::Content c;
    REQUIRE(emu::openContent(
                zipPath, [](std::string_view e) { return e == "zip"; }, false, dir.path(), c)
                .empty());
    CHECK_FALSE(c.fromArchive());
    CHECK(c.extension == "zip");
}
