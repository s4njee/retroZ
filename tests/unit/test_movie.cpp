#include "TestUtil.h"
#include "emu/Movie.h"
#include "emu/Session.h"
#include "platform/Platform.h"
#include "util/File.h"
#include "video/AviWriter.h"

#include <SDL3/SDL.h>
#include <doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <filesystem>
#include <string_view>

namespace emu = retroz::emu;
namespace fs = std::filesystem;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

constexpr int kFrames = 600;

class MovieInput : public emu::InputSource {
public:
    void poll() override { ++polls; }
    std::int16_t state(unsigned port, unsigned device, unsigned, unsigned id) const override {
        if (port > 1 || device != RETRO_DEVICE_JOYPAD) return 0;
        const auto mask = static_cast<std::uint16_t>((frame * (port + 11) + 13) & 0x9fff);
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return std::bit_cast<std::int16_t>(mask);
        return id < 16 ? static_cast<std::int16_t>((mask >> id) & 1) : 0;
    }
    unsigned frame = 0;
    unsigned polls = 0;
};

void runFrames(emu::Session& session, MovieInput& input) {
    for (int f = 0; f < kFrames; ++f) {
        input.frame = static_cast<unsigned>(f);
        session.runFrame();
    }
}

} // namespace

TEST_CASE("movie playback matches 600 testcore frames with picture, sound and inputs") {
    TempDir dir;
    const auto rom = dir / "movie.rztest";
    const auto movie = dir / "movie.rzm";
    REQUIRE(retroz::file::writeAtomic(rom, bytes("original movie test")).empty());
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    MovieInput input;
    session.setInput(&input);
    REQUIRE(session.load(RETROZ_TESTCORE_PATH, rom).empty());
    session.runFrame();

    retroz::Fnv1a64 audio;
    session.audioSink = [&](const std::int16_t* samples, std::size_t frames) {
        audio.update(samples, frames * 2 * sizeof(std::int16_t));
    };
    std::vector<std::uint16_t> received;
    session.onFrame = [&] {
        const auto sram = session.memory(RETRO_MEMORY_SAVE_RAM);
        received.push_back(static_cast<std::uint16_t>(sram[4] | (unsigned{sram[5]} << 8)));
    };
    REQUIRE(session.recordMovie(movie).empty());
    for (int f = 0; f < kFrames; ++f) {
        input.frame = static_cast<unsigned>(f);
        session.runFrame();
        if (f == 199 || f == 399) {
            CHECK(session.movieChapter(emu::MovieChapter::Insert) == "INTERNAL CHAPTER ADDED.");
        }
    }
    CHECK(session.movieFrame() == kFrames);
    const auto frameHash = session.frameHash();
    const auto audioHash = audio.value();
    const auto inputReplay = received;
    REQUIRE(session.stopMovie().empty());
    REQUIRE(inputReplay.size() == kFrames);
    CHECK(inputReplay.front() != inputReplay.back());

    const auto polls = input.polls;
    std::string warning;
    REQUIRE(session.playMovie(movie, warning).empty());
    CHECK(warning.empty());
    audio = retroz::Fnv1a64{};
    received.clear();
    runFrames(session, input);
    CHECK(session.movieMode() == emu::MovieMode::Inactive);
    CHECK(input.polls == polls);
    CHECK(received == inputReplay);
    CHECK(session.frameHash() == frameHash);
    CHECK(audio.value() == audioHash);

    REQUIRE(session.playMovie(movie, warning).empty());
    CHECK(session.movieChapter(emu::MovieChapter::Next) == "NEXT CHAPTER LOADED.");
    CHECK(session.movieFrame() == 200);
    CHECK(session.movieChapter(emu::MovieChapter::Next) == "NEXT CHAPTER LOADED.");
    CHECK(session.movieFrame() == 400);
    CHECK(session.movieChapter(emu::MovieChapter::Previous) == "PREVIOUS CHAPTER LOADED.");
    CHECK(session.movieFrame() == 200);
    received.clear();
    session.runFrame();
    REQUIRE(received.size() == 1);
    CHECK(received.front() == inputReplay[200]);
    REQUIRE(session.stopMovie().empty());

    REQUIRE(retroz::file::writeAtomic(rom, bytes("another original game")).empty());
    REQUIRE(session.load(RETROZ_TESTCORE_PATH, rom).empty());
    CHECK(session.playMovie(movie, warning) == "THIS MOVIE IS FOR A DIFFERENT GAME.");
}

TEST_CASE("movie container preserves several devices and warns on a new core version") {
    TempDir dir;
    const auto path = dir / "movie.rzm";
    constexpr std::array<std::uint8_t, 3> state{11, 12, 13};
    emu::Movie writer;
    REQUIRE(writer.record(path, 123, "testcore", "1.0", state).empty());
    for (int f = 0; f < 3; ++f) {
        writer.beginFrame();
        writer.recordInput({0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B}, 1);
        writer.recordInput({3, RETRO_DEVICE_ANALOG, 1, 1}, static_cast<std::int16_t>(-3000 - f));
        writer.recordInput({4, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_PRESSED}, 1);
        CHECK_FALSE(writer.endFrame());
    }
    REQUIRE(writer.stop().empty());

    emu::Movie reader;
    std::string warning;
    CHECK_FALSE(reader.play(path, 123, "different core", "1.0", warning).empty());
    REQUIRE(reader.play(path, 123, "testcore", "2.0", warning).empty());
    CHECK(warning == "MOVIE RECORDED WITH A DIFFERENT CORE VERSION.");
    CHECK(std::ranges::equal(reader.state(), state));
    for (int f = 0; f < 3; ++f) {
        reader.beginFrame();
        CHECK(reader.input({0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B}) == 1);
        CHECK(reader.input({3, RETRO_DEVICE_ANALOG, 1, 1}) == -3000 - f);
        CHECK(reader.input({4, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_PRESSED}) == 1);
        CHECK(reader.input({1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B}) == 0);
        CHECK(reader.endFrame() == (f == 2));
    }
    REQUIRE(reader.stop().empty());

    auto data = retroz::file::readAll(path);
    REQUIRE(data);
    data->pop_back();
    REQUIRE(retroz::file::writeAtomic(path, *data).empty());
    CHECK(reader.play(path, 123, "testcore", "1.0", warning) == "MOVIE COULD NOT BE STARTED.");
}

TEST_CASE("movie AVI stores native RGB frames and stereo PCM with a seek index") {
    TempDir dir;
    const auto path = dir / "test.avi";
    retroz::video::AviWriter avi;
    retroz::video::Frame picture{
        3, 2, {0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFF00FFFF, 0xFFFF00FF, 0xFFFFFFFF}};
    const std::vector<std::int16_t> stereo(1068, 1234);
    REQUIRE(avi.start(path, picture.width, picture.height, 60.0, 32040.0).empty());
    CHECK_FALSE(fs::exists(path));
    for (int f = 0; f < 3; ++f) REQUIRE(avi.frame(picture, stereo).empty());
    REQUIRE(avi.finish().empty());
    const auto data = retroz::file::readAll(path);
    REQUIRE(data);
    const std::string_view aviBytes(reinterpret_cast<const char*>(data->data()), data->size());
    CHECK(aviBytes.starts_with("RIFF"));
    CHECK(aviBytes.substr(8, 4) == "AVI ");
    CHECK(aviBytes.find("MPNG") != std::string_view::npos);
    auto movi = aviBytes.find("movi00dc");
    REQUIRE(movi != std::string_view::npos);
    CHECK(aviBytes.substr(movi + 12, 4) == "\x89PNG");
    CHECK(aviBytes.find("01wb", movi + 12) != std::string_view::npos);
    CHECK(aviBytes.find("idx1", movi + 12) != std::string_view::npos);
    CHECK_FALSE(avi.start(path, 3, 2, 60.0, 32040.0).empty());
}

TEST_CASE("bundled cores: 2D movies replay 600 frames deterministically") {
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
        const auto movie = dir / "movie.rzm";
        const auto system = fixture.bios.empty() ? dir / "system" : fs::path(roms) / fixture.bios;
        emu::Session session{{dir / "saves", system, dir / "tmp"}};
        session.setOptionOverride("melonds_jit_fast_memory", "disabled");
        MovieInput input;
        session.setInput(&input);
        emu::ContentSelection selection;
        const auto detect = emu::detectContent(rom, selection);
        REQUIRE_MESSAGE(detect.empty(), detect);
        const auto load = session.load(core, rom, &selection);
        REQUIRE_MESSAGE(load.empty(), load);
        for (int warmup = 0; warmup < 3; ++warmup) session.runFrame();
        const auto record = session.recordMovie(movie);
        REQUIRE_MESSAGE(record.empty(), record);
        runFrames(session, input);
        const auto frameHash = session.frameHash();
        REQUIRE_FALSE(session.frame().pixels.empty());
        REQUIRE(session.stopMovie().empty());
        std::string warning;
        const auto play = session.playMovie(movie, warning);
        REQUIRE_MESSAGE(play.empty(), play);
        runFrames(session, input);
        CHECK(session.movieMode() == emu::MovieMode::Inactive);
        CHECK(session.frameHash() == frameHash);
    }
}
