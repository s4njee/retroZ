#include "TestUtil.h"
#include "util/File.h"

#include <doctest.h>

#include <filesystem>

namespace file = retroz::file;
using retroz::test::bytes;
using retroz::test::TempDir;

TEST_CASE("writeAtomic creates directories and readAll reads it back") {
    TempDir dir;
    const auto path = dir / "nested" / "deeper" / "data.bin";
    CHECK(file::writeAtomic(path, bytes("hello")).empty());
    const auto back = file::readAll(path);
    REQUIRE(back);
    CHECK(*back == bytes("hello"));
    CHECK_FALSE(std::filesystem::exists(path.string() + ".tmp"));
}

TEST_CASE("writeAtomic replaces an existing file") {
    TempDir dir;
    const auto path = dir / "save.srm";
    REQUIRE(file::writeAtomic(path, bytes("old contents that are longer")).empty());
    REQUIRE(file::writeAtomic(path, bytes("new")).empty());
    CHECK(*file::readAll(path) == bytes("new"));
}

TEST_CASE("readAll handles empty and missing files") {
    TempDir dir;
    REQUIRE(file::writeAtomic(dir / "empty", {}).empty());
    const auto empty = file::readAll(dir / "empty");
    REQUIRE(empty);
    CHECK(empty->empty());
    CHECK_FALSE(file::readAll(dir / "missing"));
    CHECK_FALSE(file::readAll(dir.path()));
}

TEST_CASE("extensionLower") {
    CHECK(file::extensionLower("Game.SFC") == "sfc");
    CHECK(file::extensionLower("dir.v2/game") == "");
    CHECK(file::extensionLower("archive.tar.ZIP") == "zip");
}
