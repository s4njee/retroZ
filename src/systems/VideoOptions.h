// The video settings VIDEO's 3D tab lists for a core that has many of them (Dolphin), out of all
// its options, in plain words; and presets that set several at once.
#pragma once

#include "libretro/CoreOptions.h"

#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace retroz::systems {

struct VideoOption {
    std::string_view key;
    std::string_view label; // up to 16 characters
    std::string_view help;  // up to 2 lines of 38 characters
    // The core reads it only when a game starts. Its own help doesn't say so.
    bool reload = false;
};

// The settings of every core that has such a list. A core declares its own only, so those that
// CoreOptions doesn't have are left out.
std::span<const VideoOption> videoOptions();

// Whether an option takes effect only when the game is loaded again: the ones above that do, and
// those whose help mentions a restart (Dolphin's "Requires core RESTART."). With Vulkan, Dolphin
// also keeps the size of its picture until then.
bool needsReload(const CoreOptions& options, const CoreOptions::Option& option);
// Whether a changed option still waits for that.
bool waitsForReload(const CoreOptions& options, const CoreOptions::Option& option);

// The option's current value, short enough for a list.
std::string videoValue(const CoreOptions::Option& option);

struct VideoPreset {
    std::string_view name;
    std::string_view help;
    std::span<const std::pair<std::string_view, std::string_view>> values;
};
std::span<const VideoPreset> videoPresets();
// The preset whose values are all set, or -1.
int currentPreset(const CoreOptions& options);

} // namespace retroz::systems
