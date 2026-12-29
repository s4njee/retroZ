#include "app/Pacing.h"
#include "audio/AudioOutput.h"
#include "audio/RateControl.h"

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <doctest.h>

#include <array>
#include <chrono>
#include <thread>

using retroz::audio::RateControl;

TEST_CASE("rate control is neutral at the target") {
    CHECK(RateControl{}.ratio(0.064, 0.064) == doctest::Approx(1.0));
}

TEST_CASE("a fuller queue plays faster, an emptier one slower") {
    const RateControl rc;
    CHECK(rc.ratio(0.096, 0.064) > 1.0);
    CHECK(rc.ratio(0.032, 0.064) < 1.0);
    CHECK(rc.ratio(0.096, 0.064) == doctest::Approx(1.0025));
}

TEST_CASE("the queue level is 50% at the target and low at a quarter of it") {
    using retroz::audio::queueLevel;
    CHECK(queueLevel(0.064, 0.064).percent == 50);
    CHECK_FALSE(queueLevel(0.064, 0.064).low);
    CHECK(queueLevel(0.0, 0.064).percent == 0);
    CHECK(queueLevel(0.0, 0.064).low);
    CHECK(queueLevel(0.016, 0.064).low);
    CHECK_FALSE(queueLevel(0.017, 0.064).low);
    CHECK(queueLevel(9.0, 0.064).percent == 100);
    CHECK(queueLevel(1.0, 0.0).percent == 0);
    // Just before a frame's sound arrives at the shortest usual latency.
    CHECK_FALSE(queueLevel(0.032 - 1.0 / 60, 0.032).low);
}

TEST_CASE("rate control never exceeds its maximum deviation") {
    const RateControl rc;
    CHECK(rc.ratio(10.0, 0.064) == doctest::Approx(1.005));
    CHECK(rc.ratio(0.0, 0.064) == doctest::Approx(0.995));
    CHECK(rc.ratio(0.05, 0.0) == doctest::Approx(1.0));
}

TEST_CASE("verbose playback counts requests that run out of queued samples") {
    using namespace std::chrono_literals;
    struct DummyAudio {
        DummyAudio() {
            SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
            ready = SDL_InitSubSystem(SDL_INIT_AUDIO);
        }
        ~DummyAudio() {
            if (ready) SDL_QuitSubSystem(SDL_INIT_AUDIO);
            SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
        }
        bool ready = false;
    } dummy;
    if (!dummy.ready) return;

    retroz::audio::AudioOutput output;
    REQUIRE(output.open(48000, 32, true));
    CHECK(output.playbackShortfalls() == 0);
    const std::array<std::int16_t, 4800 * 2> silence{};
    output.push(silence.data(), silence.size() / 2);
    output.update();
    REQUIRE(output.playing());

    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (output.playbackShortfalls() == 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(5ms);
    }
    CHECK(output.playbackShortfalls() > 0);
    output.close();
    CHECK(output.playbackShortfalls() > 0);
}

TEST_CASE("VSync pacing only when the display is within 1% of the core rate") {
    CHECK(retroz::shouldSyncToVsync(60.0, 60.0988));  // SNES on a 60 Hz display
    CHECK(retroz::shouldSyncToVsync(59.94, 60.0988)); // NTSC-ish display
    CHECK_FALSE(retroz::shouldSyncToVsync(144.0, 60.0988));
    CHECK_FALSE(retroz::shouldSyncToVsync(50.0, 60.0988));
    CHECK_FALSE(retroz::shouldSyncToVsync(0.0, 60.0)); // unknown refresh rate
}

TEST_CASE("VSync that runs at another display's rate is noticed") {
    const auto notices = [](double hz, double expected) {
        retroz::SwapWatch watch;
        for (int i = 1; i <= static_cast<int>(hz); ++i) {
            if (watch.tooFast(static_cast<std::uint64_t>(i * 1e9 / hz), expected)) return true;
        }
        return false;
    };
    CHECK(notices(165.0, 60.0));
    CHECK(notices(75.0, 60.0));
    CHECK_FALSE(notices(60.0, 60.0));
    CHECK_FALSE(notices(60.6, 60.0));
    CHECK_FALSE(notices(30.0, 60.0));
    CHECK_FALSE(notices(165.0, 165.0));
}
