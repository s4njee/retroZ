// Data some cores ship beside themselves but read from the system (BIOS) folder. Dolphin's
// libretro core looks for its data in <system>/dolphin-emu/Sys before anywhere else, while
// tools/install-dolphin.py and retroZ's packages put it next to the core
// (docs/dolphin-plan.md, decision 6).
#pragma once

#include <filesystem>
#include <string>

namespace retroz::emu {

// The folder a core's own data is in: the core's directory (GET_CORE_ASSETS_DIRECTORY).
std::filesystem::path coreAssetsDir(const std::filesystem::path& corePath);

// Copies the data the core at `corePath` keeps beside itself into `systemDir`, when the core
// needs it there and the copy there isn't already from the same place and version. Returns
// an error message, empty when there was nothing to do or the copy worked.
std::string mirrorCoreAssets(const std::filesystem::path& corePath,
                             const std::filesystem::path& systemDir);

} // namespace retroz::emu
