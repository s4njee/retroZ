// The running game's hotkeys, states, speed and picker (app/InGame), through the test core.
#include "../testcore/services.h"
#include "TestUtil.h"
#include "app/InGame.h"
#include "emu/Session.h"
#include "util/File.h"

#include <doctest.h>

#include <chrono>
#include <cstring>
#include <set>
#include <thread>

using retroz::InGame;
using retroz::config::Hotkey;
using retroz::input::Binding;
using retroz::test::bytes;
using retroz::test::TempDir;
namespace emu = retroz::emu;

namespace {

struct Harness {
    TempDir dir;
    std::filesystem::path rom = dir / "Demo Game.rztest";
    retroz::config::Settings settings;
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    int loadWindows = 0, quits = 0, inputChanges = 0;
    bool backgroundStateFiles;
    InGame game{session,
                settings,
                {.openLoadWindow = [this] { ++loadWindows; },
                 .quit = [this] { ++quits; },
                 .inputChanged = [this] { ++inputChanges; },
                 .backgroundStateFiles = backgroundStateFiles}};
    std::set<int> keys; // held keyboard scancodes
    std::uint64_t clockNs = 1;

    explicit Harness(bool load = true, bool asyncStates = false)
        : backgroundStateFiles(asyncStates) {
        settings.paths.states = (dir / "states").string();
        settings.paths.screenshots = (dir / "shots").string();
        settings.options.showRomInfo = false;
        REQUIRE(retroz::file::writeAtomic(rom, bytes("seed")).empty());
        if (load) start();
    }
    void start() {
        REQUIRE(session.load(RETROZ_TESTCORE_PATH, rom).empty());
        game.gameLoaded(rom, nullptr);
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            clockNs += 16'666'667;
            game.frame(
                [this](const Binding& b) {
                    return b.kind == Binding::Kind::Key && keys.contains(b.code);
                },
                clockNs, 1000);
        }
    }
    // Presses and releases a hotkey's key.
    void press(Hotkey h) {
        const int code = settings.hotkeys[static_cast<std::size_t>(h)].code;
        keys.insert(code);
        step();
        keys.erase(code);
        step();
    }
    testcore_services services() const {
        testcore_services s{};
        const auto memory = session.memory(TESTCORE_SERVICES);
        REQUIRE(memory.size() == sizeof(s));
        std::memcpy(&s, memory.data(), sizeof(s));
        return s;
    }
    void bind(Hotkey h, int scancode) {
        settings.hotkeys[static_cast<std::size_t>(h)] = Binding::key(scancode);
    }
    std::vector<std::uint8_t> coreState() {
        std::vector<std::uint8_t> state;
        REQUIRE(session.serializeState(state).empty());
        return state;
    }
    void finishStateFiles() {
        using namespace std::chrono_literals;
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while ((game.stateSavePending() || game.stateLoadPending()) &&
               std::chrono::steady_clock::now() < deadline) {
            game.pollStateFiles();
            std::this_thread::sleep_for(1ms);
        }
        REQUIRE_FALSE(game.stateSavePending());
        REQUIRE_FALSE(game.stateLoadPending());
    }
};

} // namespace

TEST_CASE("F2 saves and F4 loads the current state, with ZSNES's messages") {
    Harness h;
    h.step(5);
    h.press(Hotkey::SaveState);
    CHECK(h.game.osd().message() == "STATE 0 SAVED.");
    const auto savedAt = h.session.frameCount();
    h.step(10);
    h.press(Hotkey::LoadState);
    CHECK(h.game.osd().message() == "STATE 0 LOADED.");
    CHECK(h.session.frameCount() > savedAt); // frame counts keep going; the game state doesn't
}

TEST_CASE("a background load waits for the queued slot write and can be cancelled") {
    Harness h(true, true);
    h.settings.saves.autoIncrementSlot = true;
    h.step(5);
    const auto saved = h.coreState();
    h.game.saveState(1000);
    REQUIRE(h.game.stateSavePending());
    CHECK(h.game.slot() == 1);
    h.step(10);
    REQUIRE(h.coreState() != saved);
    h.game.loadState();
    REQUIRE(h.game.stateLoadPending());
    CHECK(h.game.osd().message() == "WAITING FOR STATE SAVE. ESC CANCELS.");
    h.game.setSlot(7);
    const auto before = h.session.frameCount();
    h.step(3);
    CHECK(h.session.frameCount() == before);
    h.finishStateFiles();
    CHECK(h.game.osd().message() == "STATE 1 LOADED.");
    CHECK(h.game.slot() == 7);
    CHECK(h.coreState() == saved);

    h.step(10);
    const auto advanced = h.coreState();
    h.game.setSlot(1);
    h.game.loadState();
    REQUIRE(h.game.cancelStateLoad());
    CHECK_FALSE(h.game.stateLoadPending());
    h.game.pollStateFiles();
    CHECK(h.game.osd().message() == "STATE LOAD CANCELED.");
    CHECK(h.coreState() == advanced);
}

TEST_CASE("a failed background write leaves a later slot choice and skips its queued load") {
    Harness h(true, true);
    h.settings.saves.autoIncrementSlot = true;
    h.step(5);
    REQUIRE(std::filesystem::create_directories(h.game.slots().path(1)));
    h.game.saveState(1000);
    REQUIRE(h.game.stateSavePending());
    REQUIRE(h.game.slot() == 1);
    h.game.loadState();
    REQUIRE(h.game.stateLoadPending());
    h.game.setSlot(7);
    h.finishStateFiles();
    CHECK(h.game.osd().message() == "UNABLE TO SAVE.");
    CHECK(h.game.slot() == 7);
    CHECK(std::filesystem::is_directory(h.game.slots().path(1)));
}

TEST_CASE("background startup restores the automatic state and selects the latest manual slot") {
    Harness h(true, true);
    h.settings.saves.autoState = true;
    h.settings.saves.startAtLatest = true;
    h.step(5);
    h.game.setSlot(8);
    h.game.saveState(1000);
    h.finishStateFiles();
    h.step(5);
    const auto saved = h.coreState();
    REQUIRE(h.game.requestAutoState(1001));
    REQUIRE(h.game.stateSavePending());
    h.finishStateFiles();
    CHECK(h.game.osd().message() == "STATE AUTO SAVED.");
    const auto automatic = h.game.slots().path(emu::kAutoState);
    const auto savedBytes = retroz::file::readAll(automatic);
    REQUIRE(savedBytes);

    h.game.beforeUnload(1002);
    REQUIRE(h.session.unload().empty());
    h.start();
    REQUIRE(h.game.stateLoadPending());
    h.game.saveState(1002);
    h.game.loadState();
    CHECK_FALSE(h.game.stateSavePending());
    CHECK(h.game.osd().message() == "CHECKING STATES. ESC CANCELS.");
    h.step(3);
    CHECK(h.session.frameCount() == 0);
    REQUIRE(h.game.cancelStateLoad());
    REQUIRE(h.game.requestAutoState(1003));
    CHECK_FALSE(h.game.stateSavePending());
    h.game.beforeUnload(1004);
    REQUIRE(h.session.unload().empty());
    CHECK(retroz::file::readAll(automatic) == savedBytes);

    h.start();
    REQUIRE(h.game.stateLoadPending());
    h.finishStateFiles();
    CHECK(h.game.slot() == 8);
    CHECK(h.game.osd().message() == "STATE AUTO LOADED.");
    CHECK(h.coreState() == saved);
}

TEST_CASE("slot hotkeys keep the slot level and say which slot is selected") {
    Harness h;
    h.bind(Hotkey::Slot3, 32);
    h.bind(Hotkey::SlotUp, 33);
    h.bind(Hotkey::SlotDown, 34);
    h.game.setSlot(42);
    h.press(Hotkey::Slot3);
    CHECK(h.game.slot() == 43);
    CHECK(h.game.osd().message() == "STATE SLOT 43 SELECTED");
    h.game.setSlot(99);
    h.press(Hotkey::SlotUp);
    CHECK(h.game.slot() == 0);
    CHECK(h.game.osd().message() == "STATE SLOT 00 SELECTED");
    h.press(Hotkey::SlotDown);
    CHECK(h.game.slot() == 99);
}

TEST_CASE("pause stops emulation; frame advance steps one frame") {
    Harness h;
    h.bind(Hotkey::FrameAdvance, 33);
    h.press(Hotkey::Pause);
    const auto at = h.session.frameCount();
    h.step(10);
    CHECK(h.session.frameCount() == at);
    CHECK(h.game.muted());
    h.press(Hotkey::FrameAdvance);
    CHECK(h.session.frameCount() == at + 1);
    h.press(Hotkey::Pause);
    h.step(3);
    CHECK(h.session.frameCount() == at + 1 + 5); // press and release frames, plus three
}

TEST_CASE("fast forward runs FFRatio+2 frames per frame shown and tells the core") {
    Harness h;
    std::vector<bool> mutedDuringAudio;
    h.session.audioSink = [&](const std::int16_t*, std::size_t) {
        mutedDuringAudio.push_back(h.game.muted());
    };
    const int ff = h.settings.hotkeys[static_cast<std::size_t>(Hotkey::FastForward)].code;
    const auto at = h.session.frameCount();
    h.keys.insert(ff);
    h.step(3);
    CHECK(h.session.frameCount() == at + 30);
    CHECK(h.game.muted());
    REQUIRE_FALSE(mutedDuringAudio.empty());
    CHECK(mutedDuringAudio.front());
    h.keys.erase(ff);
    h.step(1);
    CHECK(h.session.frameCount() == at + 31);
    CHECK_FALSE(h.game.muted());
    CHECK_FALSE(mutedDuringAudio.back());

    h.settings.speed.ffToggle = true; // TOGGLED FFWD/SLWDWN
    h.press(Hotkey::FastForward);
    const auto toggledAt = h.session.frameCount();
    h.step(2);
    CHECK(h.session.frameCount() == toggledAt + 20);
}

TEST_CASE("gamma hotkeys change the filter immediately and clamp at ZSNES's bounds") {
    Harness h;
    h.bind(Hotkey::GammaUp, 101);
    h.bind(Hotkey::GammaDown, 102);
    h.press(Hotkey::GammaDown);
    CHECK(h.settings.video.effects.gamma == 0);
    h.press(Hotkey::GammaUp);
    CHECK(h.settings.video.effects.gamma == 1);
    CHECK(h.game.osd().message() == "GAMMA LEVEL:  1");
    h.settings.video.effects.gamma = 15;
    h.press(Hotkey::GammaUp);
    CHECK(h.settings.video.effects.gamma == 15);
}

TEST_CASE("the F3 picker pauses the game, moves through slots and closes on Enter") {
    Harness h;
    h.game.setSlot(5);
    h.press(Hotkey::SaveState);
    h.press(Hotkey::PickState);
    REQUIRE(h.game.pickerOpen());
    const auto at = h.session.frameCount();
    h.step(5);
    CHECK(h.session.frameCount() == at);
    h.game.pickerKey(InGame::PickerKey::Right);
    CHECK(h.game.slot() == 6);
    h.game.pickerKey(InGame::PickerKey::Up); // level 0 -> 9
    CHECK(h.game.slot() == 96);
    h.game.pickerDigit(5);
    h.game.pickerKey(InGame::PickerKey::Down);
    CHECK(h.game.slot() == 5);
    retroz::video::Frame overlay;
    CHECK(h.game.renderOverlay(overlay, 0, 0, 0));
    h.game.pickerKey(InGame::PickerKey::Enter);
    CHECK_FALSE(h.game.pickerOpen());
}

TEST_CASE("AUTO STATE SAVE/LOAD saves on unload and restores on the next load") {
    Harness h;
    h.settings.saves.autoState = true;
    h.step(20);
    h.game.beforeUnload(1000);
    h.session.unload();
    CHECK(std::filesystem::exists(h.dir / "states" / "Demo Game.zss"));
    h.start();
    CHECK(h.game.osd().message() == "STATE AUTO LOADED.");
}

TEST_CASE("snapshot, volume, swap and quick keys") {
    Harness h;
    h.bind(Hotkey::Snapshot, 40);
    h.bind(Hotkey::VolumeUp, 41);
    h.bind(Hotkey::SwapPlayers, 42);
    h.bind(Hotkey::QuickLoad, 43);
    h.bind(Hotkey::QuickExit, 44);
    h.step(3);
    h.press(Hotkey::Snapshot);
    CHECK(h.game.osd().message() == "SNAPSHOT SAVED.");
    CHECK(std::filesystem::exists(h.dir / "shots" / "Demo Game_00000.png"));
    h.settings.sound.volume = 99;
    h.press(Hotkey::VolumeUp);
    h.press(Hotkey::VolumeUp);
    CHECK(h.settings.sound.volume == 100);
    CHECK(h.game.osd().message() == "VOLUME LEVEL : 100");
    h.press(Hotkey::SwapPlayers);
    CHECK(h.settings.input.swap12and34);
    CHECK(h.inputChanges == 1);
    h.press(Hotkey::QuickLoad);
    h.press(Hotkey::QuickExit);
    CHECK(h.loadWindows == 1);
    CHECK(h.quits == 1);
}

TEST_CASE("rewind needs a rewind key, as in ZSNES") {
    Harness h;
    h.settings.saves.rewindStates = 4;
    h.settings.saves.rewindFrames = 1; // 12 frames
    h.game.settingsChanged();
    h.step(30);
    CHECK(h.game.rewind().stored() == 0); // no key bound: nothing kept
    h.bind(Hotkey::Rewind, 45);
    h.step(30);
    CHECK(h.game.rewind().stored() >= 2);
    h.settings.saves.pauseAfterRewind = true;
    h.press(Hotkey::Rewind);
    CHECK(h.game.paused());
}

TEST_CASE("SHOW ROM INFO ON LOAD shows four lines with the core and CRC32") {
    Harness h(false);
    h.settings.options.showRomInfo = true;
    h.start();
    CHECK(h.game.osd().hasMessage());
    retroz::video::Frame overlay;
    CHECK(h.game.renderOverlay(overlay, 0, 0, 0));
}

TEST_CASE("cheats: codes reach the core, RAM cheats are written each frame, .cht round-trips") {
    Harness h;
    auto& cheats = h.game.cheats();
    cheats.push_back({"Lives", "C2A6-D4DD", true});
    emu::Cheat ram;
    ram.ram = true;
    ram.address = 8;
    ram.value = 0x42;
    cheats.push_back(ram);
    h.game.cheatsChanged();
    const auto memory = h.session.memory(RETRO_MEMORY_SYSTEM_RAM);
    REQUIRE(memory.size() == 256);
    CHECK(memory[1] == 1); // one code set
    CHECK(std::string(reinterpret_cast<const char*>(&memory[16])) == "C2A6-D4DD");
    memory[8] = 0;
    h.step();
    CHECK(memory[8] == 0x42);

    REQUIRE(h.game.saveCheatFile());
    CHECK(std::filesystem::exists(h.game.cheatFile()));
    CHECK(h.game.cheatFile().filename() == "Demo Game.cht");
    cheats.clear();
    h.game.cheatsChanged();
    CHECK(memory[1] == 0);
    REQUIRE(h.game.loadCheatFile());
    CHECK(h.game.cheats().size() == 2);
    CHECK(memory[1] == 1);

    // AUTO-LOAD .CHT FILE AT GAME LOAD.
    h.settings.cheats.autoLoad = true;
    h.game.beforeUnload(0);
    h.session.unload();
    h.start();
    CHECK(h.game.cheats().size() == 2);
}

TEST_CASE("cheat search snapshots RAM when the game resumes after a search") {
    Harness h;
    auto& search = h.game.cheatSearch();
    search.start(h.game.cheatMemory(), 1);
    search.searchCompare(h.game.cheatMemory(), emu::CheatSearch::Compare::Equal);
    REQUIRE(search.snapshotPending());
    h.step(3); // byte 0 counts frames
    h.game.resumed();
    CHECK_FALSE(search.snapshotPending());
    CHECK(search.previous(0) == h.game.cheatMemory().byte(0));
}

TEST_CASE("disc shortcuts open the tray and change discs, with messages") {
    Harness h;
    REQUIRE(h.session.discCount() == 3);
    CHECK(h.session.discLabel(1) == "Disc Two");
    h.bind(Hotkey::DiscEject, 50);
    h.bind(Hotkey::DiscNext, 51);
    h.bind(Hotkey::DiscPrevious, 52);
    h.press(Hotkey::DiscNext); // the tray opens and closes around the change
    CHECK(h.session.discIndex() == 1);
    CHECK_FALSE(h.session.trayOpen());
    CHECK(h.game.osd().message() == "DISC 2 OF 3 INSERTED.");
    h.press(Hotkey::DiscPrevious);
    h.press(Hotkey::DiscPrevious);
    CHECK(h.session.discIndex() == 2); // wraps
    h.press(Hotkey::DiscEject);
    CHECK(h.session.trayOpen());
    CHECK(h.game.osd().message() == "DISC TRAY OPEN.");
    h.press(Hotkey::DiscNext);
    CHECK(h.session.discIndex() == 0);
    CHECK(h.session.trayOpen()); // left as it was
    h.press(Hotkey::DiscEject);
    CHECK(h.game.osd().message() == "DISC TRAY CLOSED.");
}

TEST_CASE("auto-patching says what it did when the game starts") {
    Harness h(false);
    h.session.setAutoPatch(true);
    // IPS: "seed" becomes "SEED".
    REQUIRE(retroz::file::writeAtomic(h.dir / "Demo Game.ips",
                                      bytes(std::string("PATCH\0\0\0\0\x04SEEDEOF", 17)))
                .empty());
    h.start();
    CHECK(h.session.content().patched());
    CHECK(h.game.osd().message() == "IPS PATCH APPLIED.");

    // A broken patch: the game loads unpatched, and the message says so even after an
    // auto-loaded state's message.
    h.game.beforeUnload(0);
    h.session.unload();
    REQUIRE(retroz::file::writeAtomic(h.dir / "Demo Game.ips", bytes("PATCH\0\0")).empty());
    h.start();
    CHECK_FALSE(h.session.content().patched());
    CHECK(h.game.osd().message() == "IPS PATCH IS DAMAGED.");

    emu::Content c;
    c.patchName = "Pack.zip/Game.bps";
    c.patchStatus = emu::PatchStatus::WrongGame;
    CHECK(InGame::patchMessage(c) == "BPS PATCH IS FOR ANOTHER ROM.");
    c.patchStatus.reset();
    CHECK(InGame::patchMessage(c).empty());
}

TEST_CASE("GAME FOCUS turns every other hotkey off until it is pressed again") {
    Harness h(false);
    h.session.setOptionOverride("testcore_services", "enabled");
    h.start();
    h.press(Hotkey::GameFocus);
    CHECK(h.game.gameFocus());
    CHECK(h.game.osd().message() == "GAME FOCUS ON. SCR TURNS IT OFF.");
    h.press(Hotkey::Pause);
    CHECK_FALSE(h.game.paused());
    const auto at = h.session.frameCount();
    h.keys.insert(h.settings.hotkeys[static_cast<std::size_t>(Hotkey::FastForward)].code);
    h.step(3);
    CHECK(h.session.frameCount() == at + 3); // normal speed

    h.session.keyEvent(true, RETROK_p, 'p', 0);
    CHECK(h.services().keys_down == 1);
    const int focus = h.settings.hotkeys[static_cast<std::size_t>(Hotkey::GameFocus)].code;
    h.keys.insert(focus);
    h.step();
    CHECK_FALSE(h.game.gameFocus());
    CHECK(h.game.osd().message() == "GAME FOCUS OFF.");
    CHECK(h.services().keys_down == 0); // the core isn't left with a key stuck down
    h.keys.erase(focus);
    h.press(Hotkey::Pause);
    CHECK(h.game.paused());
}

TEST_CASE("GAME FOCUS ends with the game, or when its key is unbound") {
    Harness h;
    h.press(Hotkey::GameFocus);
    REQUIRE(h.game.gameFocus());
    h.game.resumed();
    CHECK(h.game.gameFocus()); // opening the GUI doesn't end it
    h.settings.hotkeys[static_cast<std::size_t>(Hotkey::GameFocus)] = {};
    h.game.resumed();
    CHECK_FALSE(h.game.gameFocus());

    h.bind(Hotkey::GameFocus, 71);
    h.press(Hotkey::GameFocus);
    REQUIRE(h.game.gameFocus());
    h.start();
    CHECK_FALSE(h.game.gameFocus());
}

TEST_CASE("the core is told the speed it runs at and the time its frames take") {
    Harness h(false);
    h.session.setOptionOverride("testcore_services", "enabled");
    h.start();
    h.step(2);
    CHECK(h.services().throttle_mode == RETRO_THROTTLE_NONE);
    CHECK(h.services().frame_usec == 16'666); // measured, from step()'s clock
    h.clockNs += 5'000'000;
    h.step();
    CHECK(h.services().frame_usec == 21'666);
    h.clockNs += 900'000'000; // a stall isn't the game's time
    h.step();
    CHECK(h.services().frame_usec == TESTCORE_FRAME_USEC);
    h.step();
    h.game.resumed();
    h.step();
    CHECK(h.services().frame_usec == TESTCORE_FRAME_USEC);

    const int ff = h.settings.hotkeys[static_cast<std::size_t>(Hotkey::FastForward)].code;
    h.keys.insert(ff);
    h.step(2);
    CHECK(h.services().throttle_mode == RETRO_THROTTLE_FAST_FORWARD);
    CHECK(h.services().throttle_rate == doctest::Approx(600.0));
    CHECK(h.services().frame_usec == TESTCORE_FRAME_USEC);
    h.keys.erase(ff);
    h.settings.speed.emuSpeed = 28; // half speed
    h.step(2);
    CHECK(h.services().throttle_mode == RETRO_THROTTLE_SLOW_MOTION);
    CHECK(h.services().throttle_rate == doctest::Approx(30.0));
    h.settings.speed.emuSpeed = 29;
    h.bind(Hotkey::FrameAdvance, 33);
    h.press(Hotkey::Pause);
    h.press(Hotkey::FrameAdvance);
    CHECK(h.services().throttle_mode == RETRO_THROTTLE_FRAME_STEPPING);
    CHECK(h.services().throttle_rate == 0.0f);
}
