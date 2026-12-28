#include "DiscFixture.h"
#include "TestUtil.h"
#include "emu/Content.h"
#include "emu/Session.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <doctest.h>
#include <miniz.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <format>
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

TEST_CASE("Sega signatures route ZIP members, including generic BIN files") {
    using enum retroz::systems::SystemId;
    TempDir tmp;
    std::string genesis(0x200, '\0');
    genesis.replace(0x100, 4, "SEGA");
    std::string master(0x8000, '\0');
    master.replace(0x7ff0, 8, "TMR SEGA");
    master[0x7fff] = 0x4c;
    auto gear = master;
    gear[0x7fff] = 0x6c;
    std::string cd(0x800, '\0');
    cd.replace(16, 14, "SEGADISCSYSTEM");
    cd[16 + 0x20b] = '\x64';

    struct Case {
        retroz::systems::SystemId system;
        std::string name, contents, extension;
    };
    for (const auto& fixture :
         {Case{Genesis, "game.bin", genesis, "bin"}, Case{MasterSystem, "game.bin", master, "sms"},
          Case{GameGear, "game.bin", gear, "gg"}, Case{SegaCD, "game.bin", cd, "bin"},
          Case{Sega32X, "game.32x", genesis, "32x"}}) {
        const auto zip = tmp / "collection.zip";
        REQUIRE(retroz::file::writeAtomic(
                    zip, makeZip({{"README.md", "# Notes"}, {fixture.name, fixture.contents}}))
                    .empty());
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(zip, selection).empty());
        REQUIRE(selection.system);
        CHECK(selection.system->id == fixture.system);
        CHECK(selection.extension == fixture.extension);
        if (fixture.system == SegaCD)
            CHECK(selection.cdRegion == retroz::systems::SegaCdRegion::Europe);

        emu::Content opened;
        REQUIRE(emu::openContent(
                    zip, [&](std::string_view ext) { return ext == fixture.extension; }, false,
                    tmp.path(), opened, &selection)
                    .empty());
        CHECK(opened.data == bytes(fixture.contents));
    }

    // A .chd in the archive still has to be opened as a disc to identify the system.
    auto iso = retroz::test::makeIso(retroz::test::DiscKind::Unknown);
    std::ranges::copy(std::string_view("SEGADISCSYSTEM"), iso.begin());
    const auto chd = retroz::test::makeCdChd(iso, "cdzl");
    const auto zip = tmp / "disc.zip";
    REQUIRE(
        retroz::file::writeAtomic(zip, makeZip({{"game.chd", {chd.begin(), chd.end()}}})).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(zip, selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == SegaCD);
    CHECK(selection.cdRegion == retroz::systems::SegaCdRegion::USA);
}

TEST_CASE("a PSP disc opens in place and a ZIP asks the player to extract it") {
    TempDir dir;
    const auto game = dir.path() / "PSP.CSO";
    const auto zip = dir.path() / "PSP.zip";
    REQUIRE(retroz::file::writeAtomic(game, bytes("CISO")).empty());
    REQUIRE(retroz::file::writeAtomic(zip, makeZip({{"PSP.CSO", "CISO"}})).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(game, selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == retroz::systems::SystemId::PSP);
    emu::Content content;
    CHECK(emu::openContent(
              game, [](std::string_view ext) { return ext == "cso"; }, true, dir.path(), content,
              &selection)
              .empty());
    CHECK(content.corePath == game);
    CHECK(content.data.empty());
    CHECK(emu::detectContent(zip, selection).find("unzip it first") != std::string::npos);
}

TEST_CASE("PC Engine CD retains the chooser for an unclaimed CHD in an archive") {
    using enum retroz::systems::SystemId;
    TempDir dir;
    const auto iso = retroz::test::makeIso(retroz::test::DiscKind::Unknown);
    const auto chd = retroz::test::makeCdChd(iso, "cdzl");
    const auto zip = dir / "disc.zip";
    REQUIRE(
        retroz::file::writeAtomic(zip, makeZip({{"game.chd", {chd.begin(), chd.end()}}})).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(zip, selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == PCECD);
    REQUIRE(selection.choices.size() == 7);
    CHECK(selection.choices.front()->id == PCECD);
}

TEST_CASE("an arcade romset is passed to the core whole, after checking for console games") {
    using enum retroz::systems::SystemId;
    TempDir dir;
    const auto zip = dir / "RETROZ-ARCADE-FIXTURE.zip";
    REQUIRE(retroz::file::writeAtomic(zip, makeZip({{"chip.bin", "test fixture"}})).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(zip, selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == Arcade);
    CHECK(selection.extension == "zip");
    CHECK_FALSE(selection.archive);
    emu::Content content;
    REQUIRE(emu::openContent(zip, [](std::string_view ext) { return ext == "zip"; }, true,
                             dir.path(), content, &selection, true).empty());
    CHECK(content.corePath == zip);
    CHECK(content.data.empty());

    const auto unknown = dir / "not-a-driver.zip";
    REQUIRE(retroz::file::writeAtomic(unknown, makeZip({{"chip.bin", "test fixture"}})).empty());
    CHECK_FALSE(emu::detectContent(unknown, selection).empty());

    REQUIRE(retroz::file::writeAtomic(zip, makeZip({{"cartridge.sfc", "test fixture"}})).empty());
    REQUIRE(emu::detectContent(zip, selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == SNES);
}

TEST_CASE("bundled cores: FBNeo names a missing parent and BIOS archive") {
    const char* cores = SDL_getenv("RETROZ_CORES_DIR");
    if (!cores) return;
    TempDir dir;
    emu::Session session{{dir / "saves", dir / "system", dir / "temp"}};
    const auto* arcade = retroz::systems::forId(retroz::systems::SystemId::Arcade);
    emu::ContentSelection selection;
    selection.system = arcade;
    selection.extension = "zip";
    const auto core = std::filesystem::path(cores) / retroz::systems::coreFileName(
                                                        "fbneo", retroz::platform::currentOs());
    for (const auto& [name, missing] : {std::pair{"pacman.zip", "puckman.zip"},
                                        std::pair{"mslug.zip", "neogeo.zip"}}) {
        const auto archive = dir / name;
        REQUIRE(retroz::file::writeAtomic(archive, makeZip({{"fixture.bin", "original fixture"}}))
                    .empty());
        const auto error = session.load(core, archive, &selection);
        CHECK_MESSAGE(error.find(missing) != std::string::npos, error);
        CHECK_FALSE(session.loaded());
    }
}

TEST_CASE("a bare PC Engine CD ISO gets a cue with the track's sector format") {
    TempDir dir;
    const auto rom = dir / "disc with spaces.iso";
    emu::Content opened;
    for (const std::uint8_t mode : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<std::uint8_t> raw(2352 * 20);
        std::fill_n(raw.begin() + 1, 10, std::uint8_t{0xFF});
        raw[15] = mode;
        REQUIRE(retroz::file::writeAtomic(rom, raw).empty());
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(rom, selection).empty());
        REQUIRE(emu::openContent(
                    rom, [](std::string_view ext) { return ext == "cue"; }, true, dir.path(),
                    opened, &selection)
                    .empty());
        REQUIRE(opened.extension == "cue");
        const auto cue = retroz::file::readAll(opened.corePath);
        REQUIRE(cue);
        const std::string text(cue->begin(), cue->end());
        CHECK(text.find(std::format("MODE{}/2352", mode)) != std::string::npos);
        CHECK(text.find("disc with spaces.iso\"") != std::string::npos);
    }
    emu::releaseContent(opened);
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

TEST_CASE("GameCube and Wii: playlists follow their discs; zipped discs are refused") {
    TempDir dir;
    // A GameCube disc header (the magic word at 0x1C) and a playlist listing it.
    std::vector<std::uint8_t> disc(0x400, 0);
    disc[0x1C] = 0xC2;
    disc[0x1D] = 0x33;
    disc[0x1E] = 0x9F;
    disc[0x1F] = 0x3D;
    REQUIRE(retroz::file::writeAtomic(dir / "Game (Disc 1).iso", disc).empty());
    REQUIRE(
        retroz::file::writeAtomic(dir / "Game.m3u", bytes("# two discs\r\nGame (Disc 1).iso\r\n"))
            .empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(dir / "Game.m3u", selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == retroz::systems::SystemId::GameCube);
    CHECK(selection.extension == "m3u");
    // The disc itself keeps its .iso extension (never copied or renamed).
    REQUIRE(emu::detectContent(dir / "Game (Disc 1).iso", selection).empty());
    CHECK(selection.system->id == retroz::systems::SystemId::GameCube);
    CHECK(selection.extension == "iso");
    // A PlayStation playlist stays one.
    REQUIRE(retroz::file::writeAtomic(dir / "Track.cue", bytes("FILE")).empty());
    REQUIRE(retroz::file::writeAtomic(dir / "PS.m3u", bytes("Track.cue\n")).empty());
    REQUIRE(emu::detectContent(dir / "PS.m3u", selection).empty());
    CHECK(selection.system->id == retroz::systems::SystemId::PSX);
    // A disc in a zip would have to be unzipped into memory.
    const auto zip = makeZip({{"Game.rvz", "RVZ"}});
    REQUIRE(retroz::file::writeAtomic(dir / "Game.zip", zip).empty());
    CHECK(emu::detectContent(dir / "Game.zip", selection).find("unzip it first") !=
          std::string::npos);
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
    const auto disc = retroz::test::makeIso(retroz::test::DiscKind::PlayStation);
    REQUIRE(retroz::file::writeAtomic(dir / "Lone.bin", disc).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(dir / "Lone.bin", selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == retroz::systems::SystemId::PSX);
    CHECK(selection.extension == "bin");
    emu::Content inPlace;
    REQUIRE(emu::openContent(
                dir / "Lone.bin", [](std::string_view ext) { return ext == "bin" || ext == "iso"; },
                true, dir / "tmp", inPlace, &selection)
                .empty());
    CHECK(inPlace.corePath == dir / "Lone.bin");
    emu::Content content;
    const auto accepts = [](std::string_view ext) { return ext == "cue" || ext == "chd"; };
    REQUIRE(emu::openContent(dir / "Lone.bin", accepts, true, dir / "tmp", content, &selection)
                .empty());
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

TEST_CASE("a Wii U game opens in place, and a ZIP of one asks the player to extract it") {
    TempDir dir;
    const auto game = dir.path() / "Game.wua";
    const auto zip = dir.path() / "Game.zip";
    REQUIRE(retroz::file::writeAtomic(game, bytes("WUA")).empty());
    REQUIRE(retroz::file::writeAtomic(zip, makeZip({{"Game.wua", "WUA"}})).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(game, selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == retroz::systems::SystemId::WiiU);
    CHECK(emu::detectContent(zip, selection).find("unzip it first") != std::string::npos);
}

TEST_CASE("classic handheld and Atari cartridges are identified in archives") {
    using enum retroz::systems::SystemId;
    TempDir tmp;
    std::string a78(128, '\0');
    a78[0] = '\1';
    a78.replace(1, 9, "ATARI7800");
    const auto zip = tmp / "classic.zip";
    for (const auto& [name, expected] : {std::pair{"game.ngc", NGP},
                                         {"game.wsc", WonderSwan},
                                         {"game.vb", VirtualBoy},
                                         {"game.a26", Atari2600},
                                         {"game.bin", Atari7800},
                                         {"game.lnx", Lynx}}) {
        CAPTURE(name);
        REQUIRE(
            retroz::file::writeAtomic(
                zip, makeZip({{name, name == std::string_view("game.bin") ? a78 : "cartridge"}}))
                .empty());
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(zip, selection).empty());
        REQUIRE(selection.system);
        CHECK(selection.system->id == expected);
    }
}
