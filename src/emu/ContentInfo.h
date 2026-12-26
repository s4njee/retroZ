// What a core says about how it wants files (RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE), and
// what it is told about the files it gets (RETRO_ENVIRONMENT_GET_GAME_INFO_EXT).
#pragma once

#include "emu/Content.h"

#include <libretro.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

// need_fullpath for some extensions, in place of the core's (or the subsystem ROM's) own.
struct ContentOverride {
    std::vector<std::string> extensions; // lowercase, without the dot
    bool needFullpath = false;
};

// A copy of the core's list, which ends with an entry without extensions.
std::vector<ContentOverride> copyContentOverrides(const retro_system_content_info_override* list);

// The need_fullpath that `overrides` give `extension`: the first that lists it, if any.
std::optional<bool> overriddenFullpath(const std::vector<ContentOverride>& overrides,
                                       std::string_view extension);

// The retro_game_info_ext array for the files being loaded.
class GameInfoExt {
public:
    // `contents` must outlive this, or the next assign() or clear(). A file that was left out
    // (an optional subsystem ROM) gets an empty entry.
    void assign(const std::vector<const Content*>& contents);
    void clear();
    // Null when nothing is being loaded.
    const retro_game_info_ext* data() const { return infos_.empty() ? nullptr : infos_.data(); }

private:
    enum Text { FullPath, ArchivePath, ArchiveFile, Dir, Name, Ext, kTexts };
    std::vector<std::array<std::string, kTexts>> texts_;
    std::vector<retro_game_info_ext> infos_;
};

} // namespace retroz::emu
