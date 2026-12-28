#include "SevenZipFixture.h"
#include "TestUtil.h"
#include "emu/Archive.h"
#include "emu/Content.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <doctest.h>
#include <miniz.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace emu = retroz::emu;
namespace fs = std::filesystem;
using emu::Archive;
using retroz::test::bytes;
using retroz::test::SevenZip;
using retroz::test::TempDir;
using Packing = SevenZip::Packing;
using Problem = Archive::Problem;

namespace {

std::string rom(const std::string& start) {
    std::string out = start;
    for (int i = 0; i < 200; ++i) out += "data " + std::to_string(i * i);
    return out;
}

std::unique_ptr<Archive> open7z(std::vector<std::uint8_t> bytes,
                                std::uint64_t limit = Archive::kUnpackLimit) {
    auto problem = Problem::None;
    auto archive = Archive::open(std::move(bytes), "7z", problem, limit);
    REQUIRE(archive);
    CHECK(problem == Problem::None);
    return archive;
}

// The number of the file called `name`.
unsigned find(Archive& archive, const std::string& name) {
    for (unsigned i = 0; i < archive.count(); ++i)
        if (archive.name(i) == name) return i;
    FAIL("no ", name);
    return 0;
}

void write(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    REQUIRE(retroz::file::writeAtomic(path, bytes).empty());
}

auto acceptsSfc = [](std::string_view ext) { return ext == "sfc" || ext == "smc"; };

} // namespace

TEST_CASE("archives: zips list and unpack their files") {
    CHECK(emu::isArchive("zip"));
    CHECK(emu::isArchive("7z"));
    CHECK_FALSE(emu::isArchive("sfc"));
    CHECK_FALSE(emu::isArchive(""));

    mz_zip_archive zip{};
    REQUIRE(mz_zip_writer_init_heap(&zip, 0, 0));
    REQUIRE(mz_zip_writer_add_mem(&zip, "readme.txt", "hi", 2, MZ_DEFAULT_LEVEL));
    REQUIRE(mz_zip_writer_add_mem(&zip, "roms/", nullptr, 0, 0));
    REQUIRE(mz_zip_writer_add_mem(&zip, "roms/Game.SFC", "ROMDATA", 7, MZ_DEFAULT_LEVEL));
    void* buffer = nullptr;
    std::size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size));
    const auto* begin = static_cast<const std::uint8_t*>(buffer);
    const std::vector<std::uint8_t> packed(begin, begin + size);
    mz_free(buffer);
    mz_zip_writer_end(&zip);

    auto problem = Problem::Damaged;
    const auto archive = Archive::open(packed, "zip", problem);
    REQUIRE(archive);
    CHECK(problem == Problem::None);
    CHECK(archive->extension() == "zip");
    CHECK(archive->count() == 3);
    CHECK(archive->name(0) == "readme.txt");
    CHECK_FALSE(archive->name(1)); // a folder
    CHECK(archive->extract(find(*archive, "roms/Game.SFC")) == bytes("ROMDATA"));
    CHECK(archive->header(2) == bytes("ROMDATA"));

    // Files over the limit aren't unpacked.
    const auto small = Archive::open(packed, "zip", problem, 6);
    REQUIRE(small);
    CHECK(small->extract(0) == bytes("hi"));
    CHECK_FALSE(small->extract(2));
    CHECK(small->problem() == Problem::TooBig);

    CHECK_FALSE(Archive::open(bytes("definitely not a zip"), "zip", problem));
    CHECK(problem == Problem::Damaged);
}

TEST_CASE("archives: damaged zips neither hang nor make up a file") {
    // A zip of one file, with one of the sizes in its directory changed.
    constexpr std::size_t kPackedSize = 20, kSize = 24;
    const auto damaged = [](const std::string& contents, mz_uint level, std::size_t field,
                            std::uint32_t value) {
        mz_zip_archive zip{};
        REQUIRE(mz_zip_writer_init_heap(&zip, 0, 0));
        REQUIRE(mz_zip_writer_add_mem(&zip, "Game.bin", contents.data(), contents.size(), level));
        void* buffer = nullptr;
        std::size_t size = 0;
        REQUIRE(mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size));
        const auto* begin = static_cast<const std::uint8_t*>(buffer);
        std::vector<std::uint8_t> out(begin, begin + size);
        mz_free(buffer);
        mz_zip_writer_end(&zip);
        const std::string signature("PK\1\2");
        const auto directory =
            static_cast<std::size_t>(std::ranges::search(out, signature).begin() - out.begin());
        REQUIRE(directory + field + 4 <= out.size());
        for (std::size_t i = 0; i < 4; ++i)
            out[directory + field + i] = static_cast<std::uint8_t>(value >> (8 * i));
        auto problem = Problem::None;
        const std::shared_ptr<Archive> archive = Archive::open(out, "zip", problem);
        return archive; // null if that is noticed already
    };
    const auto game = rom("SNES");
    int opened = 0;
    for (const auto& archive : {
             damaged(game, MZ_BEST_COMPRESSION, kPackedSize, 40), // its data stops short
             damaged(game, MZ_BEST_COMPRESSION, kPackedSize, 0),  // a size, but no data
             damaged("", MZ_NO_COMPRESSION, kSize, 5000),
             damaged(game, MZ_NO_COMPRESSION, kSize, 5),
         }) {
        if (!archive) continue;
        ++opened;
        CHECK(archive->header(0).empty());
        CHECK(archive->problem() == Problem::Damaged);
        CHECK_FALSE(archive->extract(0));
        CHECK(archive->problem() == Problem::Damaged);
    }
    CHECK(opened >= 1); // the first
}

TEST_CASE("archives: a .7z in every packing retroZ reads") {
    for (const auto packing :
         {Packing::Copy, Packing::Lzma, Packing::LzmaDelta, Packing::LzmaX86, Packing::CopyBcj2}) {
        CAPTURE(static_cast<int>(packing));
        SevenZip packed;
        packed.addFolder("roms");
        packed.add({{"readme.txt", "hi"}, {"roms/Game.sfc", rom("SNES")}}, packing);
        packed.add({{"Other.sfc", rom("OTHER")}}, packing);
        const auto archive = open7z(packed.finish());
        CHECK(archive->extension() == "7z");
        CHECK(archive->count() == 4);
        CHECK_FALSE(archive->name(0));
        CHECK_FALSE(archive->name(4));
        CHECK(archive->name(1) == "readme.txt");
        // Back and forth between the two blocks.
        for (int i = 0; i < 2; ++i) {
            CHECK(archive->extract(find(*archive, "roms/Game.sfc")) == bytes(rom("SNES")));
            CHECK(archive->extract(find(*archive, "readme.txt")) == bytes("hi"));
            CHECK(archive->extract(find(*archive, "Other.sfc")) == bytes(rom("OTHER")));
        }
        CHECK(archive->header(1) == bytes("hi"));
        CHECK(archive->problem() == Problem::None);
    }
}

TEST_CASE("archives: .7z files another program made (libarchive)") {
    const fs::path corpus = fs::path(RETROZ_GOLDEN_DIR) / "../../fuzz/corpus/archive";
    for (const char* method : {"lzma1", "lzma2"}) {
        CAPTURE(method);
        const auto packed =
            retroz::file::readAll(corpus / (std::string("libarchive-") + method + ".7z"));
        REQUIRE(packed);
        const auto archive = open7z(*packed);
        CHECK(archive->extract(find(*archive, "readme.txt")) == bytes("Packed by libarchive\n"));
        const auto game = archive->extract(find(*archive, "roms/Game.nes"));
        REQUIRE(game);
        CHECK(game->size() == 564);
        CHECK(archive->extract(find(*archive, "empty.txt")) == bytes(""));
        CHECK(archive->header(find(*archive, "empty.txt")).empty());
        CHECK(archive->problem() == Problem::None);
        // UTF-16, with a pair for the last character. macOS splits the accent from its letter.
        bool named = false;
        for (unsigned i = 0; i < archive->count(); ++i) {
            const auto name = archive->name(i);
            named |= name && name->ends_with(" \xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0 "
                                             "\xF0\x9F\x8E\xAE.sfc");
        }
        CHECK(named);
    }
}

TEST_CASE("archives: what a .7z can't be read for") {
    auto problem = Problem::None;
    CHECK_FALSE(Archive::open(bytes("definitely not a 7z, though long enough"), "7z", problem));
    CHECK(problem == Problem::Damaged);
    CHECK_FALSE(Archive::open({}, "7z", problem));
    CHECK(problem == Problem::Damaged);

    SevenZip packed;
    packed.add({{"Game.sfc", rom("SNES")}, {"b.txt", "b"}});
    auto good = packed.finish();
    for (const std::size_t length : {std::size_t{6}, std::size_t{32}, good.size() - 1}) {
        CHECK_FALSE(Archive::open(
            {good.begin(), good.begin() + static_cast<std::ptrdiff_t>(length)}, "7z", problem));
        CHECK(problem == Problem::Damaged);
    }
    // A changed game. The rest of its block is lost with it.
    auto changed = good;
    changed[60] ^= 0xFF;
    auto archive = open7z(changed);
    CHECK(archive->name(0) == "Game.sfc");
    CHECK_FALSE(archive->extract(0));
    CHECK(archive->problem() == Problem::Damaged);
    CHECK(archive->header(1).empty());
    CHECK(archive->problem() == Problem::Damaged);

    for (const auto packing : {Packing::Ppmd, Packing::Aes}) {
        SevenZip other;
        other.add({{"Game.sfc", "SNES"}}, packing);
        other.add({{"b.txt", "b"}});
        archive = open7z(other.finish());
        CHECK_FALSE(archive->extract(0));
        CHECK(archive->problem() == Problem::Unsupported);
        CHECK(archive->extract(1) == bytes("b")); // another block
        CHECK(archive->problem() == Problem::None);
    }

    // The limit is for the whole block.
    const auto size = rom("SNES").size();
    CHECK(open7z(good, size + 1)->extract(1) == bytes("b"));
    archive = open7z(good, size);
    CHECK_FALSE(archive->extract(1));
    CHECK(archive->problem() == Problem::TooBig);
    archive = open7z(packed.finish(std::uint64_t{1} << 40));
    CHECK_FALSE(archive->extract(0));
    CHECK(archive->problem() == Problem::TooBig);
}

TEST_CASE(".7z games are detected and loaded like zipped ones") {
    TempDir dir;
    SevenZip packed;
    packed.addFolder("nested");
    packed.add({{"manual.txt", "no"}, {"SNES.bin", "not a ROM"}, {"nested/NES.bin", "NES\x1A"}});
    packed.add({{"later.nes", "unselected"}});
    const auto path = dir / "mixed.7z";
    write(path, packed.finish());

    emu::ContentSelection detected;
    REQUIRE(emu::detectContent(path, detected).empty());
    REQUIRE(detected.system);
    CHECK(detected.system->id == retroz::systems::SystemId::NES);
    const auto accepts = [](std::string_view ext) { return ext == "nes"; };
    emu::Content c;
    REQUIRE(emu::openContent(path, accepts, false, dir.path(), c, &detected).empty());
    CHECK(c.entryName == "nested/NES.bin");
    CHECK(c.data == bytes("NES\x1A"));
    CHECK(retroz::platform::pathToUtf8(c.corePath).ends_with(".7z#nested/NES.nes"));

    // A core that reads the file itself gets a copy.
    REQUIRE(emu::openContent(path, accepts, true, dir / "tmp", c, &detected).empty());
    CHECK(c.corePath.filename() == "NES.nes");
    CHECK(retroz::file::readAll(c.corePath) == bytes("NES\x1A"));
    emu::releaseContent(c);

    // Without a selection the first file the core takes is used.
    REQUIRE(emu::openContent(path, accepts, false, dir.path(), c).empty());
    CHECK(c.entryName == "later.nes");

    // A core that takes .7z files gets it as it is.
    const auto accepts7z = [](std::string_view ext) { return ext == "7z"; };
    REQUIRE(emu::openContent(path, accepts7z, false, dir.path(), c).empty());
    CHECK(c.entryName.empty());
    CHECK(c.data == packed.finish());
}

TEST_CASE(".7z files that can't be played say why") {
    TempDir dir;
    emu::ContentSelection detected;
    const auto detect = [&](const char* name, const std::vector<std::uint8_t>& data) {
        write(dir / name, data);
        return emu::detectContent(dir / name, detected);
    };
    const auto pack = [](const std::string& name, Packing packing) {
        SevenZip packed;
        packed.add({{name, "contents"}}, packing);
        return packed.finish();
    };
    CHECK(detect("Text.7z", pack("a.txt", Packing::Lzma)) == emu::kUnsupportedFile);
    CHECK(detect("PSP.7z", pack("Game.cso", Packing::Lzma)) ==
          "PSP games can't be opened from a .7z: extract it first");
    CHECK(detect("Disc.7z", pack("Game.rvz", Packing::Lzma))
              .ends_with("from a .7z: extract it first"));
    CHECK(detect("Bad.7z", bytes("nonsense")).ends_with("Bad.7z is not a valid 7z file"));
    CHECK(detect("Unknown.7z", pack("Game.bin", Packing::Ppmd)) ==
          "Unknown.7z has a password or a compression retroZ can't read: extract it first");

    // A game by its extension: found out when it is loaded.
    REQUIRE(detect("Locked.7z", pack("Game.sfc", Packing::Aes)).empty());
    emu::Content c;
    CHECK(emu::openContent(dir / "Locked.7z", acceptsSfc, false, dir.path(), c, &detected) ==
          "Locked.7z has a password or a compression retroZ can't read: extract it first");
    SevenZip big;
    big.add({{"Game.iso", "x"}});
    CHECK(detect("Big.7z", big.finish(Archive::kUnpackLimit + 1)) ==
          "Big.7z is too big to open: extract it first");

    // An archive over the limit isn't even read.
    std::error_code ec;
    fs::resize_file(dir / "Big.7z", Archive::kUnpackLimit + 1, ec);
    if (!ec) {
        CHECK(emu::detectContent(dir / "Big.7z", detected) ==
              "Big.7z is too big to open: extract it first");
    }
}

TEST_CASE("auto-patching: games in a .7z, with the patch beside it or inside it") {
    TempDir dir;
    // Replaces the byte at 4 with three others.
    const std::string patch("PATCH\0\0\4\0\3NEWEOF", 16);
    const std::string game = "SNES....rest", patched = "SNESNEW.rest";
    const auto open = [&](emu::Content& c) {
        return emu::openContent(dir / "Pack.7z", acceptsSfc, false, dir / "tmp", c, nullptr, false,
                                true);
    };
    SevenZip inside;
    inside.add({{"roms/GAME.IPS", patch}, {"roms/Game.sfc", game}});
    write(dir / "Pack.7z", inside.finish());
    emu::Content c;
    REQUIRE(open(c).empty());
    CHECK(c.patched());
    CHECK(c.patchName == "Pack.7z/roms/GAME.IPS");
    CHECK(c.data == bytes(patched));

    SevenZip plain;
    plain.add({{"roms/Game.sfc", game}});
    write(dir / "Pack.7z", plain.finish());
    REQUIRE(open(c).empty());
    CHECK_FALSE(c.patched());
    for (const char* name : {"Pack.ips", "Game.ips"}) { // the archive's name, or the game's
        CAPTURE(name);
        write(dir / name, bytes(patch));
        REQUIRE(open(c).empty());
        CHECK(c.patchName == name);
        CHECK(c.data == bytes(patched));
        fs::remove(dir / name);
    }
}
