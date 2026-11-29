#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

// "sfc|smc|swc" -> {"sfc", "smc", "swc"} (lowercased).
std::vector<std::string> splitExtensions(std::string_view list);

// Names of the files inside a .zip held in memory, or nullopt if it is not a valid zip.
std::optional<std::vector<std::string>> listZip(const std::vector<std::uint8_t>& zip);

// Extracts one named entry from a .zip held in memory.
std::optional<std::vector<std::uint8_t>> extractZip(const std::vector<std::uint8_t>& zip,
                                                    std::string_view entryName);

// A game ready to hand to retro_load_game.
struct Content {
    std::filesystem::path sourcePath; // what the user opened (the .zip, for archives)
    std::filesystem::path corePath;   // path given to the core (an extracted copy for archives
                                      // when the core needs a real file)
    std::string entryName;            // file inside the archive, empty otherwise
    std::string extension;            // extension of the actual game file, lowercase
    std::vector<std::uint8_t> data;   // file contents, empty when the core reads the file itself
    bool tempFile = false;            // corePath is ours to delete on unload

    bool fromArchive() const { return !entryName.empty(); }
};

// Opens `path` for a core. Zips are looked into unless the core accepts zips itself: the first
// entry for which `accepts(extension)` is true is used. If `needFullpath`, the core will open
// the file itself, so archive entries are extracted into `tempDir`.
// Returns an error message, or empty on success.
std::string openContent(const std::filesystem::path& path,
                        const std::function<bool(std::string_view ext)>& accepts, bool needFullpath,
                        const std::filesystem::path& tempDir, Content& out);

// Deletes an extracted temporary file, if any.
void releaseContent(Content& content);

} // namespace retroz::emu
