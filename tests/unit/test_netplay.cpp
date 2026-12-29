#include "TestUtil.h"
#include "emu/Rollback.h"
#include "emu/Session.h"
#include "platform/Platform.h"
#include "systems/Systems.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <cstdio>
#include <filesystem>

namespace emu = retroz::emu;
namespace fs = std::filesystem;
using retroz::test::TempDir;

TEST_CASE("bundled cores: rollback savestate sizes and 95th percentile timings") {
    const auto* cores = SDL_getenv("RETROZ_CORES_DIR");
    const auto* roms = SDL_getenv("RETROZ_MOVIE_TEST_ROMS");
    if (!cores || !roms) return;
    struct Fixture {
        std::string_view core, rom, bios = {};
    };
    constexpr std::array fixtures{Fixture{"snes9x", "loop.sfc"},
                                  Fixture{"bsnes", "loop.sfc"},
                                  Fixture{"mesen", "loop.nes"},
                                  Fixture{"gambatte", "loop.gb"},
                                  Fixture{"mgba", "loop.gba"},
                                  Fixture{"melondsds", "loop.nds"},
                                  Fixture{"genesis_plus_gx", "loop.md"},
                                  Fixture{"genesis_plus_gx", "loop.sms"},
                                  Fixture{"genesis_plus_gx", "loop.gg"},
                                  Fixture{"genesis_plus_gx", "sega-cd.cue", "sega-cd-system"},
                                  Fixture{"picodrive", "loop.32x"},
                                  Fixture{"mednafen_pce", "loop.pce"},
                                  Fixture{"mednafen_pce", "loop.sgx"},
                                  Fixture{"mednafen_pce", "pce-cd.cue", "pce-cd-system"},
                                  Fixture{"mednafen_ngp", "loop.ngp"},
                                  Fixture{"mednafen_ngp", "loop.ngc"},
                                  Fixture{"mednafen_wswan", "loop.ws"},
                                  Fixture{"mednafen_wswan", "loop.wsc"},
                                  Fixture{"mednafen_vb", "loop.vb"},
                                  Fixture{"stella", "loop.a26"},
                                  Fixture{"prosystem", "loop.a78"},
                                  Fixture{"handy", "loop.lnx"}};
    for (const auto& fixture : fixtures) {
        CAPTURE(fixture.core);
        CAPTURE(fixture.rom);
        TempDir dir;
        const auto core = fs::path(cores) / retroz::systems::coreFileName(
                                                fixture.core, retroz::platform::currentOs());
        const auto rom = fs::path(roms) / fixture.rom;
        const auto system = fixture.bios.empty() ? dir / "system" : fs::path(roms) / fixture.bios;
        emu::Session session{{dir / "saves", system, dir / "tmp"}};
        session.setOptionOverride("melonds_jit_fast_memory", "disabled");
        emu::ContentSelection selection;
        const auto detect = emu::detectContent(rom, selection);
        REQUIRE_MESSAGE(detect.empty(), detect);
        const auto load = session.load(core, rom, &selection);
        REQUIRE_MESSAGE(load.empty(), load);
        for (int i = 0; i < 3; ++i) session.runNetplayFrame({}, true);
        const auto probe = emu::probeRollback(session);
        std::printf("rollback,%s,%s,%zu,%.3f,%.3f,%s\n", std::string(fixture.core).c_str(),
                    std::string(fixture.rom).c_str(), probe.bytes, probe.saveMs, probe.loadMs,
                    probe.eligible ? "eligible" : "unavailable");
        CHECK(probe.bytes == session.stateSize());
    }
}
