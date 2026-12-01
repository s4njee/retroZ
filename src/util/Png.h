#pragma once

#include "video/Frame.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace retroz::png {

// Encodes a 0xFFRRGGBB frame as an 8-bit RGB PNG.
std::vector<std::uint8_t> encode(const video::Frame& frame);

// Decodes an 8-bit RGB or RGBA, non-interlaced PNG (what retroZ and most screenshot tools
// write) into 0xFFRRGGBB pixels, or 0xAARRGGBB when preserveAlpha is set. Returns nullopt and
// sets `error` otherwise.
std::optional<video::Frame> decode(std::span<const std::uint8_t> bytes, std::string* error,
                                   bool preserveAlpha = false);

// Writes `frame` to `path` atomically. Returns an error message, empty on success.
std::string write(const std::filesystem::path& path, const video::Frame& frame);
std::optional<video::Frame> read(const std::filesystem::path& path, std::string* error);

} // namespace retroz::png
