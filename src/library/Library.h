// The games retroZ knows about, and the index file that remembers them between runs, so that the
// library can be drawn before the disk is looked at. The index is a cache: a missing or damaged
// one only costs a scan (Scan.h).
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::library {

inline constexpr std::string_view kSwitch = "switch"; // played in Eden, so not a systems::System

struct Game {
    std::size_t folder = 0;         // which of Index::folders it was found in
    std::filesystem::path relative; // its path inside that folder
    std::string console;            // systems::System::key or kSwitch; empty if nothing tells
    std::uint64_t size = 0;
    std::int64_t modified = 0; // seconds since 1970
    bool local = true;         // false: in the cloud, and playing it downloads it first

    std::string title() const; // the file name without its extension, as UTF-8
    bool operator==(const Game&) const = default;
};

struct Index {
    std::vector<std::filesystem::path> folders;
    std::vector<Game> games; // by folder, then path

    std::filesystem::path pathOf(const Game& game) const;
    bool operator==(const Index&) const = default;
};

std::string serialize(const Index& index);
// nullopt for anything serialize() didn't write, including a file cut short or changed.
std::optional<Index> parseIndex(std::string_view text);

// The same for a file. save() returns an error message, or empty.
std::optional<Index> loadIndex(const std::filesystem::path& file);
std::string saveIndex(const Index& index, const std::filesystem::path& file);

// The index for a changed list of folders: the games of folders still in it.
Index withFolders(const Index& index, std::span<const std::filesystem::path> folders);

// --- The folders the player chose (Settings::library, as UTF-8) ---
// Adds `folder` unless it, or a folder it is in, is there already; then returns false. Folders
// inside the new one are dropped, since it covers them.
bool addFolder(std::vector<std::string>& folders, const std::filesystem::path& folder);
bool removeFolder(std::vector<std::string>& folders, const std::filesystem::path& folder);

} // namespace retroz::library
