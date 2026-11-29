#pragma once

#include "platform/Platform.h"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::systems {

enum class SystemId { SNES }; // M4 adds NES, GB, GBC, GBA; M7 adds PSX, N64

struct System {
    SystemId id;
    std::string_view name;
    std::vector<std::string_view> extensions; // lowercase, without dot
    std::vector<std::string_view> cores;      // core basenames in preference order
};

std::span<const System> all();

// The system a lowercase file extension belongs to, or nullptr.
const System* forExtension(std::string_view extension);

// "snes9x" -> "snes9x_libretro.so" (per-OS suffix).
std::string coreFileName(std::string_view coreBaseName, platform::Os os);

// Finds the first preferred core for `system` in `searchPaths`, or nullopt.
std::optional<std::filesystem::path>
findCore(const System& system, std::span<const std::filesystem::path> searchPaths, platform::Os os);

} // namespace retroz::systems
