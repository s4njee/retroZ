#include "TestUtil.h"
#include "emu/Sram.h"
#include "util/File.h"

#include <doctest.h>

#include <array>
#include <cstdint>

using retroz::emu::Sram;
using retroz::test::TempDir;

TEST_CASE("unchanged SRAM is not written") {
    TempDir dir;
    std::array<std::uint8_t, 16> mem{};
    Sram sram;
    sram.attach(mem.data(), mem.size(), dir / "game.srm");
    CHECK_FALSE(sram.dirty());
    CHECK(sram.save().empty());
    CHECK_FALSE(std::filesystem::exists(dir / "game.srm"));
}

TEST_CASE("changed SRAM is written once and reloads") {
    TempDir dir;
    std::array<std::uint8_t, 16> mem{};
    {
        Sram sram;
        sram.attach(mem.data(), mem.size(), dir / "game.srm");
        mem[3] = 42;
        CHECK(sram.dirty());
        CHECK(sram.save().empty());
        CHECK_FALSE(sram.dirty());
    }

    std::array<std::uint8_t, 16> fresh{};
    Sram sram;
    sram.attach(fresh.data(), fresh.size(), dir / "game.srm");
    CHECK(sram.load());
    CHECK(fresh[3] == 42);
    CHECK_FALSE(sram.dirty()); // just loaded = in sync with disk
}

TEST_CASE("a missing save file is fine; a short one loads what fits") {
    TempDir dir;
    std::array<std::uint8_t, 8> mem{};
    Sram sram;
    sram.attach(mem.data(), mem.size(), dir / "none.srm");
    CHECK(sram.load());

    REQUIRE(
        retroz::file::writeAtomic(dir / "short.srm", std::vector<std::uint8_t>{1, 2, 3}).empty());
    sram.attach(mem.data(), mem.size(), dir / "short.srm");
    CHECK(sram.load());
    CHECK(mem[0] == 1);
    CHECK(mem[2] == 3);
    CHECK(mem[3] == 0);
}

TEST_CASE("games without save RAM are a no-op") {
    Sram sram;
    sram.attach(nullptr, 0, "ignored.srm");
    CHECK_FALSE(sram.attached());
    CHECK(sram.load());
    CHECK(sram.save(true).empty());
}

TEST_CASE("a save that couldn't be read is never replaced") {
    TempDir dir;
    const auto file = dir / "game.srm";
    std::array<std::uint8_t, 4> mem{};
    Sram sram;
    sram.attach(mem.data(), mem.size(), file);
    std::filesystem::create_directory(file); // exists, and can't be read by any user
    CHECK_FALSE(sram.load());

    // The file can be read again, but the memory still doesn't hold what was in it.
    std::filesystem::remove(file);
    const std::vector<std::uint8_t> kept{1, 2, 3, 4};
    REQUIRE(retroz::file::writeAtomic(file, kept).empty());
    mem[0] = 9;
    CHECK_FALSE(sram.save().empty());
    CHECK_FALSE(sram.save(true).empty());
    CHECK(retroz::file::readAll(file) == kept);

    CHECK(sram.load());
    CHECK(mem[0] == 1);
    mem[0] = 9;
    CHECK(sram.save().empty());
    CHECK(retroz::file::readAll(file) == std::vector<std::uint8_t>{9, 2, 3, 4});
}
