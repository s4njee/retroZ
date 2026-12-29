// Hotkeys, speed control, rewind and snapshots (M5).
#include "TestUtil.h"
#include "app/Pacing.h"
#include "app/Speed.h"
#include "emu/Rewind.h"
#include "emu/Session.h"
#include "emu/Snapshot.h"
#include "input/Hotkeys.h"
#include "util/File.h"
#include "util/Png.h"

#include <doctest.h>

TEST_CASE("presentation meter counts a missed interval separately from a repeated core frame") {
    retroz::PresentMeter meter;
    constexpr std::uint64_t second = 1'000'000'000;
    CHECK_FALSE(meter.sample(1, 1.0, true));
    CHECK_FALSE(meter.sample(2 * second + 1, 1.0, false));
    for (std::uint64_t i = 3; i < 60; ++i) {
        CHECK_FALSE(meter.sample(i * second + 1, 1.0, true));
    }
    const auto timing = meter.sample(60 * second + 1, 1.0, true);
    REQUIRE(timing);
    CHECK(timing->swaps == 59);
    CHECK(timing->estimatedMisses == 1);
    CHECK(timing->repeatedFrames == 1);
    CHECK(timing->maxIntervalNs == 2 * second);
    CHECK(timing->durationNs == 60 * second);
    meter.reset();
    CHECK_FALSE(meter.sample(100 * second, 1.0, true));
}

#include <set>

namespace emu = retroz::emu;
using retroz::config::Hotkey;
using retroz::input::Binding;
using retroz::test::bytes;
using retroz::test::TempDir;

TEST_CASE("hotkeys fire once per press, and keys held through the GUI wait for release") {
    auto bindings = retroz::config::defaultHotkeys();
    bindings[static_cast<std::size_t>(Hotkey::SaveState)] = Binding::key(59);
    bindings[static_cast<std::size_t>(Hotkey::Rewind)] = Binding::button(0, 4);
    std::set<std::pair<int, int>> down; // (kind, code)
    const auto held = [&](const Binding& b) {
        return down.contains({static_cast<int>(b.kind), b.code});
    };
    retroz::input::HotkeyState hk;
    const Binding none{};

    down.insert({static_cast<int>(Binding::Kind::Key), 59});
    hk.update(bindings, none, held);
    CHECK(hk.pressed(Hotkey::SaveState));
    hk.update(bindings, none, held);
    CHECK_FALSE(hk.pressed(Hotkey::SaveState));
    CHECK(hk.held(Hotkey::SaveState));

    hk.swallowHeld(); // the GUI opened and closed with the key still down
    down.clear();
    hk.update(bindings, none, held);
    down.insert({static_cast<int>(Binding::Kind::Key), 59});
    hk.update(bindings, none, held);
    CHECK(hk.pressed(Hotkey::SaveState));

    // A hotkey-enable button gates pad hotkeys, not keyboard ones.
    const Binding enable = Binding::button(0, 9);
    down.insert({static_cast<int>(Binding::Kind::PadButton), 4});
    hk.update(bindings, enable, held);
    CHECK_FALSE(hk.held(Hotkey::Rewind));
    CHECK(hk.held(Hotkey::SaveState));
    down.insert({static_cast<int>(Binding::Kind::PadButton), 9});
    hk.update(bindings, enable, held);
    CHECK(hk.pressed(Hotkey::Rewind));
}

TEST_CASE("speed plans follow ZSNES's ratios and precedence") {
    retroz::config::Settings::Speed s; // ffRatio 8, sdRatio 0, emuSpeed 29
    CHECK(retroz::speedPlan(s, false, false).normal());
    CHECK(retroz::speedPlan(s, true, false).framesPerDraw == 10);
    CHECK(retroz::speedPlan(s, false, true).drawsPerFrame == 2);
    CHECK(retroz::speedPlan(s, true, true).framesPerDraw == 10); // fast forward wins
    s.emuSpeed = 0;
    CHECK(retroz::speedPlan(s, false, false).drawsPerFrame == 30);
    s.emuSpeed = 58;
    CHECK(retroz::speedPlan(s, false, false).framesPerDraw == 30);
    s.emuSpeed = 31;
    CHECK(retroz::speedPlan(s, false, false).factor() == 3.0);

    retroz::FrameStepper stepper;
    const retroz::SpeedPlan third{1, 3};
    CHECK(stepper.next(third) == 1);
    CHECK(stepper.next(third) == 0);
    CHECK(stepper.next(third) == 0);
    CHECK(stepper.next(third) == 1);
    CHECK(stepper.next({4, 1}) == 4);
}

namespace {

struct RewindGame {
    TempDir dir;
    std::filesystem::path rom = dir / "Game.rztest";
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    emu::Rewind rewind;
    RewindGame() {
        REQUIRE(retroz::file::writeAtomic(rom, bytes("seed")).empty());
        REQUIRE(session.load(RETROZ_TESTCORE_PATH, rom).empty());
    }
    // Runs `n` frames, returning the frame hash after each.
    std::vector<std::string> run(int n) {
        std::vector<std::string> hashes;
        for (int i = 0; i < n; ++i) {
            session.runFrame();
            rewind.frame(session);
            hashes.push_back(session.frameHash());
        }
        return hashes;
    }
};

} // namespace

TEST_CASE("rewind restores the newest state, and steps back again within an interval") {
    RewindGame g;
    g.rewind.configure(3, 4); // three states, one every 4 frames
    // States are taken after frames 1, 5, 9, 13 ... (the timer starts at 1).
    const auto hashes = g.run(14); // states after frames 5, 9, 13 survive
    CHECK(g.rewind.stored() == 3);

    REQUIRE(g.rewind.rewind(g.session)); // back to after frame 13
    g.session.runFrame();
    CHECK(g.session.frameHash() == hashes[13]); // frame 14 again

    REQUIRE(g.rewind.rewind(g.session)); // within the interval: after frame 9
    g.session.runFrame();
    CHECK(g.session.frameHash() == hashes[9]); // frame 10

    REQUIRE(g.rewind.rewind(g.session)); // the oldest: after frame 5
    g.session.runFrame();
    CHECK(g.session.frameHash() == hashes[5]);
    REQUIRE(g.rewind.rewind(g.session)); // can't go further back than the oldest
    g.session.runFrame();
    CHECK(g.session.frameHash() == hashes[5]);

    g.rewind.configure(0, 4);
    CHECK_FALSE(g.rewind.enabled());
    CHECK_FALSE(g.rewind.rewind(g.session));
}

TEST_CASE("rewind turns itself off for a game whose states are too big") {
    RewindGame g;
    g.rewind.configure(3, 4);
    g.rewind.setStateLimit(1); // the test core's states are bigger than a byte
    g.run(8);
    CHECK(g.rewind.tooBig());
    CHECK(g.rewind.stored() == 0);
    CHECK_FALSE(g.rewind.rewind(g.session));
    g.rewind.clear(); // a loaded state or a reset doesn't change that...
    CHECK(g.rewind.tooBig());
    g.rewind.newGame(); // ...a new game does
    CHECK_FALSE(g.rewind.tooBig());
}

TEST_CASE("snapshots take the first free ZSNES-style name, as PNG or BMP") {
    TempDir dir;
    retroz::video::Frame frame{
        3, 2, {0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0xFF102030u, 0xFFFFFFFFu, 0xFF000000u}};
    std::filesystem::path written;
    REQUIRE(
        emu::saveSnapshot(dir.path(), "/roms/Super Game (U).sfc", frame, true, &written).empty());
    CHECK(written.filename() == "Super Game (U)_00000.png");
    REQUIRE(
        emu::saveSnapshot(dir.path(), "/roms/Super Game (U).sfc", frame, true, &written).empty());
    CHECK(written.filename() == "Super Game (U)_00001.png");
    std::string error;
    const auto back = retroz::png::read(written, &error);
    REQUIRE_MESSAGE(back, error);
    CHECK(back->pixels == frame.pixels);

    REQUIRE(
        emu::saveSnapshot(dir.path(), "/roms/Super Game (U).sfc", frame, false, &written).empty());
    CHECK(written.filename() == "Super Game (U)_00000.bmp");
    const auto bmp = emu::encodeBmp(frame);
    REQUIRE(bmp.size() == 54u + 12u * 2u); // two rows of 9 bytes padded to 12
    CHECK(bmp[0] == 'B');
    CHECK(bmp[54] == 0x30); // bottom row first, blue first: 0x102030
    CHECK(bmp[55] == 0x20);
    CHECK(bmp[56] == 0x10);
    CHECK(bmp[54 + 12] == 0x00); // then the top row: red
    CHECK(bmp[54 + 12 + 2] == 0xFF);
}
