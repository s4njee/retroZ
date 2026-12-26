// libretro's virtual file system (RETRO_ENVIRONMENT_GET_VFS_INTERFACE): file access for cores
// that go through the frontend. Paths are UTF-8 on every OS.
#pragma once

#include <libretro.h>

#include <cstdint>

namespace retroz::emu {

// Version 3. Version 4 only adds 64-bit sizes to stat(); offering it would also make Dolphin
// prefer this to its own file access when its experimental VFS option is on.
inline constexpr std::uint32_t kVfsVersion = 3;

// The interface, owned by the frontend. It keeps no state of its own, so cores may use
// different files from different threads.
retro_vfs_interface* vfsInterface();

// Answers GET_VFS_INTERFACE: false if the core needs a newer version than kVfsVersion.
bool provideVfs(retro_vfs_interface_info& info);

} // namespace retroz::emu
