#include "TestUtil.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <doctest.h>

#include <vector>

namespace systems = retroz::systems;
using retroz::platform::Os;
using retroz::test::TempDir;

TEST_CASE("SNES extensions map to SNES") {
    for (const char* ext : {"sfc", "smc", "swc", "fig"}) {
        const auto* s = systems::forExtension(ext);
        REQUIRE(s);
        CHECK(s->id == systems::SystemId::SNES);
    }
    CHECK(systems::forExtension("txt") == nullptr);
    CHECK(systems::forExtension("") == nullptr);
}

TEST_CASE("core file names follow libretro naming per OS") {
    CHECK(systems::coreFileName("snes9x", Os::Linux) == "snes9x_libretro.so");
    CHECK(systems::coreFileName("snes9x", Os::Windows) == "snes9x_libretro.dll");
    CHECK(systems::coreFileName("snes9x", Os::MacOS) == "snes9x_libretro.dylib");
}

TEST_CASE("findCore prefers the first core, then the first search path") {
    TempDir a;
    TempDir b;
    const auto* snes = systems::forExtension("sfc");
    REQUIRE(snes);
    const std::vector<std::filesystem::path> paths = {a.path(), b.path()};

    CHECK_FALSE(systems::findCore(*snes, paths, Os::Linux));

    REQUIRE(retroz::file::writeAtomic(b / "bsnes_libretro.so", {}).empty());
    CHECK(*systems::findCore(*snes, paths, Os::Linux) == b / "bsnes_libretro.so");

    REQUIRE(retroz::file::writeAtomic(b / "snes9x_libretro.so", {}).empty());
    CHECK(*systems::findCore(*snes, paths, Os::Linux) == b / "snes9x_libretro.so");

    REQUIRE(retroz::file::writeAtomic(a / "snes9x_libretro.so", {}).empty());
    CHECK(*systems::findCore(*snes, paths, Os::Linux) == a / "snes9x_libretro.so");
}
