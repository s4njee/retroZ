// The devices a core lets each controller port use (RETRO_ENVIRONMENT_SET_CONTROLLER_INFO),
// and which one a port gets.
#pragma once

#include <libretro.h>

#include <span>
#include <string>
#include <vector>

struct retro_controller_info;

namespace retroz::emu {

// Genesis Plus GX's device IDs. PicoDrive exposes the equivalent choices as core options.
inline constexpr unsigned kSegaPad3 = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 0);
inline constexpr unsigned kSegaPad6 = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 1);

struct ControllerType {
    std::string name; // the core's description ("WiiMote + Nunchuk")
    unsigned id = 0;  // a RETRO_DEVICE_* id, often a subclass of one

    bool operator==(const ControllerType&) const = default;
};

// One list per port, copied from the core's array (which ends with a zeroed entry).
std::vector<std::vector<ControllerType>> copyControllerInfo(const retro_controller_info* info);

// What a port can be set to: the core's types, without those that are a subclass of
// RETRO_DEVICE_NONE (a device the frontend can't feed, such as Dolphin's real Wii Remote),
// and with "None" (RETRO_DEVICE_NONE, unplugged) last unless the core lists it.
std::vector<ControllerType> deviceChoices(std::span<const ControllerType> coreTypes);

// The device a port gets when `wanted` was chosen for it: `wanted` if it's one of `choices`,
// otherwise the plain RetroPad if it is one or the core listed nothing, otherwise the first
// choice.
unsigned resolvePortDevice(std::span<const ControllerType> choices, unsigned wanted);

} // namespace retroz::emu
