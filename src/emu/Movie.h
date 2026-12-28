#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

struct Content;
enum class MovieMode { Inactive, Recording, Playing };
enum class MovieStart { Now, Power, Reset };
enum class MovieChapter { Insert, Previous, Next };

std::optional<std::uint64_t> movieChecksum(const Content& primary,
                                          std::span<const Content> other);

// One input stream and the libretro state it starts from. All integer fields on disk are
// little-endian. Each frame stores its nonzero input values, with zeros implicit.
class Movie {
public:
    using Input = std::array<unsigned, 4>; // port, device, index, id

    MovieMode mode() const { return mode_; }
    std::uint32_t frame() const { return frame_; }
    std::uint8_t displayMode() const { return displayMode_; }
    std::span<const std::uint8_t> state() const;

    std::string record(const std::filesystem::path& path, std::uint64_t checksum,
                       std::string_view core, std::string_view version,
                       std::span<const std::uint8_t> state, std::uint8_t displayMode = 0);
    std::string play(const std::filesystem::path& path, std::uint64_t checksum,
                     std::string_view core, std::string_view version, std::string& warning);
    std::string stop();
    void clear();

    struct Chapter {
        std::uint32_t frame;
        std::size_t offset;
        std::vector<std::uint8_t> state;
    };
    bool insertChapter(std::vector<std::uint8_t> state);
    const Chapter* chapter(bool next) const;
    void seek(const Chapter& chapter);

    void beginFrame();
    std::optional<std::int16_t> input(const Input& key) const;
    void recordInput(const Input& key, std::int16_t value);
    // True on the last frame of playback. A recording that reaches the file limit is saved,
    // ending at the last complete frame.
    bool endFrame();

private:
    using Bytes = std::vector<std::uint8_t>;
    MovieMode mode_ = MovieMode::Inactive;
    std::filesystem::path path_;
    Bytes bytes_;
    std::map<Input, std::int16_t> inputs_;
    std::size_t stateOffset_ = 0;
    std::size_t stateSize_ = 0;
    std::size_t offset_ = 0;
    std::size_t streamEnd_ = 0;
    std::size_t chapterBytes_ = 0;
    std::vector<Chapter> chapters_;
    std::uint32_t frames_ = 0;
    std::uint32_t frame_ = 0;
    std::uint8_t displayMode_ = 0;
    bool inFrame_ = false;
    bool full_ = false;
    bool chaptersChanged_ = false;
};

} // namespace retroz::emu
