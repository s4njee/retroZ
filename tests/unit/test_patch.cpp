// Soft-patching (Q2): IPS, UPS and BPS, and applying them when a game loads.
//
// The patches here are built byte by byte from the formats' specifications (IPS; byuu's UPS
// and BPS documents), not by retroZ's own code, so the tests check retroZ against the formats.
#include "TestUtil.h"
#include "emu/Content.h"
#include "emu/Patch.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>
#include <miniz.h>

#include <algorithm>
#include <random>
#include <string>
#include <vector>

namespace emu = retroz::emu;
using emu::PatchStatus;
using retroz::test::bytes;
using retroz::test::TempDir;
using Bytes = std::vector<std::uint8_t>;

namespace {

void append(Bytes& out, std::string_view s) { out.insert(out.end(), s.begin(), s.end()); }
void append(Bytes& out, const Bytes& b) { out.insert(out.end(), b.begin(), b.end()); }

std::uint32_t crc(const Bytes& b) {
    return static_cast<std::uint32_t>(mz_crc32(MZ_CRC32_INIT, b.data(), b.size()));
}

void le32(Bytes& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

// beat's number encoding, as in the UPS and BPS documents.
void number(Bytes& out, std::uint64_t data) {
    for (;;) {
        const auto x = static_cast<std::uint8_t>(data & 0x7F);
        data >>= 7;
        if (data == 0) {
            out.push_back(static_cast<std::uint8_t>(0x80 | x));
            return;
        }
        out.push_back(x);
        --data;
    }
}

// The footer: source CRC, target CRC, then the CRC of the patch so far.
void finish(Bytes& patch, const Bytes& source, const Bytes& target) {
    le32(patch, crc(source));
    le32(patch, crc(target));
    le32(patch, crc(patch));
}

// A UPS patch: XOR runs between `source` and `target` (bytes past either end count as 0).
Bytes makeUps(const Bytes& source, const Bytes& target) {
    Bytes p;
    append(p, "UPS1");
    number(p, source.size());
    number(p, target.size());
    const std::size_t size = std::max(source.size(), target.size());
    const auto at = [](const Bytes& b, std::size_t i) -> std::uint8_t {
        return i < b.size() ? b[i] : 0;
    };
    std::size_t last = 0;
    for (std::size_t i = 0; i < size;) {
        if ((at(source, i) ^ at(target, i)) == 0) {
            ++i;
            continue;
        }
        number(p, i - last);
        while (i < size && (at(source, i) ^ at(target, i)) != 0) {
            p.push_back(static_cast<std::uint8_t>(at(source, i) ^ at(target, i)));
            ++i;
        }
        p.push_back(0); // ends the run, and covers one more (unchanged) byte
        last = ++i;
    }
    finish(p, source, target);
    return p;
}

enum : std::uint64_t { SourceRead = 0, TargetRead = 1, SourceCopy = 2, TargetCopy = 3 };

void action(Bytes& p, std::uint64_t kind, std::uint64_t length) {
    number(p, ((length - 1) << 2) | kind);
}

void relative(Bytes& p, std::int64_t offset) {
    number(p,
           (static_cast<std::uint64_t>(offset < 0 ? -offset : offset) << 1) | (offset < 0 ? 1 : 0));
}

Bytes bpsHeader(const Bytes& source, const Bytes& target, std::string_view metadata = {}) {
    Bytes p;
    append(p, "BPS1");
    number(p, source.size());
    number(p, target.size());
    number(p, metadata.size());
    append(p, metadata);
    return p;
}

// A simple BPS patch: SourceRead where the bytes match, TargetRead where they don't.
Bytes makeBps(const Bytes& source, const Bytes& target) {
    Bytes p = bpsHeader(source, target, "<metadata/>");
    for (std::size_t i = 0; i < target.size();) {
        const bool same = i < source.size() && source[i] == target[i];
        std::size_t n = 0;
        while (i + n < target.size() &&
               (i + n < source.size() && source[i + n] == target[i + n]) == same)
            ++n;
        action(p, same ? SourceRead : TargetRead, n);
        if (!same)
            p.insert(p.end(), target.begin() + static_cast<std::ptrdiff_t>(i),
                     target.begin() + static_cast<std::ptrdiff_t>(i + n));
        i += n;
    }
    finish(p, source, target);
    return p;
}

Bytes makeZip(const std::vector<std::pair<std::string, Bytes>>& files) {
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
    Bytes out(begin, begin + size);
    mz_free(buffer);
    mz_zip_writer_end(&zip);
    return out;
}

const auto acceptsSfc = [](std::string_view ext) { return ext == "sfc" || ext == "smc"; };

Bytes game() {
    Bytes g(4096);
    for (std::size_t i = 0; i < g.size(); ++i) g[i] = static_cast<std::uint8_t>(i * 7 + 3);
    return g;
}

// The game with a translation's worth of changes: some bytes changed, some added.
Bytes translated() {
    Bytes t = game();
    for (std::size_t i = 100; i < 140; ++i) t[i] = static_cast<std::uint8_t>('A' + i % 26);
    t[4000] = 0;
    t.resize(5000, 0xEE);
    return t;
}

} // namespace

TEST_CASE("patch formats are told apart by their first bytes") {
    CHECK(emu::patchFormat(bytes("PATCH")) == emu::PatchFormat::Ips);
    CHECK(emu::patchFormat(bytes("UPS1...")) == emu::PatchFormat::Ups);
    CHECK(emu::patchFormat(bytes("BPS1...")) == emu::PatchFormat::Bps);
    CHECK_FALSE(emu::patchFormat(bytes("PATC")));
    Bytes g = game();
    CHECK(emu::applyPatch(bytes("not a patch"), g).status == PatchStatus::Unknown);
    CHECK(g == game());
}

TEST_CASE("IPS: records, runs, growing the game and Lunar IPS truncation") {
    Bytes p;
    append(p, "PATCH");
    append(p, Bytes{0x00, 0x00, 0x10, 0x00, 0x03, 'a', 'b', 'c'});   // 3 bytes at 0x10
    append(p, Bytes{0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x05, 'z'}); // a run of 5 'z' at 0x20
    append(p, Bytes{0x00, 0x10, 0x02, 0x00, 0x02, 'X', 'Y'});        // past the end: grows
    append(p, "EOF");
    Bytes g = game();
    REQUIRE(emu::applyPatch(p, g).status == PatchStatus::Applied);
    CHECK(g.size() == 0x1004);
    CHECK(g[0x10] == 'a');
    CHECK(g[0x12] == 'c');
    CHECK(g[0x13] == game()[0x13]);
    CHECK(Bytes(g.begin() + 0x20, g.begin() + 0x25) == Bytes(5, 'z'));
    CHECK(g[0x1000] == 0); // the gap is zero-filled
    CHECK(g[0x1002] == 'X');

    append(p, Bytes{0x00, 0x08, 0x00}); // Lunar IPS: cut the game to 2048 bytes
    g = game();
    REQUIRE(emu::applyPatch(p, g).status == PatchStatus::Applied);
    CHECK(g.size() == 0x800);

    // Cut short: no EOF, or a record running past the end. The game is left alone.
    for (const auto& broken : {Bytes(p.begin(), p.begin() + 12), Bytes(p.begin(), p.end() - 6)}) {
        g = game();
        CHECK(emu::applyPatch(broken, g).status == PatchStatus::Damaged);
        CHECK(g == game());
    }
}

TEST_CASE("UPS: applies both ways and checks the game and itself") {
    const Bytes source = game(), target = translated();
    const Bytes ups = makeUps(source, target);
    Bytes g = source;
    REQUIRE(emu::applyPatch(ups, g).status == PatchStatus::Applied);
    CHECK(g == target);
    // Back from the patched game to the original.
    REQUIRE(emu::applyPatch(ups, g).status == PatchStatus::Applied);
    CHECK(g == source);

    Bytes other = source;
    other[7] ^= 1;
    const auto wrong = emu::applyPatch(ups, other);
    CHECK(wrong.status == PatchStatus::WrongGame);
    CHECK(wrong.error.find("4096-byte") != std::string::npos);

    Bytes broken = ups;
    broken[10] ^= 0xFF;
    g = source;
    CHECK(emu::applyPatch(broken, g).status == PatchStatus::Damaged);
    CHECK(g == source);
}

TEST_CASE("BPS: all four actions, metadata, and the checksums") {
    const Bytes source = bytes("Hello, world! This is the source ROM.");
    // "world" from the source, "!!!!!" from the target (an overlapping TargetCopy), the rest
    // from the patch and the source.
    Bytes target = bytes("Hello, "); // SourceRead 7
    append(target, "ROM");           // SourceCopy 3 from 33
    append(target, "!!!!!");         // TargetRead 1, TargetCopy 4
    append(target, bytes(" world")); // SourceCopy 6 from 6
    Bytes p = bpsHeader(source, target, "author: test");
    action(p, SourceRead, 7);
    action(p, SourceCopy, 3);
    relative(p, 33);
    action(p, TargetRead, 1);
    p.push_back('!');
    action(p, TargetCopy, 4);
    relative(p, 10); // the '!' just written: each copied byte is the one before
    action(p, SourceCopy, 6);
    relative(p, 6 - 36); // back from 36 (after "ROM") to 6
    finish(p, source, target);

    Bytes g = source;
    REQUIRE(emu::applyPatch(p, g).status == PatchStatus::Applied);
    CHECK(g == target);

    g = translated();
    CHECK(emu::applyPatch(p, g).status == PatchStatus::WrongGame);

    // A generated patch for a bigger change.
    g = game();
    REQUIRE(emu::applyPatch(makeBps(game(), translated()), g).status == PatchStatus::Applied);
    CHECK(g == translated());

    // A copy outside the source, with valid checksums otherwise: damaged, never a crash.
    Bytes bad = bpsHeader(source, target);
    action(bad, SourceCopy, 3);
    relative(bad, 1000);
    finish(bad, source, target);
    g = source;
    CHECK(emu::applyPatch(bad, g).status == PatchStatus::Damaged);
    CHECK(g == source);
}

TEST_CASE("patches with random damage never crash and never half-apply") {
    // A small fuzz run on every build (the ASan job runs it too); fuzz/patch_fuzzer.cpp is the
    // long-running libFuzzer version.
    const Bytes source = game();
    const std::vector<Bytes> seeds{makeUps(source, translated()), makeBps(source, translated())};
    std::mt19937 rng(12345);
    int applied = 0;
    for (int round = 0; round < 3000; ++round) {
        Bytes p = seeds[static_cast<std::size_t>(round) % seeds.size()];
        if (round % 3 == 2) { // an IPS made of random records
            p = bytes("PATCH");
            for (int i = 0; i < 20; ++i) p.push_back(static_cast<std::uint8_t>(rng()));
            if (rng() % 2) append(p, "EOF");
        }
        const int flips = 1 + static_cast<int>(rng() % 4);
        for (int i = 0; i < flips && p.size() > 5; ++i)
            p[5 + rng() % (p.size() - 5)] = static_cast<std::uint8_t>(rng());
        if (rng() % 4 == 0) p.resize(5 + rng() % (p.size() - 4));
        Bytes g = source;
        const auto result = emu::applyPatch(p, g);
        if (result.status == PatchStatus::Applied) {
            ++applied;
        } else {
            CHECK(g == source);
        }
    }
    MESSAGE(applied, " of 3000 damaged patches still applied (IPS has no checksum)");
}

TEST_CASE("auto-patching: a patch next to the game is applied in memory") {
    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "Game.sfc", game()).empty());
    REQUIRE(retroz::file::writeAtomic(dir / "Game.bps", makeBps(game(), translated())).empty());
    emu::Content c;

    // Off: nothing happens.
    REQUIRE(emu::openContent(dir / "Game.sfc", acceptsSfc, false, dir / "tmp", c).empty());
    CHECK(c.data == game());
    CHECK_FALSE(c.patchStatus);

    REQUIRE(
        emu::openContent(dir / "Game.sfc", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patched());
    CHECK(c.patchName == "Game.bps");
    CHECK(c.data == translated());
    CHECK(retroz::file::readAll(dir / "Game.sfc") == game()); // the file isn't touched

    // BPS beats UPS beats IPS.
    Bytes ips;
    append(ips, "PATCH");
    append(ips, Bytes{0, 0, 0, 0, 1, 'I'});
    append(ips, "EOF");
    REQUIRE(retroz::file::writeAtomic(dir / "Game.ips", ips).empty());
    REQUIRE(
        emu::openContent(dir / "Game.sfc", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patchName == "Game.bps");
    std::filesystem::remove(dir / "Game.bps");
    REQUIRE(
        emu::openContent(dir / "Game.sfc", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patchName == "Game.ips");
    CHECK(c.data[0] == 'I');
}

TEST_CASE("auto-patching: a core that reads the file gets a patched copy") {
    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "Game.sfc", game()).empty());
    emu::Content c;
    // No patch: the core reads the game itself.
    REQUIRE(
        emu::openContent(dir / "Game.sfc", acceptsSfc, true, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.corePath == dir / "Game.sfc");
    CHECK(c.data.empty());

    REQUIRE(retroz::file::writeAtomic(dir / "Game.ups", makeUps(game(), translated())).empty());
    REQUIRE(
        emu::openContent(dir / "Game.sfc", acceptsSfc, true, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patched());
    CHECK(c.data.empty());
    CHECK(c.corePath != dir / "Game.sfc");
    CHECK(c.corePath.filename() == "Game.sfc");
    CHECK(retroz::file::readAll(c.corePath) == translated());
    const auto copy = c.corePath;
    emu::releaseContent(c);
    CHECK_FALSE(std::filesystem::exists(copy));
}

TEST_CASE("auto-patching uses the result of a prepared sidecar search") {
    TempDir dir;
    const auto rom = dir / "Game.sfc";
    const auto patch = dir / "Game.bps";
    REQUIRE(retroz::file::writeAtomic(rom, game()).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(rom, selection).empty());
    const auto noPatch = emu::prepareSidecarPatches(rom, selection, false, {});
    REQUIRE(retroz::file::writeAtomic(patch, makeBps(game(), translated())).empty());
    const auto withPatch = emu::prepareSidecarPatches(rom, selection, false, {});

    emu::Content c;
    REQUIRE(
        emu::openContent(rom, acceptsSfc, false, dir / "tmp", c, &selection, false, true, &noPatch)
            .empty());
    CHECK_FALSE(c.patchStatus);
    CHECK(c.data == game());
    REQUIRE(std::filesystem::remove(patch));
    REQUIRE(emu::openContent(rom, acceptsSfc, false, dir / "tmp", c, &selection, false, true,
                             &withPatch)
                .empty());
    CHECK(c.patchName == "Game.bps");
    CHECK(c.data == translated());
}

TEST_CASE("auto-patching prepares another archive member for a core override") {
    TempDir dir;
    const auto pack = dir / "Pack.zip";
    const auto patch = dir / "Other.bps";
    REQUIRE(retroz::file::writeAtomic(pack, makeZip({{"First.gb", game()}, {"Other.sfc", game()}}))
                .empty());
    REQUIRE(retroz::file::writeAtomic(patch, makeBps(game(), translated())).empty());
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(pack, selection).empty());
    REQUIRE(selection.extension == "gb");
    const auto prepared = emu::prepareSidecarPatches(pack, selection, true, {});
    REQUIRE(std::filesystem::remove(patch));

    emu::Content c;
    REQUIRE(
        emu::openContent(pack, acceptsSfc, false, dir / "tmp", c, nullptr, false, true, &prepared)
            .empty());
    CHECK(c.entryName == "Other.sfc");
    CHECK(c.patchName == "Other.bps");
    CHECK(c.data == translated());
}

TEST_CASE("auto-patching: zipped games, with the patch beside the zip or inside it") {
    TempDir dir;
    emu::Content c;

    // Named after the zip.
    REQUIRE(retroz::file::writeAtomic(dir / "Pack.zip", makeZip({{"Game.sfc", game()}})).empty());
    REQUIRE(retroz::file::writeAtomic(dir / "Pack.bps", makeBps(game(), translated())).empty());
    REQUIRE(
        emu::openContent(dir / "Pack.zip", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patchName == "Pack.bps");
    CHECK(c.data == translated());
    std::filesystem::remove(dir / "Pack.bps");

    // Named after the game inside it.
    REQUIRE(retroz::file::writeAtomic(dir / "Game.bps", makeBps(game(), translated())).empty());
    REQUIRE(
        emu::openContent(dir / "Pack.zip", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patchName == "Game.bps");
    CHECK(c.data == translated());
    std::filesystem::remove(dir / "Game.bps");

    // Inside the zip, next to the game (any case).
    REQUIRE(retroz::file::writeAtomic(dir / "Pack.zip",
                                      makeZip({{"roms/Game.sfc", game()},
                                               {"roms/GAME.BPS", makeBps(game(), translated())}}))
                .empty());
    REQUIRE(
        emu::openContent(dir / "Pack.zip", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patchName == "Pack.zip/roms/GAME.BPS");
    CHECK(c.data == translated());
}

TEST_CASE("auto-patching: a patch for another game loads the game unpatched") {
    TempDir dir;
    Bytes other = game();
    other[0] ^= 0xFF;
    REQUIRE(retroz::file::writeAtomic(dir / "Game.sfc", other).empty());
    REQUIRE(retroz::file::writeAtomic(dir / "Game.bps", makeBps(game(), translated())).empty());
    emu::Content c;
    REQUIRE(
        emu::openContent(dir / "Game.sfc", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patchStatus == PatchStatus::WrongGame);
    CHECK_FALSE(c.patchError.empty());
    CHECK(c.data == other);
}

TEST_CASE("auto-patching: a SNES dump with a copier header takes a patch made without one") {
    TempDir dir;
    Bytes headered(512, 0);
    append(headered, game());
    REQUIRE(retroz::file::writeAtomic(dir / "Game.smc", headered).empty());
    REQUIRE(retroz::file::writeAtomic(dir / "Game.ups", makeUps(game(), translated())).empty());
    emu::Content c;
    REQUIRE(
        emu::openContent(dir / "Game.smc", acceptsSfc, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK(c.patched());
    CHECK(c.data == translated());
}

TEST_CASE("auto-patching leaves a zip alone when the core opens zips itself") {
    TempDir dir;
    const Bytes zip = makeZip({{"Game.sfc", game()}});
    REQUIRE(retroz::file::writeAtomic(dir / "Game.zip", zip).empty());
    Bytes ips = bytes("PATCH");
    append(ips, Bytes{0, 0, 0, 0, 1, 'X'});
    append(ips, "EOF");
    REQUIRE(retroz::file::writeAtomic(dir / "Game.ips", ips).empty());
    emu::Content c;
    const auto acceptsZip = [](std::string_view ext) { return ext == "zip" || ext == "sfc"; };
    REQUIRE(
        emu::openContent(dir / "Game.zip", acceptsZip, false, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK_FALSE(c.patchStatus);
    CHECK(c.data == zip);
}

TEST_CASE("auto-patching leaves disc images alone") {
    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "Disc.bin", game()).empty());
    Bytes ips = bytes("PATCH");
    append(ips, Bytes{0, 0, 0, 0, 1, 'X'});
    append(ips, "EOF");
    REQUIRE(retroz::file::writeAtomic(dir / "Disc.ips", ips).empty());
    emu::Content c;
    const auto acceptsBin = [](std::string_view ext) { return ext == "bin"; };
    REQUIRE(
        emu::openContent(dir / "Disc.bin", acceptsBin, true, dir / "tmp", c, nullptr, false, true)
            .empty());
    CHECK_FALSE(c.patchStatus);
    CHECK(c.corePath == dir / "Disc.bin");
}

TEST_CASE("the fuzzing seeds (written by a separate encoder) apply") {
    // fuzz/corpus/patch was made by a Python encoder with zlib's CRC-32: a cross-check that
    // doesn't share code with the encoders above.
    const auto corpus = std::filesystem::path(RETROZ_GOLDEN_DIR).parent_path().parent_path() /
                        "fuzz" / "corpus" / "patch";
    Bytes source(64);
    for (std::size_t i = 0; i < source.size(); ++i) source[i] = static_cast<std::uint8_t>(i * 13);
    Bytes target = source;
    std::copy_n("ABCD", 4, target.begin() + 10);
    append(target, "EXTRA");
    for (const char* name : {"seed.ups", "seed.bps"}) {
        CAPTURE(name);
        const auto patch = retroz::file::readAll(corpus / name);
        REQUIRE(patch);
        Bytes g = source;
        REQUIRE(emu::applyPatch(*patch, g).status == PatchStatus::Applied);
        CHECK(g == target);
    }
    Bytes g = source;
    REQUIRE(emu::applyPatch(*retroz::file::readAll(corpus / "seed.ips"), g).status ==
            PatchStatus::Applied);
    CHECK(g.size() == 0x40);
    CHECK(g[0x10] == 'a');
}
