#include "TestUtil.h"

#include "platform/Platform.h"

#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;
using retroz::platform::Os;
namespace platform = retroz::platform;

namespace {
bool contains(const std::vector<fs::path>& paths, const fs::path& p) {
    return std::ranges::find(paths, p.lexically_normal()) != paths.end();
}
} // namespace

TEST_CASE("dynamic library extension per OS") {
    CHECK(platform::dynamicLibraryExtension(Os::Windows) == ".dll");
    CHECK(platform::dynamicLibraryExtension(Os::MacOS) == ".dylib");
    CHECK(platform::dynamicLibraryExtension(Os::Linux) == ".so");
}

TEST_CASE("isDynamicLibrary matches the OS's extension") {
    CHECK(platform::isDynamicLibrary("snes9x_libretro.so", Os::Linux));
    CHECK(platform::isDynamicLibrary("snes9x_libretro.dll", Os::Windows));
    CHECK(platform::isDynamicLibrary("snes9x_libretro.dylib", Os::MacOS));

    CHECK_FALSE(platform::isDynamicLibrary("snes9x_libretro.dll", Os::Linux));
    CHECK_FALSE(platform::isDynamicLibrary("snes9x_libretro.so", Os::MacOS));
    CHECK_FALSE(platform::isDynamicLibrary("snes9x_libretro", Os::Linux));
    CHECK_FALSE(platform::isDynamicLibrary("notes.txt", Os::Windows));
}

TEST_CASE("extension check is case-insensitive only where the filesystem is") {
    CHECK(platform::isDynamicLibrary("CORE.DLL", Os::Windows));
    CHECK(platform::isDynamicLibrary("core.DyLib", Os::MacOS));
    CHECK_FALSE(platform::isDynamicLibrary("core.SO", Os::Linux));
}

TEST_CASE("current OS is reported consistently") {
    const Os os = platform::currentOs();
    CHECK(platform::osName(os).size() > 0);
#if defined(_WIN32)
    CHECK(os == Os::Windows);
#elif defined(__APPLE__)
    CHECK(os == Os::MacOS);
#else
    CHECK(os == Os::Linux);
#endif
}

TEST_CASE("UTF-8 path conversion round-trips non-ASCII names") {
    const char* names[] = {"plain.sfc", "Pokémon Gold.gbc", "ゼルダの伝説.sfc",
                           "Ünïcødé/dir/rom.gba"};
    for (const char* name : names) {
        CHECK(platform::pathToUtf8(platform::pathFromUtf8(name)) == name);
    }
}

TEST_CASE("core search paths: user dir first, then bundled, then system (Linux)") {
    const auto paths =
        platform::coreSearchPaths(Os::Linux, "/opt/retroz/", "/home/u/.local/share/retroZ/");
    REQUIRE(paths.size() >= 3);
    CHECK(paths[0] == fs::path("/home/u/.local/share/retroZ/cores"));
    CHECK(paths[1] == fs::path("/opt/retroz/cores"));
    CHECK(contains(paths, "/usr/lib/libretro"));
    CHECK(contains(paths, "/usr/local/lib/libretro"));
}

TEST_CASE("core search paths: an installed Linux tree uses <prefix>/lib/retroz/cores") {
    const auto paths = platform::coreSearchPaths(Os::Linux, "/tmp/.mount_retroZ/usr/bin/", "");
    REQUIRE(paths.size() >= 3);
    CHECK(paths[0] == fs::path("/tmp/.mount_retroZ/usr/bin/cores"));
    CHECK(paths[1] == fs::path("/tmp/.mount_retroZ/usr/lib/retroz/cores"));
    CHECK(paths[2] == fs::path("/usr/lib/libretro"));
    CHECK_FALSE(
        contains(platform::coreSearchPaths(Os::Windows, "C:/x/bin", ""), "C:/x/lib/retroz/cores"));
}

TEST_CASE("core search paths: Windows has no system locations") {
    const auto paths = platform::coreSearchPaths(Os::Windows, "C:/Games/retroZ",
                                                 "C:/Users/u/AppData/Roaming/retroZ/retroZ");
    REQUIRE(paths.size() == 2);
    CHECK(paths[0] == fs::path("C:/Users/u/AppData/Roaming/retroZ/retroZ/cores"));
    CHECK(paths[1] == fs::path("C:/Games/retroZ/cores"));
}

TEST_CASE("core search paths: macOS bundle uses Contents/PlugIns/cores") {
    const auto paths =
        platform::coreSearchPaths(Os::MacOS, "/Applications/retroZ.app/Contents/Resources/",
                                  "/Users/u/Library/Application Support/retroZ");
    REQUIRE(paths.size() >= 2);
    CHECK(paths[0] == fs::path("/Users/u/Library/Application Support/retroZ/cores"));
    CHECK(paths[1] == fs::path("/Applications/retroZ.app/Contents/PlugIns/cores"));
    CHECK_FALSE(contains(paths, "/usr/lib/libretro"));
}

TEST_CASE("core search paths: macOS outside a bundle uses <exeDir>/cores") {
    const auto paths = platform::coreSearchPaths(Os::MacOS, "/Users/u/retroZ/build/", "");
    REQUIRE(paths.size() == 1);
    CHECK(paths[0] == fs::path("/Users/u/retroZ/build/cores"));
}

TEST_CASE("core search paths skip empty directories and remove duplicates") {
    CHECK(platform::coreSearchPaths(Os::Windows, "", "").empty());

    const auto paths = platform::coreSearchPaths(Os::Windows, "C:/same", "C:/same/");
    CHECK(paths.size() == 1);
}

TEST_CASE("executable directory is known and exists") {
    const auto dir = platform::executableDir();
    REQUIRE_FALSE(dir.empty());
    CHECK(fs::is_directory(dir));
}

TEST_CASE("fileInfo describes files without opening them") {
    const retroz::test::TempDir dir;
    std::ofstream(dir / "five.bin") << "12345";
    const auto file = platform::fileInfo(dir / "five.bin");
    REQUIRE(file);
    CHECK_FALSE(file->directory);
    CHECK(file->size == 5);
    CHECK(file->modified > 1'700'000'000);
    CHECK(file->modified < 10'000'000'000);
    CHECK(file->local);
    const auto folder = platform::fileInfo(dir.path());
    REQUIRE(folder);
    CHECK(folder->directory);
    CHECK_FALSE(platform::fileInfo(dir / "missing"));
}

TEST_CASE("files on this computer can be read while downloads are off") {
    const retroz::test::TempDir dir;
    std::ofstream(dir / "a") << "a";
    const platform::NoDownloads guard;
    const platform::NoDownloads nested;
    CHECK(std::ifstream(dir / "a").get() == 'a');
}
