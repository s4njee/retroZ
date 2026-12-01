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
                                      MZ_DEFAULT_LEVEL));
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
    REQUIRE_FALSE(c.tempDirectory.empty());
    CHECK(c.tempDirectory.parent_path() == dir / "tmp");
    CHECK(c.corePath == c.tempDirectory / "Game.sfc");
    CHECK(*retroz::file::readAll(c.corePath) == bytes("SNES"));

    const auto extracted = c.tempDirectory;
    emu::releaseContent(c);
    CHECK_FALSE(std::filesystem::exists(extracted));
}

TEST_CASE("detection and loading use the same archive member even when a later one matches") {
    TempDir dir;
    const auto zip = dir / "mixed.zip";
    REQUIRE(retroz::file::writeAtomic(zip, makeZip({{"manual.txt", "no"},
                                                    {"SNES.bin", "not a ROM"},
                                                    {"nested/NES.bin", "NES\x1A"},
                                                    {"later.nes", "unselected"},
                                                    {"another.gba", "GBA"}}))
                .empty());
    emu::ContentSelection detected;
    REQUIRE(emu::detectContent(zip, detected).empty());
    REQUIRE(detected.system);
    CHECK(detected.system->id == retroz::systems::SystemId::NES);
    emu::Content c;
    const auto accepts = [](std::string_view ext) { return ext == "nes" || ext == "zip"; };
    REQUIRE(emu::openContent(zip, accepts, false, dir.path(), c, &detected).empty());
    CHECK(c.entryName == "nested/NES.bin");
    CHECK(c.data == bytes("NES\x1A"));
    CHECK(retroz::platform::pathToUtf8(c.corePath).ends_with(".zip#nested/NES.nes"));

    REQUIRE(emu::openContent(zip, accepts, true, dir.path(), c, &detected).empty());
    CHECK(c.corePath.filename() == "NES.nes");
    emu::Content second;
    REQUIRE(emu::openContent(zip, accepts, true, dir.path(), second, &detected).empty());
    CHECK(second.corePath != c.corePath);
    emu::releaseContent(c);
    CHECK(std::filesystem::exists(second.corePath));
    emu::releaseContent(second);
}

TEST_CASE("ambiguous and alternate extensions get a core-compatible filename") {
    TempDir dir;
    const auto rom = dir / "game.bin";
    REQUIRE(retroz::file::writeAtomic(rom, bytes("NES\x1A")).empty());
    emu::ContentSelection detected;
    REQUIRE(emu::detectContent(rom, detected).empty());
    emu::Content c;
    REQUIRE(
        emu::openContent(
            rom, [](std::string_view ext) { return ext == "nes"; }, true, dir.path(), c, &detected)
            .empty());
    CHECK(c.corePath.filename() == "game.nes");
    CHECK(c.sourcePath == rom);
    CHECK(*retroz::file::readAll(c.corePath) == bytes("NES\x1A"));
    emu::releaseContent(c);
    CHECK(std::filesystem::exists(rom));

    const auto cgb = dir / "game.cgb";
    REQUIRE(retroz::file::writeAtomic(cgb, bytes("GBC")).empty());
    REQUIRE(emu::detectContent(cgb, detected).empty());
    REQUIRE(
        emu::openContent(
            cgb, [](std::string_view ext) { return ext == "gbc"; }, false, dir.path(), c, &detected)
            .empty());
    CHECK(c.corePath.filename() == "game.gbc");
    CHECK(c.data == bytes("GBC"));

    REQUIRE(retroz::file::writeAtomic(rom, bytes("unknown")).empty());
    CHECK(emu::detectContent(rom, detected) == emu::kUnsupportedFile);
    CHECK_FALSE(detected.system);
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

TEST_CASE("a disc's .bin opens through the .cue beside it, or a cue sheet made for it") {
    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "Game (Track 1).bin", bytes("track")).empty());
    CHECK(emu::preferCueSheet(dir / "Game (Track 1).bin") == dir / "Game (Track 1).bin");
    REQUIRE(retroz::file::writeAtomic(dir / "Game (Track 1).cue", bytes("cue")).empty());
    CHECK(emu::preferCueSheet(dir / "Game (Track 1).bin") == dir / "Game (Track 1).cue");
    CHECK(emu::preferCueSheet(dir / "Game.sfc") == dir / "Game.sfc");

    // A core that takes only cue sheets gets one pointing at the image.
    REQUIRE(retroz::file::writeAtomic(dir / "Lone.bin", bytes("disc")).empty());
    emu::Content content;
    const auto accepts = [](std::string_view ext) { return ext == "cue" || ext == "chd"; };
    REQUIRE(emu::openContent(dir / "Lone.bin", accepts, true, dir / "tmp", content).empty());
    CHECK(content.extension == "cue");
    CHECK(content.corePath.filename() == "Lone.cue");
    const auto sheet = retroz::file::readAll(content.corePath);
    REQUIRE(sheet);
    const std::string text(sheet->begin(), sheet->end());
    CHECK(text.find("BINARY") != std::string::npos);
    CHECK(text.find("MODE2/2352") != std::string::npos);
    CHECK(text.find("Lone.bin") != std::string::npos);
    emu::releaseContent(content);
    CHECK_FALSE(std::filesystem::exists(content.corePath));
}
