// Data some cores ship beside themselves but read from the system (BIOS) folder. Dolphin's
// libretro core looks for its data in <system>/dolphin-emu/Sys before anywhere else, while
// tools/install-dolphin.py and retroZ's packages put it next to the core
// (docs/dolphin-plan.md, decision 6).
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace retroz::emu {

// The folder a core's own data is in: the core's directory (GET_CORE_ASSETS_DIRECTORY).
std::filesystem::path coreAssetsDir(const std::filesystem::path& corePath);

// Copies the data the core at `corePath` keeps beside itself into `systemDir`, when the core
// needs it there and the copy there isn't already from the same place and version. Returns
// an error message, empty when there was nothing to do or the copy worked.
std::string mirrorCoreAssets(const std::filesystem::path& corePath,
                             const std::filesystem::path& systemDir);

// The Dolphin commit this build's checkout pins (cores/dolphin/dolphin.lock.json), or empty.
std::string_view pinnedDolphinCommit();

// A warning when the core at `corePath` is a Dolphin core tools/install-dolphin.py installed
// from another commit than `pinned` (after a `git pull` that moved the pin); empty otherwise,
// and for a nightly build from tools/install-dolphin-nightly.py, which never matches the pin.
std::string staleDolphinWarning(const std::filesystem::path& corePath, std::string_view pinned);

} // namespace retroz::emu
