// Data cores keep beside themselves but read from the system folder (emu/CoreAssets.h).
#include "TestUtil.h"
#include "emu/CoreAssets.h"
#include "util/File.h"

#include <doctest.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;
using retroz::emu::coreAssetsDir;
using retroz::emu::mirrorCoreAssets;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    REQUIRE(retroz::file::writeAtomic(path, bytes(text)).empty());
}

std::string read(const fs::path& path) {
    const auto data = retroz::file::readAll(path);
    return data ? std::string(data->begin(), data->end()) : std::string{};
}

} // namespace

TEST_CASE("Dolphin's Sys is copied from beside the core into the system folder once a version") {
    TempDir dir;
    const fs::path cores = dir / "cores";
    const fs::path core = cores / "dolphin_libretro.so";
    const fs::path system = dir / "system";
    write(core, "core");
    write(cores / "dolphin_libretro.json", R"({"commit": "a"})");
    write(cores / "dolphin-emu/Sys/GameSettings/GALE01.ini", "[Core]");
    write(cores / "dolphin-emu/Sys/Shaders/default_pre_post_process.glsl", "void main() {}");

    CHECK(coreAssetsDir(core) == cores);
    CHECK(mirrorCoreAssets(core, system).empty());
    CHECK(read(system / "dolphin-emu/Sys/GameSettings/GALE01.ini") == "[Core]");
    CHECK(fs::exists(system / "dolphin-emu/Sys/Shaders/default_pre_post_process.glsl"));

    // The same version again: left alone (a change made there survives).
    write(system / "dolphin-emu/Sys/GameSettings/GALE01.ini", "edited");
    CHECK(mirrorCoreAssets(core, system).empty());
    CHECK(read(system / "dolphin-emu/Sys/GameSettings/GALE01.ini") == "edited");

    // A new version replaces the copy entirely, removed files included.
    write(cores / "dolphin_libretro.json", R"({"commit": "b"})");
    fs::remove_all(cores / "dolphin-emu/Sys/Shaders");
    CHECK(mirrorCoreAssets(core, system).empty());
    CHECK(read(system / "dolphin-emu/Sys/GameSettings/GALE01.ini") == "[Core]");
    CHECK_FALSE(fs::exists(system / "dolphin-emu/Sys/Shaders"));
    CHECK_FALSE(fs::exists(system / "dolphin-emu/Sys.new"));

    // A file the player added (a GameCube IPL) survives the next version's copy.
    write(system / "dolphin-emu/Sys/GC/USA/IPL.bin", "ipl");
    write(cores / "dolphin_libretro.json", R"({"commit": "c"})");
    CHECK(mirrorCoreAssets(core, system).empty());
    CHECK(read(system / "dolphin-emu/Sys/GC/USA/IPL.bin") == "ipl");
    CHECK(read(system / "dolphin-emu/Sys/GameSettings/GALE01.ini") == "[Core]");
}

TEST_CASE("a Dolphin core installed from another commit than the pinned one is reported") {
    TempDir dir;
    const fs::path core = dir / "cores/dolphin_libretro.so";
    write(core, "core");
    CHECK(retroz::emu::staleDolphinWarning(core, "abc123").empty()); // no stamp: not ours
    write(dir / "cores/dolphin_libretro.json", R"({"tag": "2609b", "commit": "abc123"})");
    CHECK(retroz::emu::staleDolphinWarning(core, "abc123").empty());
    const auto warning = retroz::emu::staleDolphinWarning(core, "def456");
    CHECK(warning.find("abc123") != std::string::npos);
    CHECK(warning.find("install-dolphin.py") != std::string::npos);
    CHECK(retroz::emu::staleDolphinWarning(dir / "cores/snes9x_libretro.so", "def456").empty());
    // A nightly build is another version on purpose.
    write(dir / "cores/dolphin_libretro.json", R"({"nightly": true, "commit": "abc123"})");
    CHECK(retroz::emu::staleDolphinWarning(core, "def456").empty());
    // The build knows its checkout's pin.
    CHECK(retroz::emu::pinnedDolphinCommit().size() == 40);
}

TEST_CASE("PPSSPP uses matching system assets without removing custom fonts") {
    TempDir dir;
    const fs::path core = dir / "cores/ppsspp_libretro.dylib";
    const fs::path system = dir / "system";
    write(core, "core");
    write(dir / "cores/ppsspp_libretro.json", R"({"commit": "a"})");
    write(dir / "cores/PPSSPP/compat.ini", "first");
    REQUIRE(mirrorCoreAssets(core, system).empty());
    CHECK(read(system / "PPSSPP/compat.ini") == "first");
    write(system / "PPSSPP/flash0/font/custom.pgf", "custom");
    write(dir / "cores/PPSSPP/compat.ini", "second");
    write(dir / "cores/ppsspp_libretro.json", R"({"commit": "b"})");
    REQUIRE(mirrorCoreAssets(core, system).empty());
    CHECK(read(system / "PPSSPP/compat.ini") == "second");
    CHECK(read(system / "PPSSPP/flash0/font/custom.pgf") == "custom");
}

TEST_CASE("cores without data to mirror, or without it beside them, are left alone") {
    TempDir dir;
    const fs::path system = dir / "system";
    write(dir / "cores/snes9x_libretro.so", "core");
    write(dir / "cores/dolphin-emu/Sys/x.ini", "x"); // not snes9x's
    CHECK(mirrorCoreAssets(dir / "cores/snes9x_libretro.so", system).empty());
    write(dir / "bare/dolphin_libretro.so", "core"); // a Dolphin core without its data
    CHECK(mirrorCoreAssets(dir / "bare/dolphin_libretro.so", system).empty());
    CHECK_FALSE(fs::exists(system / "dolphin-emu"));
}
