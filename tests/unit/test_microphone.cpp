// Recording through SDL (audio/MicrophoneCapture). SDL's "disk" driver stands in for the
// microphone and plays a file, so no test ever listens to a real one.
#include "TestUtil.h"
#include "audio/MicrophoneCapture.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using retroz::audio::MicrophoneCapture;
using retroz::audio::staleSamples;
using retroz::test::TempDir;

namespace {

// SDL audio with the disk driver, "recording" from `file`.
struct DiskAudio {
    bool ready = false;
    explicit DiskAudio(const std::filesystem::path& file) {
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk");
        SDL_SetHint(SDL_HINT_AUDIO_DISK_INPUT_FILE, retroz::platform::pathToUtf8(file).c_str());
        ready =
            SDL_InitSubSystem(SDL_INIT_AUDIO) && std::string(SDL_GetCurrentAudioDriver()) == "disk";
        if (!ready) MESSAGE("this SDL has no disk audio driver: skipped");
    }
    ~DiskAudio() {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
        SDL_ResetHint(SDL_HINT_AUDIO_DISK_INPUT_FILE);
    }
};

// 0x2020, give or take what resampling does to it.
bool isSound(int sample) { return sample > 0x2000 && sample < 0x2040; }

template <typename F>
bool within(std::chrono::milliseconds time, F&& done) {
    const auto end = std::chrono::steady_clock::now() + time;
    while (!done()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

} // namespace

TEST_CASE("old microphone sound is dropped, what a frame needs is kept") {
    CHECK(staleSamples(0, 735, 44100) == 0);
    CHECK(staleSamples(735, 735, 44100) == 0);
    CHECK(staleSamples(735 + 4410, 735, 44100) == 0); // 100 ms behind
    // A second behind: the read and 20 ms after it are left.
    CHECK(staleSamples(44100, 735, 44100) == 44100 - 735 - 882);
    CHECK(staleSamples(4000, 0, 4000) == 4000 - 80);
}

TEST_CASE("the microphone gives what the device records, and nothing while off") {
    TempDir dir;
    // Every byte the same, so that a sample is 0x2020 whatever the device's channels are.
    const std::vector<std::uint8_t> sound(4'000'000, 0x20);
    REQUIRE(retroz::file::writeAtomic(dir / "in.raw", sound).empty());
    const DiskAudio audio(dir / "in.raw");
    if (!audio.ready) return;

    MicrophoneCapture mic(16000);
    std::array<std::int16_t, 160> samples{};
    // Silence while the device starts, then the file's sound.
    const auto hears = [&] {
        samples.fill(0);
        const int got = mic.read(samples.data(), samples.size());
        CHECK(got >= 0);
        return got > 0 && std::all_of(samples.begin(), samples.begin() + got, isSound);
    };
    CHECK(mic.read(samples.data(), samples.size()) == -1);
    mic.setActive(true);
    CHECK(within(5s, hears));
    // It keeps up with the clock: not much more than 100 ms of sound is ever waiting.
    std::this_thread::sleep_for(400ms);
    int waiting = 0;
    for (int got = 0; (got = mic.read(samples.data(), samples.size())) > 0;) waiting += got;
    CHECK(waiting > 0);
    CHECK(waiting < 16000 / 4);
    mic.setActive(false);
    CHECK(mic.read(samples.data(), samples.size()) == -1);
    mic.setActive(true); // opens the device anew
    CHECK(within(5s, hears));
}

TEST_CASE("without a microphone reads fail until one is plugged in") {
    TempDir dir;
    const DiskAudio audio(dir / "missing.raw");
    if (!audio.ready) return;
    {
        MicrophoneCapture mic(16000, 50ms);
        std::int16_t sample = 0;
        mic.setActive(true);
        CHECK(within(5s, [&] { return mic.read(&sample, 1) == -1; }));
        mic.setActive(false);
        mic.setActive(true);
        CHECK(within(5s, [&] { return mic.read(&sample, 1) == -1; }));

        // One is plugged in: it is found without the core doing anything.
        REQUIRE(retroz::file::writeAtomic(dir / "missing.raw",
                                          std::vector<std::uint8_t>(4'000'000, 0x20))
                    .empty());
        CHECK(within(5s, [&] { return mic.read(&sample, 1) == 1 && isSound(sample); }));
    }
}

TEST_CASE("a microphone never turned on, or closed while starting, closes cleanly") {
    TempDir dir;
    REQUIRE(retroz::file::writeAtomic(dir / "in.raw", std::vector<std::uint8_t>(1000, 0)).empty());
    const DiskAudio audio(dir / "in.raw");
    if (!audio.ready) return;
    {
        const MicrophoneCapture never(44100);
    }
    for (int i = 0; i < 5; ++i) {
        MicrophoneCapture mic(44100);
        mic.setActive(true);
        if (i % 2 != 0) mic.setActive(false);
    }
}
