// Screenshots (MISC KEYS > SNAPSHOT): the core's own picture, without GUI or messages, named as
// ZSNES 1.51 named them (zip/zpng.c generate_image_filename).
#pragma once

#include "video/Frame.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

// <dir>/<rom stem>_00000.<ext>, with the first five-digit number not already taken.
std::optional<std::filesystem::path> nextSnapshotPath(const std::filesystem::path& dir,
                                                      const std::filesystem::path& rom,
                                                      std::string_view extension);

// A 24-bit uncompressed BMP (Grab_BMP_Data), for OPTIONS > SSHOTS: BMP.
std::vector<std::uint8_t> encodeBmp(const video::Frame& frame);

// Writes `frame` as PNG or BMP. Returns an error message, empty on success; `written` gets
// the file's path.
std::string saveSnapshot(const std::filesystem::path& dir, const std::filesystem::path& rom,
                         const video::Frame& frame, bool png, std::filesystem::path* written);

} // namespace retroz::emu
