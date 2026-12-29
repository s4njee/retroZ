// Integration tests: real shared-library loading through the in-tree test core
// (tests/testcore/testcore.c).
#include "TestUtil.h"
#include "emu/Session.h"
#include "libretro/CoreHost.h"
#include "util/File.h"

#include <doctest.h>

#include <chrono>
#include <cstring>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace emu = retroz::emu;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

const std::filesystem::path kTestCore = RETROZ_TESTCORE_PATH;
const std::filesystem::path kBadCore = RETROZ_BADCORE_PATH;

struct FakeInput : emu::InputSource {
    std::uint16_t buttons = 0;
    int polls = 0;
    std::vector<std::pair<unsigned, unsigned>> sensorStates; // port, action
    bool setSensorState(unsigned port, unsigned action, unsigned) override {
        sensorStates.emplace_back(port, action);
        return port == 0;
    }
    float sensorInput(unsigned port, unsigned id) override {
        return port == 0 && id == RETRO_SENSOR_ACCELEROMETER_Z ? 1.0f : 0.0f;
    }
    std::vector<std::tuple<unsigned, bool, std::uint16_t>> rumbles;
    bool setRumble(unsigned port, bool strong, std::uint16_t strength) override {
        rumbles.emplace_back(port, strong, strength);
        return port == 0;
    }
    void poll() override { ++polls; }
    std::int16_t state(unsigned port, unsigned device, unsigned, unsigned id) const override {
        if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<std::int16_t>(buttons);
        return (buttons >> id) & 1;
    }
};

// A temp dir with a content file and session directories.
struct Fixture {
    TempDir dir;
    std::filesystem::path rom = dir / "Sample Game.rztest";

    Fixture() { REQUIRE(retroz::file::writeAtomic(rom, bytes("seed bytes")).empty()); }
    emu::SessionDirs dirs() const { return {dir / "saves", dir / "system", dir / "tmp"}; }
};

std::uint32_t sramFrameCounter(const std::filesystem::path& srm) {
    const auto data = retroz::file::readAll(srm);
    REQUIRE(data);
    REQUIRE(data->size() >= 4);
    std::uint32_t v = 0;
    std::memcpy(&v, data->data(), 4);
    return v;
}

} // namespace

TEST_CASE("CoreHost binds the test core and reports its info") {
    std::string error;
    auto host = retroz::CoreHost::open(kTestCore, error);
    REQUIRE_MESSAGE(host, error);
    CHECK(host->info().name == "retroZ Test Core");
    CHECK(host->info().validExtensions == "rztest|nes|gb|gbc|gba");
    CHECK_FALSE(host->info().needFullpath);
}

TEST_CASE("CoreHost rejects a library missing libretro symbols, naming them") {
    std::string error;
    auto host = retroz::CoreHost::open(kBadCore, error);
    CHECK_FALSE(host);
    CHECK(error.find("retro_run") != std::string::npos);
    CHECK(error.find("retro_load_game") != std::string::npos);
}

TEST_CASE("CoreHost reports a missing file") {
    std::string error;
    CHECK_FALSE(retroz::CoreHost::open("does-not-exist_libretro.so", error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("a session loads, runs and produces video and audio") {
    Fixture fx;
    emu::Session s(fx.dirs());
    std::size_t audioFrames = 0;
    s.audioSink = [&](const std::int16_t*, std::size_t frames) { audioFrames += frames; };

    REQUIRE(s.load(kTestCore, fx.rom).empty());
    CHECK(s.loaded());
    CHECK(s.avInfo().timing.fps == doctest::Approx(60.0));
    CHECK(s.avInfo().timing.sample_rate == doctest::Approx(32040.0));
    CHECK(s.aspectRatio() == doctest::Approx(4.0 / 3.0));
    CHECK(s.pixelFormat() == retroz::video::PixelFormat::XRGB8888);

    s.runFrame();
    CHECK(s.takeFrameUpdated());
    CHECK(s.frame().width == 256);
    CHECK(s.frame().height == 224);
    CHECK(s.frame().at(0, 0) == 0xFFFF0000);
    CHECK(s.frame().at(1, 0) == 0xFF00FF00);
    CHECK(s.frame().at(2, 0) == 0xFF0000FF);
    CHECK(s.frame().at(3, 0) == 0xFFFFFFFF);
    CHECK(audioFrames == 534);
}

TEST_CASE("every pixel format reaches the screen with exact reference colors") {
    using retroz::video::PixelFormat;
    const std::pair<const char*, PixelFormat> formats[] = {
        {"xrgb8888", PixelFormat::XRGB8888},
        {"rgb565", PixelFormat::RGB565},
        {"0rgb1555", PixelFormat::RGB1555}, // never announced: libretro's default
    };
    for (const auto& [name, format] : formats) {
        CAPTURE(name);
        Fixture fx;
        emu::Session s(fx.dirs());
        s.setOptionOverride("testcore_pixel_format", name);
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        CHECK(s.pixelFormat() == format);
        s.runFrame();
        REQUIRE(s.takeFrameUpdated());
        CHECK(s.frame().at(0, 0) == 0xFFFF0000);
        CHECK(s.frame().at(1, 0) == 0xFF00FF00);
        CHECK(s.frame().at(2, 0) == 0xFF0000FF);
        CHECK(s.frame().at(3, 0) == 0xFFFFFFFF);
        CHECK(s.frame().at(4, 0) == 0xFF000000);
    }
}

TEST_CASE("option overrides survive reloads") {
    Fixture fx;
    emu::Session s(fx.dirs());
    s.setOptionOverride("testcore_resolution", "512x448");
    for (int i = 0; i < 2; ++i) {
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        CHECK(std::string(s.options().get("testcore_resolution")) == "512x448");
        s.runFrame();
        CHECK(s.frame().width == 512);
        s.unload();
    }
}

TEST_CASE(
    "the incoming core's settings take effect before load and descriptors are session-local") {
    Fixture fx;
    emu::Session s(fx.dirs());
    s.loadOptions = [](const retroz::CoreInfo& core) {
        CHECK(core.name == "retroZ Test Core");
        return std::map<std::string, std::string>{{"testcore_resolution", "512x448"}};
    };
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    CHECK(s.avInfo().geometry.base_width == 512);
    CHECK(s.inputLabel(0, RETRO_DEVICE_ID_JOYPAD_A) == "Fire");
    CHECK(s.inputLabel(1, RETRO_DEVICE_ID_JOYPAD_A) == "Jump");
    CHECK(s.inputLabel(0, RETRO_DEVICE_ID_JOYPAD_B).empty());
    s.unload();
    CHECK(s.inputLabel(0, RETRO_DEVICE_ID_JOYPAD_A).empty());
    s.loadOptions = [](const retroz::CoreInfo&) { return std::map<std::string, std::string>{}; };
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    CHECK(s.avInfo().geometry.base_width == 256);
}

TEST_CASE("different systems with the same ROM name do not share battery saves") {
    Fixture fx;
    emu::Session s(fx.dirs());
    for (const auto name : {"Example.nes", "Example.gb", "Example.gbc", "Example.gba"}) {
        const auto rom = fx.dir / name;
        REQUIRE(retroz::file::writeAtomic(rom, bytes("game seed")).empty());
        emu::ContentSelection detection;
        REQUIRE(emu::detectContent(rom, detection).empty());
        REQUIRE(s.load(kTestCore, rom, &detection).empty());
        s.runFrame();
        const auto expected = fx.dirs().saves / rom.extension().string().substr(1) / "Example.srm";
        CHECK(s.sramFile() == expected);
        s.unload();
        CHECK(sramFrameCounter(expected) == 1);
    }
}

TEST_CASE("dupe frames keep the previous image") {
    Fixture fx;
    emu::Session s(fx.dirs());
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    for (int i = 0; i < 7; ++i) s.runFrame();
    REQUIRE(s.takeFrameUpdated());
    const std::string before = s.frameHash();
    s.runFrame(); // frame 8 is a dupe
    CHECK_FALSE(s.takeFrameUpdated());
    CHECK(s.frameHash() == before);
    s.runFrame();
    CHECK(s.takeFrameUpdated());
}

TEST_CASE("input reaches the core") {
    Fixture fx;
    FakeInput input;
    {
        emu::Session s(fx.dirs());
        s.setInput(&input);
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        input.buttons = (1 << RETRO_DEVICE_ID_JOYPAD_A) | (1 << RETRO_DEVICE_ID_JOYPAD_START);
        s.runFrame();
        CHECK(input.polls == 1);
    } // unload writes SRAM, which records the last mask in bytes 4..5

    const auto data = retroz::file::readAll(fx.dir / "saves" / "Sample Game.srm");
    REQUIRE(data);
    const unsigned mask = (*data)[4] | ((*data)[5] << 8);
    CHECK(mask == ((1u << RETRO_DEVICE_ID_JOYPAD_A) | (1u << RETRO_DEVICE_ID_JOYPAD_START)));
}

TEST_CASE("SRAM is saved on unload and restored on the next load") {
    Fixture fx;
    const auto srm = fx.dir / "saves" / "Sample Game.srm";
    {
        emu::Session s(fx.dirs());
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        CHECK(s.sramFile() == srm);
        for (int i = 0; i < 10; ++i) s.runFrame();
    }
    CHECK(sramFrameCounter(srm) == 10);

    // The test core counts frames in SRAM; a restored save keeps counting from 10.
    {
        emu::Session s(fx.dirs());
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        s.runFrame();
    }
    CHECK(sramFrameCounter(srm) == 11);
}

TEST_CASE("autosave writes changed SRAM only after the interval") {
    Fixture fx;
    const auto srm = fx.dir / "saves" / "Sample Game.srm";
    emu::Session s(fx.dirs());
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    s.runFrame();

    const auto start = std::chrono::steady_clock::now();
    s.autosave(start, std::chrono::seconds(30));
    CHECK_FALSE(std::filesystem::exists(srm));
    s.autosave(start + std::chrono::seconds(31), std::chrono::seconds(30));
    CHECK(std::filesystem::exists(srm));
    CHECK(sramFrameCounter(srm) == 1);
}

TEST_CASE("the same content produces identical hashes on every run") {
    Fixture fx;
    std::string frame[2];
    std::string audio[2];
    for (int run = 0; run < 2; ++run) {
        TempDir saves; // fresh SRAM each run
        emu::Session s({saves / "saves", saves / "system", saves / "tmp"});
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        for (int i = 0; i < 61; ++i) s.runFrame();
        frame[run] = s.frameHash();
        audio[run] = s.audioHash().hex();
    }
    CHECK(frame[0] == frame[1]);
    CHECK(audio[0] == audio[1]);
}

TEST_CASE("geometry changes from the core are applied mid-game") {
    Fixture fx;
    emu::Session s(fx.dirs());
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    s.runFrame();
    CHECK(s.frame().width == 256);

    REQUIRE(s.options().set("testcore_resolution", "512x448"));
    s.runFrame(); // core sees the option update and calls SET_GEOMETRY
    CHECK(s.avInfo().geometry.base_width == 512);
    CHECK(s.frame().width == 512);
    CHECK(s.frame().height == 448);
}

TEST_CASE("frames, their size and their aspect ratio follow the core's rotation") {
    struct Turn {
        const char* degrees;
        unsigned width, height;
        // Where the core's top left corner lands, and the step to the next pixel of its top row.
        unsigned x, y;
        int dx, dy;
    };
    const Turn turns[] = {
        {"0", 256, 224, 0, 0, 1, 0},
        {"90", 224, 256, 0, 255, 0, -1},
        {"180", 256, 224, 255, 223, -1, 0},
        {"270", 224, 256, 223, 0, 0, 1},
    };
    Fixture fx;
    emu::Session s(fx.dirs());
    for (const auto& t : turns) {
        CAPTURE(t.degrees);
        s.setOptionOverride("testcore_rotation", t.degrees);
        REQUIRE(s.load(kTestCore, fx.rom).empty()); // the core sets its rotation while loading
        CHECK(s.baseSize() == std::pair{t.width, t.height});
        s.runFrame();
        REQUIRE(s.frame().width == t.width);
        REQUIRE(s.frame().height == t.height);
        CHECK(s.frameSize() == std::pair{t.width, t.height});
        const auto topRow = [&](int i) {
            return s.frame().at(static_cast<unsigned>(static_cast<int>(t.x) + i * t.dx),
                                static_cast<unsigned>(static_cast<int>(t.y) + i * t.dy));
        };
        CHECK(topRow(0) == 0xFFFF0000);
        CHECK(topRow(1) == 0xFF00FF00);
        CHECK(topRow(2) == 0xFF0000FF);
        CHECK(topRow(3) == 0xFFFFFFFF);

        // The core's aspect ratio is the displayed picture's; without one, the turned size's.
        CHECK(s.aspectRatio() == doctest::Approx(4.0 / 3.0));
        retro_game_geometry geometry = s.avInfo().geometry;
        geometry.aspect_ratio = 0.0f;
        REQUIRE(s.onEnvironment(RETRO_ENVIRONMENT_SET_GEOMETRY, &geometry));
        CHECK(s.aspectRatio() == doctest::Approx(static_cast<double>(t.width) / t.height));
    }
}

TEST_CASE("rotation can change mid-game, rejects bad values and ends with the game") {
    Fixture fx;
    emu::Session s(fx.dirs());
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    s.runFrame();
    CHECK(s.frame().width == 256);
    REQUIRE(s.options().set("testcore_rotation", "90"));
    s.runFrame();
    CHECK(s.rotation() == 1);
    CHECK(s.frame().width == 224);
    unsigned bad = 4;
    CHECK_FALSE(s.onEnvironment(RETRO_ENVIRONMENT_SET_ROTATION, &bad));
    CHECK(s.rotation() == 1);
    s.unload();
    CHECK(s.rotation() == 0);
}

TEST_CASE("a subsystem runs two files, each with a save of its own") {
    Fixture fx;
    const auto addon = fx.dir / "Extra.rzadd";
    REQUIRE(retroz::file::writeAtomic(addon, bytes("Add")).empty());
    const auto gameSave = fx.dir / "saves" / "Sample Game.srm";
    const auto addonSave = fx.dir / "saves" / "Extra.sav";
    const std::filesystem::path files[] = {fx.rom, addon};
    emu::Session s(fx.dirs());
    REQUIRE(s.loadSubsystem(kTestCore, "pair", files).empty());
    REQUIRE(s.subsystems().size() == 1);
    const auto& pair = s.subsystems()[0];
    CHECK(pair.description == "Game with add-on");
    REQUIRE(pair.roms.size() == 2);
    CHECK(pair.roms[0].required);
    CHECK_FALSE(pair.roms[1].required);
    CHECK(pair.roms[1].extensions == std::vector<std::string>{"rzadd"});
    CHECK(pair.roms[1].memory == std::vector<emu::SubsystemMemory>{{"sav", 0x102}});
    CHECK(s.memory(RETRO_MEMORY_SYSTEM_RAM)[200] == 2);
    CHECK(s.memory(RETRO_MEMORY_SYSTEM_RAM)[201] == 'A');
    CHECK(s.sramFile() == gameSave); // cheats and states are named after the first file
    for (int i = 0; i < 3; ++i) s.runFrame();
    CHECK(s.saveSram().empty());
    CHECK(sramFrameCounter(gameSave) == 3);
    s.runFrame();
    s.unload();
    CHECK(s.subsystems().empty());
    CHECK(sramFrameCounter(gameSave) == 4);
    auto save = retroz::file::readAll(addonSave);
    REQUIRE(save);
    CHECK(save->size() == 16);
    CHECK((*save)[0] == 4);

    // Both saves come back.
    REQUIRE(s.loadSubsystem(kTestCore, "pair", files).empty());
    s.runFrame();
    s.unload();
    CHECK(sramFrameCounter(gameSave) == 5);
    save = retroz::file::readAll(addonSave);
    REQUIRE(save);
    CHECK((*save)[0] == 5);
}

TEST_CASE("a game whose save can't be read doesn't start, and the save is kept") {
    Fixture fx;
    const auto addon = fx.dir / "Extra.rzadd";
    REQUIRE(retroz::file::writeAtomic(addon, bytes("Add")).empty());
    const auto gameSave = fx.dir / "saves" / "Sample Game.srm";
    const auto addonSave = fx.dir / "saves" / "Extra.sav";
    const std::filesystem::path files[] = {fx.rom, addon};
    emu::Session s(fx.dirs());
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    for (int i = 0; i < 3; ++i) s.runFrame();
    s.unload();
    REQUIRE(sramFrameCounter(gameSave) == 3);

    // A folder in the save's place can't be read as a file, whoever runs the test.
    const auto aside = fx.dir / "aside.srm";
    std::filesystem::rename(gameSave, aside);
    std::filesystem::create_directory(gameSave);
    const auto error = s.load(kTestCore, fx.rom);
    CHECK(error.find("Sample Game.srm") != std::string::npos);
    CHECK_FALSE(s.loaded());

    // Once it can be read, the game carries on from it.
    std::filesystem::remove(gameSave);
    std::filesystem::rename(aside, gameSave);
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    s.runFrame();
    s.unload();
    CHECK(sramFrameCounter(gameSave) == 4);

    // The same goes for each save of a subsystem.
    std::filesystem::create_directory(addonSave);
    CHECK(s.loadSubsystem(kTestCore, "pair", files).find("Extra.sav") != std::string::npos);
    CHECK_FALSE(s.loaded());
    CHECK(sramFrameCounter(gameSave) == 4);
}

TEST_CASE("a background battery save preserves its snapshot and leaves newer data dirty") {
    using namespace std::chrono_literals;
    Fixture fx;
    const auto addon = fx.dir / "Extra.rzadd";
    REQUIRE(retroz::file::writeAtomic(addon, bytes("Add")).empty());
    const std::filesystem::path files[] = {fx.rom, addon};
    emu::Session session(fx.dirs());
    REQUIRE(session.loadSubsystem(kTestCore, "pair", files).empty());
    session.runFrame();
    REQUIRE(session.requestSramSave().empty());
    REQUIRE(session.sramSavePending());
    session.runFrame();
    REQUIRE(session.requestSramSave().empty()); // the first write still owns the queue

    const auto wait = [&] {
        std::optional<std::string> result;
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (!(result = session.pollSramSave()) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(1ms);
        return result;
    };
    const auto first = wait();
    REQUIRE(first);
    CHECK(first->empty());
    CHECK(sramFrameCounter(session.sramFile()) == 1);
    const auto addonSave = fx.dir / "saves" / "Extra.sav";
    auto save = retroz::file::readAll(addonSave);
    REQUIRE(save);
    CHECK(save->front() == 1);

    REQUIRE(session.requestSramSave().empty());
    const auto second = wait();
    REQUIRE(second);
    CHECK(second->empty());
    CHECK(sramFrameCounter(session.sramFile()) == 2);
    save = retroz::file::readAll(addonSave);
    REQUIRE(save);
    CHECK(save->front() == 2);
    CHECK(session.unload().empty());
}

TEST_CASE("a subsystem's optional file can be left out, and mistakes are explained") {
    Fixture fx;
    const auto addon = fx.dir / "Extra.rzadd";
    REQUIRE(retroz::file::writeAtomic(addon, bytes("Add")).empty());
    emu::Session s(fx.dirs());
    const auto load = [&](std::string_view ident, std::vector<std::filesystem::path> files) {
        return s.loadSubsystem(kTestCore, ident, files);
    };
    REQUIRE(load("pair", {fx.rom}).empty());
    CHECK(s.memory(RETRO_MEMORY_SYSTEM_RAM)[200] == 1);
    REQUIRE(load("pair", {fx.rom, {}}).empty());
    CHECK(s.memory(RETRO_MEMORY_SYSTEM_RAM)[200] == 1);
    s.runFrame();
    s.unload();
    CHECK_FALSE(std::filesystem::exists(fx.dir / "saves" / "Extra.sav"));

    CHECK(load("nosuch", {fx.rom}).find("nosuch") != std::string::npos);
    CHECK_FALSE(s.loaded());
    CHECK(load("pair", {{}, addon}).find("Game") != std::string::npos); // the required one
    CHECK(load("pair", {fx.rom, addon, addon}).find("2 files") != std::string::npos);
    CHECK(load("pair", {fx.rom, fx.rom}).find(".rztest") != std::string::npos); // wrong kind
    CHECK_FALSE(s.loaded());
    // The same core still plays an ordinary game afterwards.
    REQUIRE(s.load(kTestCore, fx.rom).empty());
    CHECK(s.memory(RETRO_MEMORY_SYSTEM_RAM)[200] == 0);
}

TEST_CASE("wrong extension is rejected before the core sees the file") {
    Fixture fx;
    const auto other = fx.dir / "game.sfc";
    REQUIRE(retroz::file::writeAtomic(other, bytes("x")).empty());
    emu::Session s(fx.dirs());
    const std::string err = s.load(kTestCore, other);
    CHECK(err.find(".sfc") != std::string::npos);
    CHECK_FALSE(s.loaded());
}

TEST_CASE("a core can be loaded, unloaded and loaded again in one process") {
    Fixture fx;
    emu::Session s(fx.dirs());
    for (int i = 0; i < 3; ++i) {
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        s.runFrame();
        CHECK(s.frame().at(0, 0) == 0xFFFF0000);
        s.unload();
        CHECK_FALSE(s.loaded());
    }
}

TEST_CASE("Cemu stays initialized between games, and another core can run meanwhile") {
    Fixture fx;
    const auto frames = [](const emu::Session& s) { return s.memory(RETRO_MEMORY_SYSTEM_RAM)[0]; };
    {
        emu::Session s(fx.dirs());
        REQUIRE(s.load(RETROZ_KEPTCORE_PATH, fx.rom).empty());
        s.runFrame();
        s.runFrame();
        s.unload();
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        s.runFrame();
        CHECK(frames(s) == 1);
        // retro_init, which would have cleared the count, isn't called again.
        REQUIRE(s.load(RETROZ_KEPTCORE_PATH, fx.rom).empty());
        CHECK(s.coreInfo()->name == "Cemu");
        CHECK(frames(s) == 2);
        s.runFrame();
        CHECK(s.takeFrameUpdated());
        CHECK(frames(s) == 3);
    }
    // The session's end shuts it down.
    emu::Session s(fx.dirs());
    REQUIRE(s.load(RETROZ_KEPTCORE_PATH, fx.rom).empty());
    CHECK(frames(s) == 0);
}

TEST_CASE("only one core can be active at a time") {
    Fixture fx;
    emu::Session a(fx.dirs());
    REQUIRE(a.load(kTestCore, fx.rom).empty());
    emu::Session b(fx.dirs());
    CHECK(b.load(kTestCore, fx.rom).find("already") != std::string::npos);
}

TEST_CASE("sensors, input devices, state quirks and the output's rates reach the core") {
    Fixture f;
    FakeInput input;
    emu::Session session(f.dirs());
    session.setInput(&input);
    REQUIRE(session.load(kTestCore, f.rom).empty());

    retro_sensor_interface sensor{};
    REQUIRE(session.onEnvironment(RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE, &sensor));
    CHECK(sensor.set_sensor_state(0, RETRO_SENSOR_ACCELEROMETER_ENABLE, 100));
    CHECK_FALSE(sensor.set_sensor_state(1, RETRO_SENSOR_GYROSCOPE_ENABLE, 100));
    CHECK(input.sensorStates.size() == 2);
    CHECK(sensor.get_sensor_input(0, RETRO_SENSOR_ACCELEROMETER_Z) == 1.0f);

    std::uint64_t devices = 0;
    REQUIRE(session.onEnvironment(RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES, &devices));
    for (unsigned d : {RETRO_DEVICE_JOYPAD, RETRO_DEVICE_ANALOG, RETRO_DEVICE_MOUSE,
                       RETRO_DEVICE_POINTER, RETRO_DEVICE_LIGHTGUN, RETRO_DEVICE_KEYBOARD}) {
        CHECK((devices & (std::uint64_t{1} << d)) != 0);
    }

    std::uint64_t quirks = RETRO_SERIALIZATION_QUIRK_MUST_INITIALIZE;
    REQUIRE(session.onEnvironment(RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS, &quirks));
    CHECK(session.serializationQuirks() == RETRO_SERIALIZATION_QUIRK_MUST_INITIALIZE);
    CHECK((quirks & RETRO_SERIALIZATION_QUIRK_FRONT_VARIABLE_SIZE) != 0);
    // SET_HW_SHARED_CONTEXT shares the number 44, with the EXPERIMENTAL flag: no GL host here.
    CHECK_FALSE(session.onEnvironment(RETRO_ENVIRONMENT_SET_HW_SHARED_CONTEXT, nullptr));
    CHECK(session.serializationQuirks() == RETRO_SERIALIZATION_QUIRK_MUST_INITIALIZE);

    // Unknown rates are declined; known ones answered.
    float hz = 0;
    unsigned rate = 0;
    CHECK_FALSE(session.onEnvironment(RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE, &hz));
    CHECK_FALSE(session.onEnvironment(RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE, &rate));
    session.targetRefreshRate = 144.0;
    session.targetSampleRate = 48000;
    REQUIRE(session.onEnvironment(RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE, &hz));
    REQUIRE(session.onEnvironment(RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE, &rate));
    CHECK(hz == 144.0f);
    CHECK(rate == 48000);

    session.unload();
    CHECK(session.serializationQuirks() == 0);
}

TEST_CASE("the core's controller types choose each port's device") {
    Fixture fx;
    {
        emu::Session s(fx.dirs());
        REQUIRE(s.load(kTestCore, fx.rom).empty());
        // The test core lists two ports; the frontend still sets at least two.
        CHECK(s.devicePorts() == 2);
        const auto port1 = s.deviceChoices(0);
        // Its "Real thing" is a subclass of NONE, which the frontend can't feed; None is added.
        REQUIRE(port1.size() == 3);
        CHECK(port1[0] == emu::ControllerType{"Pad", RETRO_DEVICE_JOYPAD});
        CHECK(port1[1] == emu::ControllerType{"Mouse", RETRO_DEVICE_MOUSE});
        CHECK(port1[2] == emu::ControllerType{"None", RETRO_DEVICE_NONE});
        CHECK(s.deviceChoices(1).size() == 2);
        CHECK(s.deviceChoices(2).empty());
        CHECK(s.portDevice(0) == RETRO_DEVICE_JOYPAD);

        s.setPortDevice(0, RETRO_DEVICE_MOUSE);
        CHECK(s.portDevice(0) == RETRO_DEVICE_MOUSE);
        // A device the port doesn't list gives it the RetroPad.
        s.setPortDevice(1, RETRO_DEVICE_LIGHTGUN);
        CHECK(s.portDevice(1) == RETRO_DEVICE_JOYPAD);
        s.setPortDevice(3, RETRO_DEVICE_MOUSE); // beyond the ports the core lists
        CHECK(s.portDevice(3) == RETRO_DEVICE_JOYPAD);

        // Stick axes keep the core's names too.
        CHECK(s.analogLabel(0, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y) ==
              "Camera Y");
        CHECK(s.analogLabel(0, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X).empty());
    } // the test core keeps port 1's device in SRAM bytes 6..7, written on unload
    const auto data = retroz::file::readAll(fx.dir / "saves" / "Sample Game.srm");
    REQUIRE(data);
    CHECK(((*data)[6] | ((*data)[7] << 8)) == RETRO_DEVICE_MOUSE);

    emu::Session s(fx.dirs());
    CHECK(s.deviceChoices(0).empty()); // nothing loaded
    CHECK(s.devicePorts() == 2);
}

TEST_CASE("rumble from the core reaches the input source, and stops on unload") {
    Fixture f;
    FakeInput input;
    emu::Session session(f.dirs());
    session.setInput(&input);
    REQUIRE(session.load(kTestCore, f.rom).empty());
    retro_rumble_interface rumble{};
    REQUIRE(session.onEnvironment(RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE, &rumble));
    REQUIRE(rumble.set_rumble_state);
    CHECK(rumble.set_rumble_state(0, RETRO_RUMBLE_STRONG, 40000));
    CHECK_FALSE(rumble.set_rumble_state(1, RETRO_RUMBLE_WEAK, 100)); // no pad there
    REQUIRE(input.rumbles.size() == 2);
    CHECK(input.rumbles[0] == std::tuple{0u, true, std::uint16_t{40000}});
    session.unload();
    CHECK(std::get<2>(input.rumbles.back()) == 0); // everything stopped
}

TEST_CASE("core messages reach the message line; status lines don't") {
    TempDir dir;
    emu::Session s{{dir / "saves", dir / "system", dir / "tmp"}};
    std::vector<std::string> shown;
    s.onMessage = [&](std::string_view text, unsigned) { shown.emplace_back(text); };
    retro_message_ext status{};
    status.msg = "Layout 1/2";
    status.duration = 60;
    status.target = RETRO_MESSAGE_TARGET_OSD;
    status.type = RETRO_MESSAGE_TYPE_STATUS;
    for (int frame = 0; frame < 3; ++frame)
        CHECK(s.onEnvironment(RETRO_ENVIRONMENT_SET_MESSAGE_EXT, &status));
    CHECK(shown.empty());

    retro_message_ext note = status;
    note.msg = "Saved";
    note.type = RETRO_MESSAGE_TYPE_NOTIFICATION;
    CHECK(s.onEnvironment(RETRO_ENVIRONMENT_SET_MESSAGE_EXT, &note));
    CHECK(shown == std::vector<std::string>{"Saved"});
}
