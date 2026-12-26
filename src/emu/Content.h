#pragma once

#include "emu/Patch.h"
#include "systems/Systems.h"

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

// The game selected for automatic launch. Keep the archive and member index so core loading
// uses the same entry as detection, including in mixed-system archives.
struct ContentSelection {
    const systems::System* system = nullptr;
    std::string extension;
    // The systems a disc image could be for when no check recognized it (systems::Identified), for
    // the player to choose from. `system` is a guess then.
    std::vector<const systems::System*> choices;
    std::optional<unsigned> zipIndex;
    std::vector<std::uint8_t> zip;
};

std::string detectContent(const std::filesystem::path& path, ContentSelection& out);
// A disc image's .bin (or .img) opened directly: the .cue beside it when there is one, so the
// core gets every track. Any other path is returned as it is.
std::filesystem::path preferCueSheet(const std::filesystem::path& path);
inline constexpr std::string_view kUnsupportedFile = "Unsupported file";

// A game ready to hand to retro_load_game.
struct Content {
    std::filesystem::path sourcePath;    // what the user opened (the .zip, for archives)
    std::filesystem::path corePath;      // path given to the core (an extracted copy for archives
                                         // when the core needs a real file)
    std::string entryName;               // file inside the archive, empty otherwise
    std::string extension;               // extension of the actual game file, lowercase
    std::vector<std::uint8_t> data;      // file contents, empty when the core reads the file itself
    std::filesystem::path tempDirectory; // owned copy, removed on unload
    // Soft-patching: the patch found for the game ("Game.bps", or "Game.zip/Game.ips" inside an
    // archive), what happened, and why when it wasn't applied.
    std::string patchName;
    std::optional<PatchStatus> patchStatus;
    std::string patchError;

    bool fromArchive() const { return !entryName.empty(); }
    bool patched() const { return patchStatus == PatchStatus::Applied; }
};

// Opens `path` for a core. Zips are looked into unless the core accepts zips itself: the first
// entry for which `accepts(extension)` is true is used. If `needFullpath(extension)`, the core
// will open the file itself, so archive entries are extracted into `tempDir`.
//
// With `autoPatch`, an IPS, UPS or BPS patch for the game is applied in memory (Patch.h): one
// next to `path` with the same name (Game.sfc + Game.bps; for an archive, the archive's or the
// member's name), else one inside the archive next to the member. BPS is preferred, then UPS,
// then IPS. A patch for another game, or a broken one, leaves the game unpatched; `out` says
// which. Disc images aren't patched. A core that reads the file itself gets a patched copy in
// `tempDir`.
// Returns an error message, or empty on success.
std::string openContent(const std::filesystem::path& path,
                        const std::function<bool(std::string_view ext)>& accepts,
                        const std::function<bool(std::string_view ext)>& needFullpath,
                        const std::filesystem::path& tempDir, Content& out,
                        const ContentSelection* selection = nullptr, bool blockExtract = false,
                        bool autoPatch = false);
// The same for every extension.
inline std::string openContent(const std::filesystem::path& path,
                               const std::function<bool(std::string_view ext)>& accepts,
                               bool needFullpath, const std::filesystem::path& tempDir,
                               Content& out, const ContentSelection* selection = nullptr,
                               bool blockExtract = false, bool autoPatch = false) {
    const std::function<bool(std::string_view)> rule = [=](std::string_view) {
        return needFullpath;
    };
    return openContent(path, accepts, rule, tempDir, out, selection, blockExtract, autoPatch);
}

// Deletes an extracted temporary file, if any.
void releaseContent(Content& content);

} // namespace retroz::emu
