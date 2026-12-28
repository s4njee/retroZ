#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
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

// --- Open files, for cores that read and write through the frontend (emu/Vfs.h) ---
struct CloseFile {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using Handle = std::unique_ptr<std::FILE, CloseFile>;

enum class Mode {
    Read,   // an existing file
    Create, // read and write a new file, or an existing one emptied
    Update, // read and write an existing file, keeping what is in it
};
// Null if the file can't be opened that way.
Handle open(const std::filesystem::path& path, Mode mode);
// `origin` is SEEK_SET, SEEK_CUR or SEEK_END. Positions past 2 GB work on every OS.
bool seek(std::FILE* file, std::int64_t offset, int origin);
std::int64_t tell(std::FILE* file); // -1 on an error
// Sets the file's length without moving the position.
bool truncate(std::FILE* file, std::int64_t length);

} // namespace retroz::file
