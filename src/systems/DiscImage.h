// Reads the first data track of a disc image, to see which system the disc is for. The cores
// read the discs they play themselves.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::systems {

inline constexpr std::size_t kDiscSector = 2048;

class DiscTrack {
public:
    virtual ~DiscTrack() = default;
    // Reads the 2048 bytes of user data in a sector, counted from the start of the track.
    // Returns false past the track's end, or where the image is damaged.
    virtual bool read(std::uint32_t sector, std::span<std::uint8_t, kDiscSector> out) = 0;
};

// Opens a .chd or a .cue's track file, by `extension` (lowercase). Null for anything else, and
// for an image that can't be read: damaged, without a data track, made from a parent .chd, or
// a .chd older than version 5 (from before 2012).
std::unique_ptr<DiscTrack> openDiscTrack(const std::filesystem::path& path,
                                         std::string_view extension);

// Random access to a file's bytes, so that the fuzzer can read from memory.
class ByteSource {
public:
    virtual ~ByteSource() = default;
    virtual std::uint64_t size() const = 0;
    // Returns how many bytes it read; fewer than asked for only at the end or on an error.
    virtual std::size_t read(std::uint64_t offset, std::span<std::uint8_t> out) = 0;
};
std::unique_ptr<DiscTrack> openChd(std::unique_ptr<ByteSource> file);
std::unique_ptr<DiscTrack> openChd(std::vector<std::uint8_t> bytes);

// Where a cue sheet's first data track is.
struct CueTrack {
    std::string file;            // as the sheet spells it
    std::uint64_t offset = 0;    // of the track's first sector (its INDEX 01), in bytes
    std::size_t sectorBytes = 0; // each sector's length in the file
    std::size_t dataOffset = 0;  // of the user data in a sector...
    bool raw = false;            // ...unless the sector's own header says where
};
std::optional<CueTrack> firstDataTrack(std::string_view cueSheet);
std::vector<std::string> cueFiles(std::string_view cueSheet);
std::filesystem::path cueDataFile(const std::filesystem::path& path);

} // namespace retroz::systems
