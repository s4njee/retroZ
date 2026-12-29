// The Load window's directory listing: ports of populate_lists, GetLoadData, get_rom_name and
// GUILoadKeysJumpTo (src/gui/guifuncs.c in ZSNES 1.51).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "platform/Platform.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::gui {

struct DirEntry {
    std::string label;            // what the list shows (UTF-8)
    std::filesystem::path target; // where choosing it goes
};

struct DirListing {
    std::filesystem::path dir;
    bool unavailable = false;
    // Files: `names` are the real file names (main_names), `shown` what the list displays
    // (selected_names: the file name, or the SNES header name). Both are sorted by `shown`.
    std::vector<std::string> names;
    std::vector<std::string> shown;
    // Directories (d_names): ".." first unless at a root, then the subdirectories sorted, then
    // drives or volumes as "[C:]".
    std::vector<DirEntry> dirs;
};

struct ListOptions {
    bool showAllExtensions = false; // showallext
    bool headerNames = false;       // GUIloadfntype = 1
    // Which files count as games when showAllExtensions is off.
    std::function<bool(const std::filesystem::path&)> isGame;
    std::vector<platform::VolumeRoot> volumes;
};

// Lists `dir`. Hidden entries (starting with '.') are skipped, like ZSNES.
DirListing listDirectory(const std::filesystem::path& dir, const ListOptions& options,
                         const std::atomic<bool>* cancelled = nullptr);

// get_rom_name: the 21-character internal name of a SNES ROM file, chosen by ZSNES's header
// scoring. Compressed files (and other systems' files) show their file name.
std::string snesHeaderName(const std::filesystem::path& path);
// The same, from the bytes of the file (for tests).
std::string snesHeaderName(std::span<const std::uint8_t> file);

// GUILoadKeysJumpTo: the index of the first entry in `sorted` that starts with `prefix`
// (case-insensitively), or nullopt. `sorted` must be sorted case-insensitively.
std::optional<int> jumpTo(std::span<const std::string> sorted, std::string_view prefix);

// GUIGenericJumpTo: the view position that shows `offset` in the middle of `viewable` rows.
int centeredView(int offset, int entries, int viewable);

// strcasecmp ordering (ASCII case folding), as ZSNES sorted its lists.
bool lessNoCase(std::string_view a, std::string_view b);

} // namespace retroz::gui
