// The file access cores get through GET_VFS_INTERFACE (emu/Vfs).
#include "TestUtil.h"
#include "emu/Vfs.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>

#include <map>
#include <string>

namespace fs = std::filesystem;
using retroz::emu::vfsInterface;
using retroz::platform::pathToUtf8;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

constexpr unsigned kRead = RETRO_VFS_FILE_ACCESS_READ;
constexpr unsigned kWrite = RETRO_VFS_FILE_ACCESS_WRITE;
constexpr unsigned kKeep = RETRO_VFS_FILE_ACCESS_UPDATE_EXISTING;

std::string contents(const fs::path& path) {
    const auto data = retroz::file::readAll(path);
    REQUIRE(data);
    return {data->begin(), data->end()};
}

std::string readSome(retro_vfs_file_handle* f, std::size_t most) {
    std::string out(most, '\0');
    const auto got = vfsInterface()->read(f, out.data(), most);
    REQUIRE(got >= 0);
    out.resize(static_cast<std::size_t>(got));
    return out;
}

} // namespace

TEST_CASE("the VFS is offered up to version 3") {
    for (const unsigned wanted : {1u, 2u, 3u}) {
        retro_vfs_interface_info info{wanted, nullptr};
        CHECK(retroz::emu::provideVfs(info));
        CHECK(info.required_interface_version == 3);
        CHECK(info.iface == vfsInterface());
    }
    retro_vfs_interface_info newer{4, nullptr};
    CHECK_FALSE(retroz::emu::provideVfs(newer));
    CHECK(newer.iface == nullptr);
}

TEST_CASE("VFS files read, seek and report their size") {
    TempDir dir;
    auto* vfs = vfsInterface();
    // A name no 8-bit code page holds whole.
    const fs::path path = dir / retroz::platform::pathFromUtf8("J\xC3\xB6urney \xE6\x97\x85.bin");
    REQUIRE(retroz::file::writeAtomic(path, bytes("0123456789")).empty());
    const std::string name = pathToUtf8(path);

    auto* f = vfs->open(name.c_str(), kRead, 0);
    REQUIRE(f);
    CHECK(vfs->get_path(f) == name);
    CHECK(vfs->size(f) == 10);
    CHECK(vfs->tell(f) == 0);
    CHECK(readSome(f, 4) == "0123");
    CHECK(vfs->tell(f) == 4);
    CHECK(vfs->size(f) == 10);
    CHECK(vfs->tell(f) == 4); // asking for the size doesn't move
    CHECK(vfs->seek(f, -2, RETRO_VFS_SEEK_POSITION_END) == 0);
    CHECK(readSome(f, 100) == "89");
    CHECK(readSome(f, 100).empty()); // the end isn't an error
    CHECK(vfs->seek(f, 1, RETRO_VFS_SEEK_POSITION_START) == 0);
    CHECK(vfs->seek(f, 2, RETRO_VFS_SEEK_POSITION_CURRENT) == 0);
    CHECK(readSome(f, 1) == "3");
    CHECK(vfs->seek(f, -1, RETRO_VFS_SEEK_POSITION_START) == -1);
    CHECK(vfs->seek(f, 0, 7) == -1);
    CHECK(vfs->write(f, "x", 1) == -1); // opened for reading
    CHECK(vfs->truncate(f, 0) == -1);
    CHECK(vfs->close(f) == 0);
    CHECK(contents(path) == "0123456789");
}

TEST_CASE("VFS files are created, emptied or kept as the mode says") {
    TempDir dir;
    auto* vfs = vfsInterface();
    const std::string name = pathToUtf8(dir / "save.dat");

    CHECK_FALSE(vfs->open(name.c_str(), kRead, 0));
    CHECK_FALSE(vfs->open(name.c_str(), kRead | kWrite | kKeep, 0)); // nothing to update
    CHECK_FALSE(vfs->open(name.c_str(), 0, 0));
    CHECK_FALSE(vfs->open(pathToUtf8(dir.path()).c_str(), kRead, 0)); // a directory
    CHECK_FALSE(vfs->open("", kRead, 0));
    CHECK_FALSE(vfs->open(nullptr, kRead, 0));

    auto* f = vfs->open(name.c_str(), kWrite, 0);
    REQUIRE(f);
    CHECK(vfs->write(f, "hello world", 11) == 11);
    CHECK(vfs->size(f) == 11);
    CHECK(vfs->flush(f) == 0);
    CHECK(contents(dir / "save.dat") == "hello world");
    char c = 0;
    CHECK(vfs->read(f, &c, 1) == -1); // opened for writing
    CHECK(vfs->close(f) == 0);

    // Reads and writes alternate without a seek between them.
    f = vfs->open(name.c_str(), kRead | kWrite | kKeep, 0);
    REQUIRE(f);
    CHECK(readSome(f, 6) == "hello ");
    CHECK(vfs->write(f, "W", 1) == 1);
    CHECK(readSome(f, 10) == "orld");
    CHECK(vfs->write(f, "!", 1) == 1);
    CHECK(vfs->size(f) == 12);
    CHECK(vfs->truncate(f, 5) == 0);
    CHECK(vfs->size(f) == 5);
    CHECK(vfs->close(f) == 0);
    CHECK(contents(dir / "save.dat") == "hello");

    f = vfs->open(name.c_str(), kRead | kWrite, 0);
    REQUIRE(f);
    CHECK(vfs->size(f) == 0); // emptied
    CHECK(vfs->close(f) == 0);
}

TEST_CASE("VFS paths: stat, mkdir, rename, remove and listing") {
    TempDir dir;
    auto* vfs = vfsInterface();
    const auto at = [&](const char* name) { return pathToUtf8(dir / name); };
    REQUIRE(retroz::file::writeAtomic(dir / "a.txt", bytes("12345")).empty());
    REQUIRE(retroz::file::writeAtomic(dir / ".hidden", bytes("1")).empty());

    std::int32_t size = -1;
    CHECK(vfs->stat(at("a.txt").c_str(), &size) == RETRO_VFS_STAT_IS_VALID);
    CHECK(size == 5);
    CHECK(vfs->stat(at("a.txt").c_str(), nullptr) == RETRO_VFS_STAT_IS_VALID);
    CHECK(vfs->stat(at("none").c_str(), &size) == 0);
    CHECK(vfs->mkdir(at("sub").c_str()) == 0);
    CHECK(vfs->mkdir(at("sub").c_str()) == -2);
    CHECK(vfs->mkdir(at("no/such/parent").c_str()) == -1);
    CHECK(vfs->stat(at("sub").c_str(), &size) ==
          (RETRO_VFS_STAT_IS_VALID | RETRO_VFS_STAT_IS_DIRECTORY));

    CHECK(vfs->rename(at("a.txt").c_str(), at("b.txt").c_str()) == 0);
    CHECK(vfs->rename(at("a.txt").c_str(), at("c.txt").c_str()) == -1);
    CHECK(contents(dir / "b.txt") == "12345");

    const auto list = [&](bool hidden) {
        std::map<std::string, bool> found;
        auto* d = vfs->opendir(pathToUtf8(dir.path()).c_str(), hidden);
        REQUIRE(d);
        CHECK(vfs->dirent_get_name(d) == nullptr); // before the first
        while (vfs->readdir(d)) found[vfs->dirent_get_name(d)] = vfs->dirent_is_dir(d);
        CHECK_FALSE(vfs->readdir(d));
        CHECK(vfs->closedir(d) == 0);
        return found;
    };
    using Listing = std::map<std::string, bool>;
    CHECK(list(false) == Listing{{"b.txt", false}, {"sub", true}});
    CHECK(list(true) == Listing{{".hidden", false}, {"b.txt", false}, {"sub", true}});
    CHECK(vfs->opendir(at("none").c_str(), true) == nullptr);

    CHECK(vfs->remove(at("b.txt").c_str()) == 0);
    CHECK(vfs->remove(at("b.txt").c_str()) == -1);
    CHECK(vfs->close(nullptr) == -1);
    CHECK(vfs->closedir(nullptr) == -1);
}
