// Savestate files: ZSNES 1.51's slot naming (zstate.c zst_name) around a retroZ container that
// holds the core's retro_serialize data, the core that wrote it and a thumbnail.
#pragma once

#include "video/Frame.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace retroz::emu {

// ZSNES's 100 slots: 0-9 on each of ten "slot levels" (current_zst, 0..99).
inline constexpr int kStateSlots = 100;
// The automatic state of SAVE OPTIONS > AUTO STATE SAVE/LOAD (ZSNES's .zss).
inline constexpr int kAutoState = -1;

// zst_name: slot 0 is ".zst", 1-9 ".zs1".."zs9", 10-99 ".z10".."z99"; the auto state ".zss".
std::string stateExtension(int slot);
// <dir>/<rom stem>.<extension>
std::filesystem::path statePath(const std::filesystem::path& dir, const std::filesystem::path& rom,
                                int slot);

// The 64x56 picture ZSNES stored at the end of each state (CapturePicture).
inline constexpr unsigned kThumbnailWidth = 64;
inline constexpr unsigned kThumbnailHeight = 56;

// CapturePicture: averages two pixels, two columns apart, on two consecutive lines, for every
// fourth column and line of the 256x224 picture. Frames of other sizes are first sampled to
// 256x224 (nearest neighbor), so every system gets a full-frame thumbnail.
video::Frame captureThumbnail(const video::Frame& game);

struct StateInfo {
    std::string coreName;
    std::string coreVersion;
    std::int64_t timestamp = 0; // seconds since the Unix epoch
    video::Frame thumbnail;     // empty, or kThumbnailWidth x kThumbnailHeight
};

struct StateFile {
    StateInfo info;
    std::vector<std::uint8_t> payload; // retro_serialize data
};

// The file format, all integers little-endian:
//   "RZSTATE\x1A"   magic (8 bytes)
//   u32             format version (1 for plain, 2 for deflated)
//   i64             timestamp
//   u16 + bytes     core name (UTF-8)
//   u16 + bytes     core version (UTF-8)
//   u16, u16        thumbnail width and height (0 x 0 for none)
//   w*h*3 bytes     thumbnail, RGB
//   u64             original payload size (version 2 only)
//   u64 + bytes     stored payload
inline constexpr std::uint32_t kStateFormatVersion = 1;

std::vector<std::uint8_t> encodeState(const StateInfo& info, std::span<const std::uint8_t> payload);
// Returns nullopt and sets `error` for anything that isn't a complete retroZ state.
std::optional<StateFile> decodeState(std::span<const std::uint8_t> bytes, std::string& error);
// Reads the thumbnail without inflating the core's state.
video::Frame stateThumbnail(std::span<const std::uint8_t> bytes);

} // namespace retroz::emu
