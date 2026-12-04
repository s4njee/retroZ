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
