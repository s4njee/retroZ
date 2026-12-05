#include "emu/Controllers.h"

#include <libretro.h>

#include <algorithm>

namespace retroz::emu {

std::vector<std::vector<ControllerType>> copyControllerInfo(const retro_controller_info* info) {
    std::vector<std::vector<ControllerType>> ports;
    // The array ends with an entry whose types are null; libretro.h has no port limit, so stop
    // at a generous one in case a core forgets the terminator.
    constexpr std::size_t kMaxCorePorts = 16;
    for (; info && info->types && ports.size() < kMaxCorePorts; ++info) {
        auto& port = ports.emplace_back();
        for (unsigned i = 0; i < info->num_types; ++i) {
            const retro_controller_description& d = info->types[i];
            port.push_back({d.desc ? d.desc : "", d.id});
        }
    }
    return ports;
}

std::vector<ControllerType> deviceChoices(std::span<const ControllerType> coreTypes) {
    std::vector<ControllerType> choices;
    bool none = false;
    for (const ControllerType& t : coreTypes) {
        if ((t.id & RETRO_DEVICE_MASK) == RETRO_DEVICE_NONE && t.id != RETRO_DEVICE_NONE) continue;
        none |= t.id == RETRO_DEVICE_NONE;
        choices.push_back(t);
    }
    if (!choices.empty() && !none) choices.push_back({"None", RETRO_DEVICE_NONE});
    return choices;
}

unsigned resolvePortDevice(std::span<const ControllerType> choices, unsigned wanted) {
    const auto listed = [&](unsigned id) {
        return std::ranges::any_of(choices, [id](const ControllerType& t) { return t.id == id; });
    };
    if (choices.empty() || listed(wanted)) return choices.empty() ? RETRO_DEVICE_JOYPAD : wanted;
    if (listed(RETRO_DEVICE_JOYPAD)) return RETRO_DEVICE_JOYPAD;
    return choices.front().id;
}

} // namespace retroz::emu
