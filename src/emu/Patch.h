// Soft-patching: applies an IPS, UPS or BPS patch to a game in memory at load time, as ZSNES
// did for IPS (CONFIG > OPTIONS > ENABLE IPS AUTO-PATCHING). The file on disk never changes.
//
//   IPS  "PATCH", then records (3-byte offset, 2-byte length, data, or a run of one byte),
//        "EOF", and an optional 3-byte size to truncate to. No checksums.
//   UPS  "UPS1", the input and output sizes, then hunks of bytes XORed into the input, and the
//        CRC-32s of the input, the output and the patch. Applies in either direction.
//   BPS  "BPS1", the source and target sizes, metadata, then copy actions from the source, the
//        patch or the target, and the same three CRC-32s.
//
// Patches come from anywhere (downloads, ROM hacking sites), so every read is bounds-checked
// and sizes are capped; a broken patch is an error, never a crash.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

enum class PatchFormat { Ips, Ups, Bps };

// The largest game a patch may produce (an N64 game is at most 64 MB).
inline constexpr std::size_t kMaxPatchedSize = std::size_t{256} * 1024 * 1024;

// The format, from the patch's first bytes; nullopt if it isn't a patch.
std::optional<PatchFormat> patchFormat(std::span<const std::uint8_t> patch);
// "IPS", "UPS" or "BPS".
std::string_view patchFormatName(PatchFormat format);

enum class PatchStatus {
    Applied,
    WrongGame, // UPS or BPS: the game isn't the one the patch was made for
    Damaged,   // the patch's own checksum fails, or it's cut short or malformed
    Unknown,   // not a patch
};

struct PatchResult {
    PatchStatus status = PatchStatus::Unknown;
    std::string error; // why it wasn't applied, for the log
};

// Patches `game` in place. On anything but Applied, `game` is left as it was.
PatchResult applyPatch(std::span<const std::uint8_t> patch, std::vector<std::uint8_t>& game);

// The patch file names looked for next to a game, best first: <stem>.bps, .ups, .ips.
std::vector<std::filesystem::path> patchCandidates(const std::filesystem::path& game);

} // namespace retroz::emu
