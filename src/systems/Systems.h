#pragma once

#include "platform/Platform.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::systems {

enum class SystemId { SNES, NES, GB, GBC, GBA, PSX, N64, NDS };

struct System {
    SystemId id;
    std::string_view name;
    std::string_view key;
    std::vector<std::string_view> extensions; // lowercase, without dot
    std::vector<std::string_view> cores;      // core basenames in preference order

    bool handheld() const;
    // Keep the original save location for SNES. Separate systems can have same-named games.
    std::filesystem::path dataSubdirectory() const;
};

std::span<const System> all();

// The system a lowercase file extension belongs to, or nullptr.
const System* forExtension(std::string_view extension);

// Canonical core extension for a recognizable ROM or disc header, or empty. Expects at most
// kHeaderBytes from the start of the file, so callers needn't load the whole ROM to sniff it.
inline constexpr std::size_t kHeaderBytes = 0x10200;
std::string_view sniffExtension(std::span<const std::uint8_t> bytes);
std::string_view sniffFileExtension(const std::filesystem::path& path);

// Extension to use if the core doesn't advertise the original spelling.
std::string_view alternateExtension(std::string_view extension);

// The license of a core we know, by the name it reports (retro_system_info::library_name).
// libretro has no license field; this covers the cores retroZ picks by default.
std::string_view knownCoreLicense(std::string_view libraryName);

// The core options that set a 3D core's internal resolution, for VIDEO's 3D tab: Dolphin's,
// SwanStation's, Beetle PSX HW's and Mupen64Plus-Next's. A core declares at most one of them.
std::span<const std::string_view> internalResolutionOptionKeys();

// "snes9x" -> "snes9x_libretro.so" (per-OS suffix).
std::string coreFileName(std::string_view coreBaseName, platform::Os os);

// Searches each directory in order, using the first preferred core in that directory.
std::optional<std::filesystem::path> findCore(std::span<const std::string_view> cores,
                                              std::span<const std::filesystem::path> searchPaths,
                                              platform::Os os);

} // namespace retroz::systems
