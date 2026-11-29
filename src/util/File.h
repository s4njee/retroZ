#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace retroz::file {

// Reads a whole file. Returns nullopt if it cannot be opened or read.
std::optional<std::vector<std::uint8_t>> readAll(const std::filesystem::path& path);

// Writes `data` to `path` atomically: the bytes go to a temporary file in the same directory,
// which then replaces `path`. A crash mid-write never leaves a truncated file behind.
// Creates the parent directory if needed. Returns an error message on failure, empty on success.
std::string writeAtomic(const std::filesystem::path& path, std::span<const std::uint8_t> data);

// Lowercased extension without the dot: "Game.SFC" -> "sfc". Empty if none.
std::string extensionLower(const std::filesystem::path& path);

} // namespace retroz::file
