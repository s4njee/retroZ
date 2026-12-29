// Savestate files and slots (M5), through the in-tree test core.
#include "TestUtil.h"
#include "emu/SaveState.h"
#include "emu/Session.h"
#include "emu/StateSlots.h"
#include "util/File.h"

#include <doctest.h>

#include <chrono>
#include <cstring>
#include <thread>

namespace emu = retroz::emu;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

const std::filesystem::path kTestCore = RETROZ_TESTCORE_PATH;

struct Game {
    TempDir dir;
    std::filesystem::path rom = dir / "Sample Game.rztest";
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    emu::StateSlots slots;

    Game() {
        REQUIRE(retroz::file::writeAtomic(rom, bytes("seed bytes")).empty());
        REQUIRE(session.load(kTestCore, rom).empty());
        slots.attach(dir / "states", rom, false);
    }
    void run(int frames) {
        for (int i = 0; i < frames; ++i) session.runFrame();
    }
};

std::uint32_t sramCounter(emu::Session& session) {
    const auto sram = session.memory(RETRO_MEMORY_SAVE_RAM);
    REQUIRE(sram.size() >= 4);
    std::uint32_t v = 0;
    std::memcpy(&v, sram.data(), 4);
    return v;
}

} // namespace

TEST_CASE("state files are named like ZSNES's") {
    CHECK(emu::stateExtension(0) == "zst");
    CHECK(emu::stateExtension(1) == "zs1");
    CHECK(emu::stateExtension(9) == "zs9");
    CHECK(emu::stateExtension(10) == "z10");
    CHECK(emu::stateExtension(99) == "z99");
    CHECK(emu::stateExtension(emu::kAutoState) == "zss");
    CHECK(emu::statePath("/s", "/roms/Game (U).sfc", 12) ==
          std::filesystem::path("/s/Game (U).z12"));
    CHECK(emu::stateMessage("STATE ", 7, " SAVED.") == "STATE 7 SAVED.");
    CHECK(emu::stateMessage("STATE ", emu::kAutoState, " LOADED.") == "STATE AUTO LOADED.");
}

TEST_CASE("state files round-trip and reject damage") {
    emu::StateInfo info;
    info.coreName = "Snes9x";
    info.coreVersion = "1.62";
    info.timestamp = 1'700'000'000;
    info.thumbnail.width = 2;
    info.thumbnail.height = 1;
    info.thumbnail.pixels = {0xFF102030u, 0xFFA0B0C0u};
    const auto payload = bytes("core state");
    const auto file = emu::encodeState(info, payload);

    std::string error;
    const auto decoded = emu::decodeState(file, error);
    REQUIRE_MESSAGE(decoded, error);
    CHECK(decoded->info.coreName == "Snes9x");
    CHECK(decoded->info.coreVersion == "1.62");
    CHECK(decoded->info.timestamp == 1'700'000'000);
    CHECK(decoded->info.thumbnail.pixels == info.thumbnail.pixels);
    CHECK(decoded->payload == payload);

    for (std::size_t size = 0; size < file.size(); ++size) {
        CHECK_FALSE(emu::decodeState(std::span(file).first(size), error));
    }
    auto bad = file;
    bad[0] = 'X';
    CHECK_FALSE(emu::decodeState(bad, error));
    CHECK(error == "not a retroZ savestate");
    bad = file;
    bad[8] = 99; // format version
    CHECK_FALSE(emu::decodeState(bad, error));
}

TEST_CASE("large state payloads deflate and thumbnails remain available") {
    emu::StateInfo info;
    info.coreName = "Flycast";
    info.thumbnail = {1, 1, {0xFF102030u}};
    const std::vector<std::uint8_t> payload(8 * 1024 * 1024, 0x56);
    auto file = emu::encodeState(info, payload);
    REQUIRE(file.size() < payload.size() / 32);
    CHECK(file[8] == 2);
    CHECK(emu::stateThumbnail(file).pixels == info.thumbnail.pixels);

    std::string error;
    const auto decoded = emu::decodeState(file, error);
    REQUIRE_MESSAGE(decoded, error);
    CHECK(decoded->payload == payload);
    file.back() ^= 1;
    CHECK_FALSE(emu::decodeState(file, error));
    CHECK(error == "damaged deflated savestate");
}

TEST_CASE("thumbnails average like ZSNES's CapturePicture") {
    retroz::video::Frame game;
    game.width = 256;
    game.height = 224;
    game.pixels.assign(256u * 224u, 0xFF000000u);
    // Pixel (4, 4) of the thumbnail averages (16,16), (18,16), (16,17) and (18,17).
    game.pixels[16u * 256 + 16] = 0xFFFFFFFFu;
    game.pixels[16u * 256 + 18] = 0xFFFFFFFFu;
    game.pixels[17u * 256 + 16] = 0xFF808080u;
    const auto thumb = emu::captureThumbnail(game);
    REQUIRE(thumb.width == emu::kThumbnailWidth);
    REQUIRE(thumb.height == emu::kThumbnailHeight);
    // ((FF>>1)+(FF>>1))=FE on line 1, (80>>1)=40 on line 2, then (FE>>1)+(40>>1)=7F+20.
    CHECK(thumb.at(4, 4) == 0xFF9F9F9Fu);
    CHECK(thumb.at(0, 0) == 0xFF000000u);
    CHECK(emu::captureThumbnail({}).pixels.empty());
}

TEST_CASE("states save and load the game through the core") {
    Game g;
    g.run(10);
    const auto counter = g.session.frameCount();
    CHECK(g.slots.saveCurrent(g.session, g.session.frame(), 42, false) == "STATE 0 SAVED.");
    CHECK(g.slots.exists(0));
    const auto hashAtSave = g.session.frameHash();
    g.run(1);
    const auto nextAfterSave = g.session.frameHash();
    g.run(20);

    bool loaded = false;
    CHECK(g.slots.loadCurrent(g.session, false, loaded) == "STATE 0 LOADED.");
    CHECK(loaded);
    g.run(1);
    CHECK(g.session.frameHash() == nextAfterSave); // same frame as right after saving
    CHECK(hashAtSave != nextAfterSave);
    CHECK(counter == 10);

    const auto thumb = g.slots.thumbnail(0);
    CHECK(thumb.width == emu::kThumbnailWidth);

    CHECK(g.slots.load(g.session, 5, false, loaded) == "UNABLE TO LOAD STATE 5.");
    CHECK_FALSE(loaded);
    REQUIRE(
        retroz::file::writeAtomic(g.slots.path(6), bytes("ZSNES Save State File V143")).empty());
    CHECK(g.slots.load(g.session, 6, false, loaded) == "STATE 6 TOO OLD.");
}

TEST_CASE("auto increment moves to the next slot, wrapping at 100") {
    Game g;
    g.slots.select(99);
    CHECK(g.slots.saveCurrent(g.session, g.session.frame(), 0, true) == "STATE 0 SAVED.");
    CHECK(g.slots.current() == 0);
    CHECK(g.slots.saveCurrent(g.session, g.session.frame(), 0, true) == "STATE 1 SAVED.");
    CHECK(g.slots.current() == 1);
    g.slots.select(-1);
    CHECK(g.slots.current() == 99);

    // A failed save goes back to the slot it started from.
    emu::StateSlots detached;
    CHECK(detached.saveCurrent(g.session, g.session.frame(), 0, true) == "UNABLE TO SAVE.");
    CHECK(detached.current() == 0);
}

TEST_CASE("a state from another core leaves the active game untouched") {
    Game g;
    g.run(5);
    std::vector<std::uint8_t> payload;
    REQUIRE(g.session.serializeState(payload).empty());
    emu::StateInfo info;
    info.coreName = "Different core";
    REQUIRE(retroz::file::writeAtomic(g.slots.path(0), emu::encodeState(info, payload)).empty());
    g.run(7);
    const auto before = sramCounter(g.session);
    bool loaded = true;
    CHECK(g.slots.loadCurrent(g.session, false, loaded) == "STATE 0 NEEDS A DIFFERENT CORE.");
    CHECK_FALSE(loaded);
    CHECK(sramCounter(g.session) == before);
}

TEST_CASE("LOAD SRAM WITH STATE off keeps the battery save") {
    Game g;
    g.run(5);
    CHECK(g.slots.save(g.session, 3, g.session.frame(), 0) == "STATE 3 SAVED.");
    g.run(7);
    const auto sramNow = sramCounter(g.session);
    bool loaded = false;
    g.slots.load(g.session, 3, true, loaded);
    REQUIRE(loaded);
    CHECK(sramCounter(g.session) == sramNow);
    g.slots.load(g.session, 3, false, loaded);
    CHECK(loaded);
}

TEST_CASE("the newest state picks the starting slot and the level's marker") {
    TempDir dir;
    const auto rom = dir / "Game.sfc";
    emu::StateSlots slots;
    slots.attach(dir / "states", rom, false);
    for (int slot : {14, 3, 12}) {
        REQUIRE(retroz::file::writeAtomic(slots.path(slot), bytes("x")).empty());
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(slots.newestOnLevel(10) == 12);
    CHECK(slots.newestOnLevel(5) == 3);
    CHECK(slots.newestOnLevel(40) == -1);
    slots.attach(dir / "states", rom, true);
    CHECK(slots.current() == 12);
    slots.attach(dir / "states", rom, false);
    CHECK(slots.current() == 0);
}

TEST_CASE("a state from another Dolphin version is refused, and the game goes on") {
    TempDir dir;
    const auto rom = dir / "Disc.rztest";
    REQUIRE(retroz::file::writeAtomic(rom, bytes("seed")).empty());
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    REQUIRE(session.load(RETROZ_DOLPHINCORE_PATH, rom).empty());
    emu::StateSlots slots;
    slots.attach(dir / "states", rom, false);
    session.runFrame();
    bool loaded = false;
    CHECK(slots.save(session, 0, session.frame(), 0) == "STATE 0 SAVED.");
    CHECK(slots.load(session, 0, false, loaded) == "STATE 0 LOADED."); // this version's own

    std::vector<std::uint8_t> payload;
    REQUIRE(session.serializeState(payload).empty());
    session.runFrame();
    const auto hash = session.frameHash();
    const auto refused = [&](std::string core, std::string version) {
        emu::StateInfo info;
        info.coreName = std::move(core);
        info.coreVersion = std::move(version);
        REQUIRE(retroz::file::writeAtomic(slots.path(3), emu::encodeState(info, payload)).empty());
        const auto message = slots.load(session, 3, false, loaded);
        CHECK_FALSE(loaded);
        return message;
    };
    CHECK(refused("dolphin-emu", "2606.0.12+ab12cd34ef") == "STATE 3 IS FROM DOLPHIN 2606.0.12.");
    CHECK(refused("dolphin-emu", "1.0+ab12") == "STATE 3 IS FROM DOLPHIN 1.0+AB12.");
    CHECK(refused("Snes9x", "1.0") == "STATE 3 IS FROM ANOTHER CORE.");
    CHECK(session.frameHash() == hash);
}
