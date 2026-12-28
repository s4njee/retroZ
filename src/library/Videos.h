// Plays the library's videos: each on a thread of its own that reads a few pictures ahead, so the
// screen never waits for one. The reading is done by retroz-video (RetrozVideo.h), a library
// opened at run time; without it nothing plays, and the library shows stills.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace retroz::library {

// 8-bit Y, U and V without gaps between their rows; U and V have half the size, rounded up.
struct VideoPicture {
    int width = 0, height = 0;
    double pixelAspect = 1; // the width of a pixel for a height of 1
    bool fullRange = false; // 0..255 instead of 16..235
    bool bt709 = false;     // HD video's colors instead of SD's
    double time = 0;        // seconds since the video was opened; goes on when it starts again
    std::array<std::vector<std::uint8_t>, 3> planes;
};

// Where a video's sound goes.
class VideoSound {
public:
    virtual ~VideoSound() = default;
    virtual double queued() = 0; // seconds that weren't heard yet
    // Left and right in turn.
    virtual void play(std::span<const float> samples, int rate) = 0;
    virtual void stop() = 0; // at once
};

class Videos {
public:
    // The most that play at once (docs/library-video-spike.md).
    static constexpr std::size_t kMost = 12;
    // How long a video is wanted before it starts, so that moving through the grid starts none.
    static constexpr std::uint64_t kDelayNs = 400'000'000;

    // Opens the first of `libraries` that works. `sound` may be null.
    explicit Videos(const std::vector<std::filesystem::path>& libraries,
                    VideoSound* sound = nullptr);
    ~Videos();
    Videos(const Videos&) = delete;
    Videos& operator=(const Videos&) = delete;

    bool available() const { return api_ != nullptr; }

    struct Want {
        std::filesystem::path file;
        bool sound = false; // for one video at most
        bool operator==(const Want&) const = default;
    };
    // Call for every drawing, with the time in nanoseconds: starts and stops videos so that those
    // in `wants` play, the first ones if they are too many, and moves them on.
    void update(std::span<const Want> wants, std::uint64_t now);

    struct Playing {
        std::filesystem::path file;
        const VideoPicture* picture; // the one to show now
        std::uint64_t revision;      // another number for each picture
    };
    // The videos that have a picture to show. Valid until the next update().
    const std::vector<Playing>& playing() const { return playing_; }
    // Those that are open, with a picture or not.
    std::size_t open() const { return players_.size(); }

private:
    struct Api;
    struct Player;
    static void run(const std::shared_ptr<const Api>& api, const std::shared_ptr<Player>& player);
    void stop(const std::shared_ptr<Player>& player);
    void moveOn(Player& player, std::uint64_t now);

    std::shared_ptr<const Api> api_;
    VideoSound* sound_;
    const Player* heard_ = nullptr;
    std::map<std::filesystem::path, std::uint64_t> since_; // when each was first wanted
    std::map<std::filesystem::path, std::shared_ptr<Player>> players_;
    std::set<std::filesystem::path> broken_;
    std::vector<Playing> playing_;
    std::vector<std::pair<std::shared_ptr<Player>, std::thread>> threads_;
    std::uint64_t revision_ = 0;
};

// Where retroz-video may be: beside retroZ, in its package, or where the system keeps libraries.
std::vector<std::filesystem::path> videoLibraries();

} // namespace retroz::library
