// The library's pictures, read and resized on threads of their own, so that scrolling never waits
// for a disk. PNG and JPEG.
#pragma once

#include "library/ui/Pen.h"
#include "video/Frame.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace retroz::library::ui {

// Reads a picture: 0xAARRGGBB, straight alpha. nullopt if it isn't a PNG or JPEG, is damaged, or
// is over 8192 pixels a side.
std::optional<video::Frame> decodePicture(std::span<const std::uint8_t> bytes);
// Each pixel of the result is the average of the part of `picture` it covers, so small pictures
// stay crisp when enlarged and large ones don't shimmer.
video::Frame resize(const video::Frame& picture, Size size);

class Pictures {
public:
    // Keeps up to `budget` bytes of pictures that aren't on screen.
    explicit Pictures(std::size_t budget = 192 * 1024 * 1024) : budget_(budget) {}
    ~Pictures();
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    struct Found {
        const video::Frame* picture = nullptr; // null: not here yet. Valid until the next poll()
        bool failed = false;                   // it can't be read
    };
    // The picture fitted into `box`, or in another size while that is being made. Asks for it if
    // it isn't here yet.
    Found get(const std::filesystem::path& file, Size box);

    // Call once before each drawing. Pictures nobody asked for in the drawing before it are
    // no longer waited for, and old ones are dropped.
    void beginDrawing();
    // Takes in what the threads made. Whether anything arrived.
    bool poll();
    // The files may have changed: they are read again.
    void forget() { entries_.clear(); }
    void waitForAll(); // for tests

private:
    using Key = std::pair<std::filesystem::path, Size>;
    struct Entry {
        video::Frame picture;
        std::uint64_t used = 0; // the drawing that last asked for it
        bool ready = false;
    };
    void work();
    bool take(std::unique_lock<std::mutex>& lock, Key& job);

    std::size_t budget_;
    std::uint64_t drawing_ = 1;
    std::map<Key, Entry> entries_; // the main thread's

    std::mutex mutex_;
    std::condition_variable wake_, idle_;
    std::map<Key, std::uint64_t> wanted_; // with the drawing that asked last
    std::vector<std::pair<Key, video::Frame>> made_;
    std::size_t busy_ = 0;
    bool stop_ = false;
    std::vector<std::thread> threads_;
};

} // namespace retroz::library::ui
