#include "DiscFixture.h"
#include "TestUtil.h"
#include "emu/Content.h"
#include "systems/DiscImage.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace systems = retroz::systems;
using retroz::test::append;
using retroz::test::Bytes;
using retroz::test::ChdOptions;
using retroz::test::DiscKind;
using retroz::test::frameSectors;
using retroz::test::makeCdChd;
using retroz::test::makeChd;
using retroz::test::makeIso;
using retroz::test::TempDir;

namespace {

using systems::openChd;

// Whether the track holds exactly `iso`.
bool holds(systems::DiscTrack& track, const Bytes& iso) {
    std::array<std::uint8_t, systems::kDiscSector> sector;
    const std::size_t count = iso.size() / sector.size();
    // Backwards, so that every hunk is loaded out of order too.
    for (std::size_t i = count; i-- > 0;) {
        if (!track.read(static_cast<std::uint32_t>(i), sector) ||
            !std::ranges::equal(sector, std::span(iso).subspan(i * sector.size(), sector.size())))
            return false;
    }
    return !track.read(static_cast<std::uint32_t>(count), sector);
}

void write(const std::filesystem::path& path, std::span<const std::uint8_t> bytes) {
    REQUIRE(retroz::file::writeAtomic(path, bytes).empty());
}

std::optional<systems::CueTrack> cue(std::string_view text) {
    return systems::firstDataTrack(text);
}

} // namespace

TEST_CASE("a .chd's sectors read back, with and without compression") {
    const Bytes iso = makeIso(DiscKind::Psp);
    for (const char* codec : {"", "zlib", "lzma"}) {
        CAPTURE(codec);
        ChdOptions dvd;
        dvd.codec = codec;
        const auto track = openChd(makeChd(iso, dvd));
        REQUIRE(track);
        CHECK(holds(*track, iso));
    }
    for (const char* codec : {"", "cdzl", "cdlz"}) {
        CAPTURE(codec);
        const auto track = openChd(makeCdChd(iso, codec));
        REQUIRE(track);
        CHECK(holds(*track, iso));
    }
}

TEST_CASE("a CD .chd's data track is found after audio and a stored pregap, in every sector type") {
    const Bytes iso = makeIso(DiscKind::PlayStation, 20);
    struct Type {
        const char* name;
        std::size_t before;
    };
    for (const auto& [name, before] :
         {Type{"MODE1", 0}, Type{"MODE1_RAW", 16}, Type{"MODE2_RAW", 24}, Type{"MODE2_FORM_MIX", 8},
          Type{"MODE2_FORM1", 0}}) {
        CAPTURE(name);
        // Five frames of audio, padded to eight, then two frames of pregap.
        Bytes data(10 * 2448, 0xAA);
        append(data, frameSectors(iso, before, 2448 - 2048 - before));
        const auto track = openChd(
            makeChd(data, {"",
                           2448,
                           2 * 2448,
                           {"TRACK:1 TYPE:AUDIO SUBTYPE:NONE FRAMES:5 PREGAP:0 PGTYPE:MODE1 "
                            "PGSUB:RW POSTGAP:0",
                            std::string("TRACK:2 TYPE:") + name +
                                " SUBTYPE:NONE FRAMES:22 PREGAP:2 PGTYPE:VMODE1 PGSUB:RW "
                                "POSTGAP:0"}}));
        REQUIRE(track);
        CHECK(holds(*track, iso));
    }
    // An audio CD has no data track.
    CHECK_FALSE(
        openChd(makeChd(Bytes(8 * 2448), {"", 2448, 2448, {"TRACK:1 TYPE:AUDIO FRAMES:8"}})));
}

TEST_CASE("damaged .chd files are refused, without crashing or looping") {
    const Bytes good = makeCdChd(makeIso(DiscKind::PlayStation, 20), "cdzl");
    std::array<std::uint8_t, systems::kDiscSector> sector;
    const auto readAll = [&](Bytes chd) {
        if (const auto track = openChd(std::move(chd)))
            for (std::uint32_t i = 0; i < 24; ++i) track->read(i, sector);
    };
    for (std::size_t size = 0; size < good.size(); size += 7)
        readAll({good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)});
    for (std::size_t at = 0; at < good.size(); at += 3) {
        Bytes bad = good;
        bad[at] ^= 0xFFu;
        readAll(std::move(bad));
    }

    const auto with = [&](std::size_t at, std::uint64_t value, std::size_t bytes) {
        Bytes chd = good;
        retroz::test::putBig(chd, at, value, bytes);
        return openChd(std::move(chd)) != nullptr;
    };
    CHECK(with(12, 5, 4));
    CHECK_FALSE(with(12, 4, 4));                     // an older version
    CHECK_FALSE(with(56, 0, 4));                     // no hunk size
    CHECK_FALSE(with(56, 2448u * 40000, 4));         // a hunk of 98 MB
    CHECK_FALSE(with(60, 0, 4));                     // no unit size
    CHECK_FALSE(with(32, 0xFFFFFFFFFFFFFFFFull, 8)); // an endless disc
    CHECK_FALSE(with(104, 1, 1));                    // made from a parent .chd
    CHECK_FALSE(with(124 + 12, 200, 1));             // map fields wider than an integer

    // A list of metadata that never ends.
    Bytes loop = makeChd(Bytes(8 * 2448), {"", 2448, 2448, {"TRACK:1 TYPE:AUDIO FRAMES:8"}});
    const std::size_t entry = loop.size() - 16 - sizeof("TRACK:1 TYPE:AUDIO FRAMES:8");
    retroz::test::putBig(loop, entry + 8, entry, 8);
    CHECK_FALSE(openChd(loop));

    // A hunk that refers to itself: the second one's type is 5, its target 1.
    Bytes data(2 * 2048);
    Bytes self = makeChd(data, {"zlib", 2048, 2048, {}}); // two equal hunks: 1 refers to 0
    {
        const auto track = openChd(self);
        REQUIRE(track);
        CHECK(holds(*track, data));
    }
    // After the tree (64 bits), two types, hunk 0's length and checksum, and 19 of its 20 bits,
    // comes the target's last bit.
    const std::size_t bit = 64 + 8 + 40 + 19;
    self[124 + 16 + bit / 8] |= static_cast<std::uint8_t>(0x80u >> (bit % 8));
    Bytes entries(24);
    retroz::test::putBig(entries, 1, retroz::test::deflateRaw(Bytes(2048)).size(), 3);
    retroz::test::putBig(entries, 4, 124 + 16 + 17, 6);
    retroz::test::putBig(entries, 10, retroz::test::chdCrc(Bytes(2048)), 2);
    entries[12] = 5;
    entries[12 + 9] = 1;
    retroz::test::putBig(self, 124 + 10, retroz::test::chdCrc(entries), 2);
    const auto track = openChd(self);
    REQUIRE(track); // the map's checksum is right
    CHECK(track->read(0, sector));
    CHECK_FALSE(track->read(1, sector));
}

TEST_CASE("a cue sheet's first data track") {
    const auto plain = cue("FILE \"Game (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n"
                           "    INDEX 01 00:00:00\r\n");
    REQUIRE(plain);
    CHECK(plain->file == "Game (Track 1).bin");
    CHECK(plain->offset == 0);
    CHECK(plain->sectorBytes == 2352);
    CHECK(plain->raw);

    // Audio first, in the same file; lowercase, no quotes, and a byte order mark.
    const auto second = cue("\xEF\xBB\xBF"
                            "rem hi\nfile disc.img binary\n track 01 audio\n"
                            "  index 01 00:00:00\n track 02 mode1/2048\n  index 00 00:02:00\n"
                            "  index 01 00:04:10\n");
    REQUIRE(second);
    CHECK(second->file == "disc.img");
    CHECK(second->offset == 150u * 2352 + (2 * 75 + 10) * 2048);
    CHECK(second->sectorBytes == 2048);

    // Each track in a file of its own.
    const auto split = cue("FILE a.bin BINARY\nTRACK 01 AUDIO\nINDEX 01 00:00:00\nFILE b.bin "
                           "BINARY\nTRACK 02 MODE2/2336\nINDEX 00 00:00:00\nINDEX 01 00:02:00\n");
    REQUIRE(split);
    CHECK(split->file == "b.bin");
    CHECK(split->offset == 150u * 2336);
    CHECK(split->dataOffset == 8);

    CHECK_FALSE(cue(""));
    CHECK_FALSE(cue("FILE"));
    CHECK_FALSE(cue("TRACK 01 MODE1/2048\nINDEX 01 00:00:00")); // no file
    CHECK_FALSE(cue("FILE a.bin BINARY\nTRACK 01 MODE1/2048\nINDEX 01 0:0"));
    CHECK_FALSE(cue("FILE a.bin BINARY\nTRACK 01 AUDIO\nINDEX 01 00:00:00"));
}

TEST_CASE("a .cue's disc is read from the file beside it") {
    TempDir dir;
    const Bytes iso = makeIso(DiscKind::PlayStation, 20);
    write(dir / "Game.bin", frameSectors(iso, 24, 2352 - 24 - 2048));
    write(dir / "Game.cue", retroz::test::bytes("FILE \"Game.bin\" BINARY\nTRACK 01 MODE2/2352\n"
                                                "INDEX 01 00:00:00\n"));
    {
        const auto track = systems::openDiscTrack(dir / "Game.cue", "cue");
        REQUIRE(track);
        CHECK(holds(*track, iso));
    }
    CHECK(systems::identifyFile(dir / "Game.cue", "cue").system->id == systems::SystemId::PSX);

    std::filesystem::remove(dir / "Game.bin");
    CHECK_FALSE(systems::openDiscTrack(dir / "Game.cue", "cue"));
    // Only one system plays cue sheets, so there is nothing to ask.
    const auto missing = systems::identifyFile(dir / "Game.cue", "cue");
    CHECK(missing.system->id == systems::SystemId::PSX);
    CHECK(missing.choices.empty());
    CHECK_FALSE(systems::openDiscTrack(dir / "Game.iso", "iso"));
}

TEST_CASE("a .chd opens in the system its disc is for") {
    using enum systems::SystemId;
    TempDir dir;
    const auto check = [&](const Bytes& chd) {
        write(dir / "Game.chd", chd);
        return systems::identifyFile(dir / "Game.chd", "chd");
    };
    for (const char* codec : {"", "zlib", "lzma"}) {
        CAPTURE(codec);
        ChdOptions dvd;
        dvd.codec = codec;
        for (const auto kind : {DiscKind::Psp, DiscKind::PspByDirectory}) {
            const auto psp = check(makeChd(makeIso(kind), dvd));
            CHECK(psp.system->id == PSP);
            CHECK(psp.choices.empty());
        }
    }
    const auto psx = check(makeCdChd(makeIso(DiscKind::PlayStation), "cdlz"));
    CHECK(psx.system->id == PSX);
    CHECK(psx.choices.empty());
    // A PSP disc packed as a CD, as older guides said to.
    CHECK(check(makeCdChd(makeIso(DiscKind::PspByDirectory), "cdzl")).system->id == PSP);

    auto cd = makeIso(DiscKind::Unknown);
    constexpr std::string_view sega = "SEGADISCSYSTEM";
    std::ranges::copy(sega, cd.begin());
    cd[0x20b] = 0xa1;
    const auto segaCd = check(makeCdChd(cd, "cdzl"));
    CHECK(segaCd.system->id == SegaCD);
    CHECK(segaCd.choices.empty());
    CHECK(segaCd.cdRegion == systems::SegaCdRegion::Japan);

    // Guess PC Engine CD only for readable data. A broken CHD keeps PlayStation first.
    const auto unclaimed = check(makeCdChd(makeIso(DiscKind::Unknown), "cdzl"));
    CHECK(unclaimed.system->id == PCECD);
    REQUIRE(unclaimed.choices.size() == 7);
    CHECK(unclaimed.choices[0]->id == PCECD);
    CHECK(unclaimed.choices[1]->id == PSX);
    CHECK(unclaimed.choices[2]->id == PSP);
    CHECK(unclaimed.choices[3]->id == SegaCD);
    CHECK(unclaimed.choices[4]->id == Saturn);
    CHECK(unclaimed.choices[5]->id == Dreamcast);
    CHECK(unclaimed.choices[6]->id == PS2);
    const auto broken = check(Bytes(1000));
    CHECK(broken.system->id == PSX);
    REQUIRE(broken.choices.size() == 7);
    CHECK(broken.choices.back()->id == PCECD);
}

TEST_CASE("an unrecognized .iso, or a playlist of them, offers the systems that could play it") {
    TempDir dir;
    write(dir / "Disc.iso", makeIso(DiscKind::Unknown));
    write(dir / "Disc.m3u", retroz::test::bytes("Disc.iso\n"));
    retroz::emu::ContentSelection selection;
    REQUIRE(retroz::emu::detectContent(dir / "Disc.iso", selection).empty());
    CHECK(selection.system->id == systems::SystemId::PCECD);
    CHECK(selection.choices.size() == 7);
    REQUIRE(retroz::emu::detectContent(dir / "Disc.m3u", selection).empty());
    CHECK(selection.system->id == systems::SystemId::PSX);
    CHECK(selection.choices.size() == 5); // PSP and the bundled Beetle PCE don't take playlists
    write(dir / "Disc.iso", makeIso(DiscKind::PlayStation));
    REQUIRE(retroz::emu::detectContent(dir / "Disc.m3u", selection).empty());
    CHECK(selection.choices.empty());
    CHECK(selection.system->id == systems::SystemId::PSX);

    // The CHD chooser lists the systems that can also open playlists.
    write(dir / "Disc.chd", Bytes(1000));
    write(dir / "Chd.m3u", retroz::test::bytes("Disc.chd\n"));
    REQUIRE(retroz::emu::detectContent(dir / "Chd.m3u", selection).empty());
    CHECK(selection.system->id == systems::SystemId::PSX);
    REQUIRE(selection.choices.size() == 5);
    CHECK(selection.choices[1]->id == systems::SystemId::SegaCD);
}

TEST_CASE("an unclaimed cue offers PC Engine CD before PlayStation and Sega CD") {
    using enum systems::SystemId;
    TempDir dir;
    write(dir / "Disc.bin", makeIso(DiscKind::Unknown));
    write(dir / "Disc.cue", retroz::test::bytes("FILE \"Disc.bin\" BINARY\n"
                                                "TRACK 01 MODE1/2048\nINDEX 01 00:00:00\n"));
    retroz::emu::ContentSelection selection;
    REQUIRE(retroz::emu::detectContent(dir / "Disc.cue", selection).empty());
    REQUIRE(selection.system);
    CHECK(selection.system->id == PCECD);
    REQUIRE(selection.choices.size() == 6);
    CHECK(selection.choices[0]->id == PCECD);
    CHECK(selection.choices[1]->id == PSX);
    CHECK(selection.choices[2]->id == SegaCD);
    CHECK(selection.choices[3]->id == Saturn);
    CHECK(selection.choices[4]->id == Dreamcast);
    CHECK(selection.choices[5]->id == PS2);
}

TEST_CASE("Saturn and Dreamcast discs are recognized by their first user sector") {
    using enum systems::SystemId;
    TempDir dir;
    for (const auto& [signature, system] : {
             std::pair{"SEGA SEGASATURN", Saturn}, std::pair{"SEGA SEGAKATANA", Dreamcast}}) {
        auto iso = makeIso(DiscKind::Unknown);
        std::ranges::copy(std::string_view(signature), iso.begin());
        const auto disc = dir / "sega.chd";
        write(disc, makeCdChd(iso, "cdzl"));
        const auto identified = systems::identifyFile(disc, "chd");
        REQUIRE(identified.system);
        CHECK(identified.system->id == system);
        CHECK(identified.choices.empty());
        write(dir / "sega.m3u", retroz::test::bytes("sega.chd\n"));
        retroz::emu::ContentSelection selection;
        REQUIRE(retroz::emu::detectContent(dir / "sega.m3u", selection).empty());
        REQUIRE(selection.system);
        CHECK(selection.system->id == system);
        CHECK(selection.choices.empty());
    }
}

TEST_CASE("Dreamcast GD-ROM CHDs use the high-density boot track") {
    auto highDensity = makeIso(DiscKind::Unknown);
    std::ranges::copy(std::string_view("SEGA SEGAKATANA"), highDensity.begin());
    Bytes disc(8 * 2448); // the low-density data track and an audio track, padded to four frames
    append(disc, frameSectors(highDensity, 24, 2448 - 24 - 2048));
    ChdOptions options;
    options.codec = "cdzl";
    options.unit = 2448;
    options.hunk = 4 * 2448;
    options.trackTag = "CHGD";
    options.tracks = {"TRACK:1 TYPE:MODE2_RAW FRAMES:1", "TRACK:2 TYPE:AUDIO FRAMES:1",
                      "TRACK:3 TYPE:MODE2_RAW FRAMES:" + std::to_string(highDensity.size() / 2048)};
    const auto identified = systems::identifyChd(makeChd(std::move(disc), options));
    REQUIRE(identified.system);
    CHECK(identified.system->id == systems::SystemId::Dreamcast);
    CHECK(identified.choices.empty());
}
