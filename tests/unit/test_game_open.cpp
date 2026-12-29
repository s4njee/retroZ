#include "app/GameOpen.h"

#include "TestUtil.h"

#include <doctest.h>

#include <chrono>
#include <fstream>
#include <future>
#include <memory>
#include <thread>

namespace {
using namespace std::chrono_literals;
namespace fs = std::filesystem;

struct DelayedCheck {
    std::promise<void> entered;
    std::shared_future<void> release;
    std::promise<bool> stopped;

    retroz::GameFile operator()(const fs::path& path, std::stop_token stop) {
        if (path == "slow.nes") {
            entered.set_value();
            release.wait();
            stopped.set_value(stop.stop_requested());
        }
        retroz::GameFile game;
        game.requested = path;
        game.readable = true;
        return game;
    }
};
} // namespace

TEST_CASE("Game opening replaces a cancelled request while its file check is blocked") {
    std::promise<void> release;
    auto check = std::make_shared<DelayedCheck>();
    check->release = release.get_future().share();
    auto entered = check->entered.get_future();
    auto stopped = check->stopped.get_future();
    retroz::GameOpen open([check](const fs::path& path, std::stop_token stop,
                                  retroz::GameCheckOptions) { return (*check)(path, stop); });

    open.request("slow.nes");
    const auto firstStarted = entered.wait_for(2s);
    CHECK_FALSE(open.poll().has_value());
    open.cancel();
    CHECK_FALSE(open.pending());
    open.request("next.nes");
    CHECK(open.pending());

    std::optional<retroz::GameFile> result;
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!(result = open.poll()) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    release.set_value();
    REQUIRE(firstStarted == std::future_status::ready);
    REQUIRE(stopped.wait_for(2s) == std::future_status::ready);
    CHECK(stopped.get());
    REQUIRE(result.has_value());
    CHECK(result->requested == "next.nes");
    CHECK(result->readable);
    CHECK_FALSE(open.pending());
    CHECK_FALSE(open.poll().has_value());
}

TEST_CASE("Game opening reports an unavailable disc or track named by a playlist") {
    const retroz::test::TempDir dir;
    const auto playlist = dir / "Album.m3u";
    const auto cue = dir / "disc" / "One.cue";
    const auto firstTrack = cue.parent_path() / "Data.iso";
    const auto secondTrack = cue.parent_path() / fs::path(u8"Café audio.bin");
    const auto secondDisc = dir / "Another disc.chd";
    fs::create_directories(cue.parent_path());
    std::ofstream(playlist, std::ios::binary) << "\xef\xbb\xbf#EXTM3U\r\n"
                                                 "disc/One.cue\r\n"
                                                 "#EXTINF:0,Second disc\r\n"
                                                 "Another disc.chd\r\n";
    std::ofstream(cue, std::ios::binary) << "FILE \"Data.iso\" BINARY\r\n"
                                            "  TRACK 01 MODE1/2048\r\n"
                                            "    INDEX 01 00:00:00\r\n"
                                            "file\t \"Caf\xc3\xa9 audio.bin\" BINARY\r\n"
                                            "  TRACK 02 AUDIO\r\n"
                                            "    INDEX 01 00:00:00\r\n";
    std::ofstream(firstTrack).put('\0');

    const auto checkCue = retroz::checkGameFile(cue);
    CHECK_FALSE(checkCue.readable);
    CHECK(checkCue.unavailable == secondTrack);

    std::ofstream(secondDisc).put('\0');
    const auto checkPlaylist = retroz::checkGameFile(playlist);
    CHECK_FALSE(checkPlaylist.readable);
    CHECK(checkPlaylist.unavailable == secondTrack);

    std::ofstream(secondTrack).put('\0');
    fs::remove(secondDisc);
    const auto checkWithoutDisc = retroz::checkGameFile(playlist);
    CHECK_FALSE(checkWithoutDisc.readable);
    CHECK(checkWithoutDisc.unavailable == secondDisc);

    std::ofstream(secondDisc).put('\0');
    const auto restored = retroz::checkGameFile(playlist);
    CHECK(restored.readable);
    CHECK(restored.unavailable.empty());
}
