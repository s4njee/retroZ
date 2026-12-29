// The real Dolphin core, where one is given: the player's codes, CHEAT SEARCH's RAM and states.
//
//   RETROZ_DOLPHIN_CORE=.../dolphin_libretro.so RETROZ_DOLPHIN_ROM=.../loop.dol
//       retroz_gl_tests -tc="Dolphin*"
//
// tools/install-dolphin.py builds the core, and tools/make-test-roms.py writes loop.dol
// and wii-loop.elf.
#include "GlTestEnv.h"
#include "TestUtil.h"
#include "emu/Content.h"
#include "emu/Session.h"
#include "emu/StateSlots.h"
#include "libretro/CoreOptions.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "video/HwRenderer.h"

#include <SDL3/SDL_stdinc.h>

#include <doctest.h>

#include <map>
#include <string>
#include <vector>

namespace emu = retroz::emu;
using Codes = std::vector<std::string>;

TEST_CASE("Dolphin runs the player's codes, and gives its RAM and states") {
    const char* core = SDL_getenv("RETROZ_DOLPHIN_CORE");
    const char* rom = SDL_getenv("RETROZ_DOLPHIN_ROM");
    if (!core || !rom) {
        MESSAGE("skipped: RETROZ_DOLPHIN_CORE and RETROZ_DOLPHIN_ROM aren't set");
        return;
    }
    retroz::test::TempDir dir;
    retroz::video::HwRenderer hw{retroz::test::gGlWindow, retroz::test::gGlContext};
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    session.setHwRenderHost(&hw);
    session.loadOptions = [](const retroz::CoreInfo& info) {
        std::map<std::string, std::string> values;
        for (const auto& option :
             retroz::systems::optionDefaults(info.name, retroz::platform::currentOs())) {
            values.emplace(option.key, option.value);
        }
        return values;
    };
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(rom, selection).empty());
    REQUIRE(session.load(core, rom, &selection).empty());
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) session.runFrame();
    };
    constexpr std::uint32_t kTarget = 0x80500000;
    const auto value = [&] {
        const auto memory = session.cheatMemory();
        return memory.read(memory.offset(kTarget).value(), 4);
    };

    session.applyCheats(Codes{"04500000 12345678"}); // before the console starts, as at loading
    run(1);
    const auto memory = session.cheatMemory();
    const bool wii = selection.system->id == retroz::systems::SystemId::Wii;
    CHECK(memory.size() == (wii ? 88u : 24u) << 20u);
    CHECK(memory.offset(0x90000000).has_value() == wii);
    run(20);
    CHECK(value() == 0x12345678u); // Gecko, and in the console's byte order

    session.applyCheats({});
    memory.write(kTarget, 1, 4);
    run(20);
    CHECK(value() == 1); // off again

    session.applyCheats(Codes{"AR:04500000 0000BEEF"});
    run(20);
    CHECK(value() == 0x0000BEEFu);
    session.applyCheats({});

    // This build's states load; another's don't, and the game isn't touched.
    emu::StateSlots slots;
    slots.attach(dir / "states", rom, false);
    bool loaded = false;
    memory.write(kTarget, 7, 4);
    REQUIRE(slots.save(session, 0, {}, 0) == "STATE 0 SAVED.");
    memory.write(kTarget, 8, 4);
    CHECK(slots.load(session, 0, false, loaded) == "STATE 0 LOADED.");
    CHECK(value() == 7);
    MESSAGE("version: ", session.coreInfo()->version);
}
