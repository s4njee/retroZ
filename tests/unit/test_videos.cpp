// The library's videos: when they start and stop, their clock and their sound, with a stand-in
// for retroz-video (tests/testvideo). With RETROZ_VIDEO_LIBRARY set to a real one
// (tools/build-video-runtime.sh), it reads the clips in tests/data/video.
#include "TestUtil.h"
#include "library/Videos.h"
#include "util/Log.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using retroz::library::Videos;

namespace {

constexpr std::uint64_t kMs = 1'000'000;

// A device that plays at the test's clock.
struct Speaker : retroz::library::VideoSound {
    explicit Speaker(const std::uint64_t& clock) : now(clock) {}
    const std::uint64_t& now;
    std::vector<float> heard; // the left side
    int rate = 0;
    int stops = 0;
    double end = 0; // when what it has is over
    double time() const { return static_cast<double>(now) / 1e9; }
    double queued() override { return std::max(end - time(), 0.0); }
    void play(std::span<const float> samples, int at) override {
        rate = at;
        end = std::max(end, time()) + static_cast<double>(samples.size()) / 2 / at;
        for (std::size_t i = 0; i < samples.size(); i += 2) heard.push_back(samples[i]);
    }
    void stop() override {
        ++stops;
        end = 0;
    }
};

struct Fixture {
    retroz::test::TempDir dir;
    std::uint64_t now = 5000 * kMs;
    Speaker speaker{now};
    Videos videos;
    std::vector<Videos::Want> wants;

    explicit Fixture(const fs::path& library = RETROZ_TESTVIDEO_PATH)
        : videos({dir / "missing", library}, &speaker) {}

    fs::path video(const std::string& name, int pictures, bool sound = false,
                   const char* end = "end") {
        std::ofstream(dir / name) << "video " << pictures << ' ' << (sound ? 1 : 0) << ' ' << end;
        return dir / name;
    }
    // Updates at this time until something is so: the reading takes its own time.
    bool until(const std::function<bool()>& so) {
        for (int i = 0; i < 4000; ++i) {
            videos.update(wants, now);
            if (so()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
    int shown() const { // which picture; -1: none
        return videos.playing().empty() ? -1 : videos.playing()[0].picture->planes[0][0];
    }
    bool start() {
        videos.update(wants, now);
        now += Videos::kDelayNs;
        return until([&] { return shown() == 0; });
    }
};

} // namespace

TEST_CASE("without retroz-video, or with another library, no video plays") {
    Fixture f(RETROZ_BADCORE_PATH);
    CHECK_FALSE(f.videos.available());
    f.wants = {{f.video("a.mp4", 5)}};
    f.videos.update(f.wants, f.now);
    f.videos.update(f.wants, f.now + 1000 * kMs);
    CHECK(f.videos.open() == 0);
    CHECK(f.videos.playing().empty());
}

TEST_CASE("a video starts after it was wanted for a moment, and stops at once") {
    Fixture f;
    REQUIRE(f.videos.available());
    const auto a = f.video("a.mp4", 5), b = f.video("b.mp4", 5);
    f.wants = {{a}};
    f.videos.update(f.wants, f.now);
    f.videos.update(f.wants, f.now += 399 * kMs);
    CHECK(f.videos.open() == 0);
    // Another one's moment starts anew.
    f.wants = {{b}};
    f.videos.update(f.wants, f.now += 1 * kMs);
    f.videos.update(f.wants, f.now += 399 * kMs);
    CHECK(f.videos.open() == 0);
    f.now += 1 * kMs;
    REQUIRE(f.until([&] { return f.shown() == 0; }));
    CHECK(f.videos.playing()[0].file == b);
    f.videos.update({}, f.now);
    CHECK(f.videos.open() == 0);
    CHECK(f.videos.playing().empty());
}

TEST_CASE("a video keeps its time, and starts again at its end") {
    Fixture f;
    f.wants = {{f.video("a.mp4", 5, true), true}};
    REQUIRE(f.start());
    auto revision = f.videos.playing()[0].revision;
    f.now += 99 * kMs;
    // The decoder publishes a picture before it reads the following sound packet.
    // At 99 ms it can queue the third packet before the second picture is due.
    REQUIRE(f.until([&] { return f.speaker.heard.size() >= 300; }));
    CHECK(f.shown() == 0);
    CHECK(f.videos.playing()[0].revision == revision);

    const auto checkNext = [&](int index) {
        CAPTURE(index);
        REQUIRE(f.until([&] {
            const auto& playing = f.videos.playing();
            return !playing.empty() && playing.front().revision > revision;
        }));
        ++revision;
        CHECK(f.videos.playing()[0].revision == revision);
        CHECK(f.shown() == index % 5);
        CHECK(f.videos.playing()[0].picture->time == doctest::Approx(index / 10.0));
    };
    for (int i = 1; i < 23; ++i) {
        f.now += (i == 1 ? 6 : 100) * kMs;
        checkNext(i);
    }
    // After a pause it goes on where it was instead of rushing.
    f.now += 60'000 * kMs;
    checkNext(23);
}

TEST_CASE("no more videos than the limit play, the first ones") {
    Fixture f;
    for (int i = 0; i < 15; ++i) {
        f.wants.push_back({f.video("v" + std::to_string(i) + ".mp4", 3)});
    }
    f.videos.update(f.wants, f.now);
    f.now += Videos::kDelayNs;
    REQUIRE(f.until([&] { return f.videos.playing().size() == Videos::kMost; }));
    CHECK(f.videos.open() == Videos::kMost);
    CHECK(f.videos.playing()[0].file == f.wants[0].file);
    CHECK(f.videos.playing()[11].file == f.wants[11].file);
}

TEST_CASE("a broken video is said once; of a damaged one the good part plays") {
    std::vector<std::string> warnings;
    const auto sink = retroz::log::addSink([&](retroz::log::Level level, std::string_view message) {
        if (level == retroz::log::Level::Warn) warnings.emplace_back(message);
    });
    {
        Fixture f;
        std::ofstream(f.dir / "broken.mp4") << "nothing";
        f.wants = {{f.dir / "broken.mp4"}, {f.video("cut.mp4", 2, false, "damage")}};
        f.videos.update(f.wants, f.now);
        f.now += Videos::kDelayNs;
        REQUIRE(f.until([&] { return f.videos.open() == 1 && f.shown() == 0; }));
        f.now += 100 * kMs;
        CHECK(f.until([&] { return f.shown() == 1; }));
        f.now += 100 * kMs;
        CHECK(f.until([&] { return f.shown() == 0; }));
        // Not tried again, however often it is wanted.
        f.videos.update({}, f.now);
        f.videos.update(f.wants, f.now += 1000 * kMs);
        f.videos.update(f.wants, f.now += 1000 * kMs);
        CHECK(f.videos.open() == 1);
    }
    retroz::log::removeSink(sink);
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].find("broken.mp4 can't be played") != std::string::npos);
}

TEST_CASE("the sound of one video is played with its pictures") {
    Fixture f;
    const auto a = f.video("a.mp4", 4, true), b = f.video("b.mp4", 4, true);
    f.wants = {{a, true}, {b, false}};
    REQUIRE(f.start());
    REQUIRE(f.until([&] { return f.speaker.heard.size() >= 200; }));
    CHECK(f.speaker.rate == 1000);
    CHECK(f.speaker.heard[0] == 0);
    CHECK(f.speaker.heard[199] == 1);
    for (int i = 1; i < 8; ++i) {
        f.now += 100 * kMs;
        REQUIRE(f.until([&] { return f.speaker.heard.size() >= 200u + 100u * unsigned(i); }));
    }
    // A sample for every moment, over the end of the video too: nothing was left out or added.
    for (std::size_t i = 0; i < 900; ++i) {
        CAPTURE(i);
        REQUIRE(f.speaker.heard[i] == static_cast<float>(i / 100 % 4));
    }
    // Sound that would come late is left out.
    const auto before = f.speaker.heard.size();
    f.now += 100 * kMs;
    f.speaker.end = f.speaker.time() + 5;
    f.until([&] { return f.shown() == 8 % 4; });
    CHECK(f.speaker.heard.size() == before);
    // The other one's, and none.
    const int stops = f.speaker.stops;
    f.wants = {{a, false}, {b, false}};
    f.videos.update(f.wants, f.now);
    CHECK(f.speaker.stops == stops + 1);
    f.now += 100 * kMs;
    f.until([&] { return f.shown() == 9 % 4; });
    CHECK(f.speaker.heard.size() == before);
}

TEST_CASE("retroz-video reads H.264 with AAC and MP3 sound") {
    const char* library = SDL_getenv("RETROZ_VIDEO_LIBRARY");
    if (!library || !*library) {
        MESSAGE("RETROZ_VIDEO_LIBRARY isn't set; skipped");
        return;
    }
    const fs::path clips = RETROZ_TEST_VIDEOS;
    for (const char* name : {"aac.mp4", "mp3.mp4"}) {
        CAPTURE(name);
        Fixture f(library);
        REQUIRE(f.videos.available());
        f.wants = {{clips / name, true}};
        f.videos.update(f.wants, f.now);
        f.now += Videos::kDelayNs;
        REQUIRE(f.until([&] { return !f.videos.playing().empty(); }));
        const auto& picture = *f.videos.playing()[0].picture;
        CHECK(picture.width == 160);
        CHECK(picture.height == 120);
        CHECK(picture.pixelAspect == doctest::Approx(1));
        // Red, in the colors of SD video
        CHECK(std::abs(picture.planes[0][5000] - 81) <= 2);
        CHECK(std::abs(picture.planes[1][1000] - 90) <= 2);
        CHECK(std::abs(picture.planes[2][1000] - 240) <= 2);
        // Two rounds of a second each, as fast as it reads.
        for (int i = 0; i < 60; ++i) {
            f.now += 33 * kMs;
            const double due = i * 0.033;
            // Both decoders run on the reader thread. Give sound its own readiness check
            // before advancing the test clock, so late packets aren't discarded under load.
            REQUIRE(f.until([&] {
                return f.videos.playing()[0].picture->time >= due - 0.05 &&
                       f.speaker.queued() >= 0.05;
            }));
        }
        CHECK(f.speaker.rate == 44100);
        CHECK(f.speaker.heard.size() > 80'000);
        double loudest = 0;
        for (const float s : f.speaker.heard) loudest = std::max(loudest, std::abs(double{s}));
        CHECK(loudest > 0.08); // FFmpeg's test tone is at 1/8
        CHECK(loudest < 0.2);
    }
    Fixture f(library);
    std::ofstream(f.dir / "text.mp4") << "not a video";
    f.wants = {{f.dir / "text.mp4"}, {clips / "yuv444.mp4"}, {f.dir / "none.mp4"}};
    f.videos.update(f.wants, f.now);
    f.now += Videos::kDelayNs;
    CHECK(f.until([&] { return f.videos.open() == 0; }));
}
