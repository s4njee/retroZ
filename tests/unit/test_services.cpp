// The services cores can do without but use when they're there (Session::onServiceCall), seen
// from the core's side: the test core reports what it got (tests/testcore/services.h).
#include "../testcore/services.h"
#include "TestUtil.h"
#include "emu/Microphone.h"
#include "emu/Rewind.h"
#include "emu/Session.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>
#include <miniz.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace emu = retroz::emu;
using retroz::platform::pathToUtf8;
using retroz::test::bytes;
using retroz::test::TempDir;

namespace {

struct Harness {
    TempDir dir;
    std::filesystem::path rom = dir / "Sample Game.rztest";
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};

    Harness() {
        REQUIRE(retroz::file::writeAtomic(rom, bytes("seed bytes")).empty());
        session.setOptionOverride("testcore_services", "enabled");
    }
    void load() { REQUIRE(session.load(RETROZ_TESTCORE_PATH, rom).empty()); }
    testcore_services seen() const {
        testcore_services s{};
        const auto memory = session.memory(TESTCORE_SERVICES);
        REQUIRE(memory.size() == sizeof(s));
        std::memcpy(&s, memory.data(), sizeof(s));
        return s;
    }
    std::string hashAfter(int frames) {
        for (int i = 0; i < frames; ++i) session.runFrame();
        return session.frameHash() + session.audioHash().hex();
    }
};

std::vector<std::uint8_t> zipOf(const std::string& name, const std::string& contents) {
    mz_zip_archive zip{};
    REQUIRE(mz_zip_writer_init_heap(&zip, 0, 0));
    REQUIRE(mz_zip_writer_add_mem(&zip, name.c_str(), contents.data(), contents.size(),
                                  MZ_DEFAULT_LEVEL));
    void* buffer = nullptr;
    std::size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size));
    const auto* begin = static_cast<const std::uint8_t*>(buffer);
    std::vector<std::uint8_t> out(begin, begin + size);
    mz_free(buffer);
    mz_zip_writer_end(&zip);
    return out;
}

} // namespace

TEST_CASE("the core gets the frame time: measured when given, else its reference") {
    Harness h;
    h.load();
    h.session.runFrame();
    CHECK(h.seen().frame_time_calls == 1);
    CHECK(h.seen().frame_usec == TESTCORE_FRAME_USEC);
    h.session.runFrame(20'000);
    CHECK(h.seen().frame_time_calls == 2);
    CHECK(h.seen().frame_usec == 20'000);
}

TEST_CASE("the core sees the sound queue before each frame") {
    Harness h;
    h.load();
    h.session.runFrame();
    CHECK(h.seen().status_calls == 1);
    CHECK_FALSE(h.seen().audio_active); // nobody plays the sound
    h.session.audioStatus = [] { return emu::AudioBufferStatus{true, 12, true}; };
    h.session.runFrame();
    CHECK(h.seen().audio_active);
    CHECK(h.seen().occupancy == 12);
    CHECK(h.seen().underrun);
}

TEST_CASE("a core that makes sound on demand is asked for each frame's worth") {
    Harness h;
    h.session.setOptionOverride("testcore_audio", "callback");
    std::size_t frames = 0;
    h.session.audioSink = [&](const std::int16_t*, std::size_t n) { frames += n; };
    h.load();
    CHECK(h.seen().audio_state_calls == 0);
    for (int i = 0; i < 60; ++i) h.session.runFrame();
    CHECK(h.seen().audio_state == 1);
    CHECK(h.seen().audio_state_calls == 1);
    // A second at 32040 Hz, rounded up to a whole chunk; no more than one is ever left over.
    CHECK(frames == 32100);
    CHECK(h.seen().audio_calls == 321);

    // While the sound is stopped it isn't asked.
    h.session.setAudioActive(false);
    CHECK(h.seen().audio_state == 0);
    h.session.runFrame();
    CHECK(h.seen().audio_calls == 321);
    h.session.setAudioActive(true);
    CHECK(h.seen().audio_state == 1);
    h.session.runFrame();
    CHECK(h.seen().audio_calls > 321);
}

TEST_CASE("a core can ask for more sound latency, up to 512 ms, until the game ends") {
    Harness h;
    int changes = 0;
    h.session.onAudioLatencyChanged = [&] { ++changes; };
    h.load();
    h.session.runFrame();
    CHECK(h.session.minimumAudioLatency() == 0);
    CHECK(changes == 0);
    h.session.setOptionOverride("testcore_latency", "128");
    h.session.runFrame();
    CHECK(h.session.minimumAudioLatency() == 128);
    CHECK(changes == 1);
    h.session.setOptionOverride("testcore_latency", "1000");
    h.session.runFrame();
    CHECK(h.session.minimumAudioLatency() == 512);
    h.session.setOptionOverride("testcore_latency", "0");
    h.session.runFrame();
    CHECK(h.session.minimumAudioLatency() == 0);
    CHECK(changes == 3);
    h.session.setOptionOverride("testcore_latency", "128");
    h.session.runFrame();
    h.session.unload();
    CHECK(h.session.minimumAudioLatency() == 0);
}

TEST_CASE("the core is told how fast it is being run") {
    Harness h;
    h.load();
    h.session.runFrame();
    CHECK(h.seen().throttle_mode == RETRO_THROTTLE_NONE);
    CHECK(h.seen().throttle_rate == doctest::Approx(60.0));
    CHECK_FALSE(h.seen().fast_forwarding);
    h.session.setThrottle(RETRO_THROTTLE_FAST_FORWARD, 10);
    h.session.runFrame();
    CHECK(h.seen().throttle_mode == RETRO_THROTTLE_FAST_FORWARD);
    CHECK(h.seen().throttle_rate == doctest::Approx(600.0));
    CHECK(h.seen().fast_forwarding);
}

TEST_CASE("the core knows a rewind state from one that goes to disk") {
    Harness h;
    h.load();
    std::vector<std::uint8_t> state;
    REQUIRE(h.session.serializeState(state).empty());
    CHECK(h.seen().save_context == RETRO_SAVESTATE_CONTEXT_NORMAL);
    REQUIRE(h.session.unserializeState(state, false).empty());
    CHECK(h.seen().load_context == RETRO_SAVESTATE_CONTEXT_NORMAL);
    CHECK(h.seen().load_throttle_mode == RETRO_THROTTLE_NONE);

    emu::Rewind rewind;
    rewind.configure(4, 2);
    for (int i = 0; i < 5; ++i) {
        h.session.runFrame();
        rewind.frame(h.session);
    }
    CHECK(h.seen().save_context == RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE);
    REQUIRE(rewind.rewind(h.session));
    CHECK(h.seen().load_context == RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE);
    CHECK(h.seen().load_throttle_mode == RETRO_THROTTLE_REWINDING);
    // Only for that state.
    h.session.runFrame();
    CHECK(h.seen().throttle_mode == RETRO_THROTTLE_NONE);
    REQUIRE(h.session.serializeState(state).empty());
    CHECK(h.seen().save_context == RETRO_SAVESTATE_CONTEXT_NORMAL);
}

TEST_CASE("key events reach the core, and every key it saw pressed is released") {
    Harness h;
    CHECK_FALSE(h.session.wantsKeys());
    h.load();
    CHECK(h.session.wantsKeys());
    h.session.keyEvent(true, RETROK_a, 'A', RETROKMOD_SHIFT);
    CHECK(h.seen().key_events == 1);
    CHECK(h.seen().last_key == RETROK_a);
    CHECK(h.seen().last_character == 'A');
    CHECK(h.seen().last_modifiers == RETROKMOD_SHIFT);
    h.session.keyEvent(true, RETROK_LEFT, 0, 0);
    h.session.keyEvent(false, RETROK_b, 0, 0); // never went down
    CHECK(h.seen().key_events == 2);
    CHECK(h.seen().keys_down == 2);
    h.session.keyEvent(false, RETROK_a, 0, 0);
    CHECK(h.seen().keys_down == 1);
    h.session.releaseKeys();
    CHECK(h.seen().keys_down == 0);
    CHECK(h.seen().last_key == RETROK_LEFT);
    h.session.releaseKeys();
    CHECK(h.seen().key_events == 4);
    h.session.unload();
    CHECK_FALSE(h.session.wantsKeys());
}

TEST_CASE("the core gets no user name, and lights it can switch") {
    Harness h;
    h.load();
    CHECK(h.seen().username == 1); // answered, without one
    CHECK(h.seen().led == 2);
}

TEST_CASE("the core learns where a plain game file is") {
    Harness h;
    h.load();
    auto s = h.seen();
    REQUIRE(s.ext_count == 1);
    CHECK_FALSE(s.ext_in_archive);
    CHECK(std::string(s.ext_full_path) == pathToUtf8(h.rom));
    CHECK(std::string(s.ext_dir) == pathToUtf8(h.dir.path()));
    CHECK(std::string(s.ext_name) == "Sample Game");
    CHECK(std::string(s.ext_ext) == "rztest");
    CHECK(std::string(s.ext_archive_path).empty());
    CHECK(s.ext_size == 10);
    CHECK(s.ext_persistent);
    h.session.runFrame();
    CHECK_FALSE(h.seen().ext_outside); // only while loading
}

TEST_CASE("the core learns which archive a game came from") {
    Harness h;
    h.rom = h.dir / "Pack.zip";
    REQUIRE(retroz::file::writeAtomic(h.rom, zipOf("roms/Inner.rztest", "seed bytes")).empty());
    h.load();
    const auto s = h.seen();
    REQUIRE(s.ext_count == 1);
    CHECK(s.ext_in_archive);
    CHECK(std::string(s.ext_full_path).empty());
    CHECK(std::string(s.ext_archive_path) == pathToUtf8(h.rom));
    CHECK(std::string(s.ext_archive_file) == "roms/Inner.rztest");
    CHECK(std::string(s.ext_dir) == pathToUtf8(h.dir.path()));
    CHECK(std::string(s.ext_name) == "Pack");
    CHECK(std::string(s.ext_ext) == "rztest");
    CHECK(s.ext_size == 10);
}

TEST_CASE("a core can ask for one kind of file by path and read it through the frontend") {
    Harness h;
    h.load();
    const auto usual = h.hashAfter(5);

    h.session.setOptionOverride("testcore_fullpath", "enabled");
    h.load();
    auto s = h.seen();
    CHECK(s.vfs_version == 3);
    CHECK(s.vfs_read);
    CHECK(s.ext_size == 0);
    CHECK(std::string(s.ext_full_path) == pathToUtf8(h.rom));
    CHECK(h.hashAfter(5) == usual);

    // From an archive it gets a real file, gone again afterwards.
    h.rom = h.dir / "Pack.zip";
    REQUIRE(retroz::file::writeAtomic(h.rom, zipOf("Inner.rztest", "seed bytes")).empty());
    h.load();
    s = h.seen();
    CHECK(s.vfs_read);
    CHECK_FALSE(s.ext_in_archive);
    const std::filesystem::path extracted = retroz::platform::pathFromUtf8(s.ext_full_path);
    CHECK(extracted.filename() == "Inner.rztest");
    CHECK(std::filesystem::exists(extracted));
    CHECK(h.hashAfter(5) == usual);
    h.session.unload();
    CHECK_FALSE(std::filesystem::exists(extracted));
}

TEST_CASE("without the services option the test core's output is what it always was") {
    Harness h;
    h.load();
    const auto with = h.hashAfter(20);
    h.session.setOptionOverride("testcore_services", "disabled");
    h.load();
    CHECK(h.hashAfter(20) == with);
}

TEST_CASE("stopping the sound without a game doesn't stop the next game's") {
    Harness h;
    h.session.setOptionOverride("testcore_audio", "callback");
    h.session.setAudioActive(false); // the window was minimized, say
    h.load();
    h.session.runFrame();
    CHECK(h.seen().audio_state == 1);
    CHECK(h.seen().audio_calls > 0);
}

namespace {

// A microphone that hears 1, 2, 3...
struct FakeMicrophones {
    struct State {
        unsigned rate = 0;
        bool active = false, closed = false;
        int starts = 0;
    };
    std::vector<std::shared_ptr<State>> opened;

    emu::MicrophoneFactory factory() {
        return [this](unsigned rate) -> std::unique_ptr<emu::MicrophoneInput> {
            struct Input final : emu::MicrophoneInput {
                std::shared_ptr<State> state = std::make_shared<State>();
                std::int16_t next = 1;
                ~Input() override { state->closed = true; }
                void setActive(bool on) override {
                    state->active = on;
                    if (on) ++state->starts;
                }
                int read(std::int16_t* out, std::size_t count) override {
                    for (std::size_t i = 0; i < count; ++i) out[i] = next++;
                    return static_cast<int>(count);
                }
            };
            auto input = std::make_unique<Input>();
            input->state->rate = rate;
            opened.push_back(input->state);
            return input;
        };
    }
};

} // namespace

TEST_CASE("a core without microphone support in the frontend is told so") {
    Harness h;
    h.session.setOptionOverride("testcore_microphone", "enabled");
    h.load();
    h.session.runFrame();
    CHECK(h.seen().mic_version == 0);
    CHECK_FALSE(h.seen().mic_open);
}

TEST_CASE("the core's microphone listens only while the core has it on and the game runs") {
    Harness h;
    FakeMicrophones mics;
    h.session.openMicrophone = mics.factory();
    h.session.setOptionOverride("testcore_microphone", "enabled");
    h.load();
    REQUIRE(mics.opened.size() == 1);
    const auto mic = mics.opened[0];
    CHECK(h.seen().mic_version == RETRO_MICROPHONE_INTERFACE_VERSION);
    CHECK(h.seen().mic_rate == TESTCORE_MIC_RATE);
    CHECK(mic->rate == TESTCORE_MIC_RATE);
    h.session.runFrame();
    CHECK_FALSE(mic->active); // opened, but not turned on
    CHECK(h.seen().mic_read == -1);

    auto on = h.session.memory(RETRO_MEMORY_SYSTEM_RAM).subspan(202, 1);
    on[0] = 1;
    h.session.runFrame();
    CHECK(mic->active);
    CHECK(h.seen().mic_state == 1);
    CHECK(h.seen().mic_read == TESTCORE_MIC_SAMPLES);
    CHECK(h.seen().mic_first == 1);
    h.session.runFrame();
    CHECK(h.seen().mic_first == 1 + TESTCORE_MIC_SAMPLES);
    CHECK(mic->starts == 1);

    // The GUI opens: it stops, but the core still has it on.
    h.session.setAudioActive(false);
    CHECK_FALSE(mic->active);
    h.session.runFrame();
    CHECK(h.seen().mic_state == 1);
    CHECK(h.seen().mic_read == -1);
    h.session.setAudioActive(true);
    CHECK(mic->active);
    CHECK(mic->starts == 2);

    on[0] = 0;
    h.session.runFrame();
    CHECK_FALSE(mic->active);
    h.session.setAudioActive(false);
    h.session.setAudioActive(true);
    CHECK_FALSE(mic->active); // the core turned it off

    CHECK_FALSE(mic->closed);
    h.session.unload();
    CHECK(mic->closed);

    // The next game's is on from the start, though this one ended while stopped.
    h.load();
    REQUIRE(mics.opened.size() == 2);
    h.session.memory(RETRO_MEMORY_SYSTEM_RAM)[202] = 1;
    h.session.runFrame();
    CHECK(mics.opened[1]->active);
}

TEST_CASE("microphone handles: several, defaults, and ones that aren't open") {
    FakeMicrophones mics;
    retro_microphone_interface mic{};
    CHECK_FALSE(emu::provideMicrophone(mic, nullptr));
    CHECK(mic.open_mic == nullptr);
    REQUIRE(emu::provideMicrophone(mic, mics.factory()));

    auto* first = mic.open_mic(nullptr);
    const retro_microphone_params params{1'000'000};
    auto* second = mic.open_mic(&params);
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first != second);
    CHECK(mics.opened[0]->rate == 44100);
    CHECK(mics.opened[1]->rate == 192000);
    CHECK(mic.set_mic_state(second, true));
    CHECK_FALSE(mic.get_mic_state(first));
    CHECK(mic.get_mic_state(second));

    mic.close_mic(first);
    CHECK(mics.opened[0]->closed);
    CHECK_FALSE(mics.opened[1]->closed);
    std::int16_t sample = 0;
    retro_microphone_params got{};
    for (auto* bad : {first, static_cast<retro_microphone_t*>(nullptr)}) {
        mic.close_mic(bad);
        CHECK_FALSE(mic.set_mic_state(bad, true));
        CHECK_FALSE(mic.get_mic_state(bad));
        CHECK_FALSE(mic.get_params(bad, &got));
        CHECK(mic.read_mic(bad, &sample, 1) == -1);
    }
    CHECK(mic.read_mic(second, &sample, 1) == 1);
    emu::closeMicrophones();
    CHECK(mics.opened[1]->closed);
    CHECK(mic.open_mic(nullptr) == nullptr); // no game, no microphone
}
