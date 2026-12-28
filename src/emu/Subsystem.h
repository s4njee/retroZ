// libretro subsystems (RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO): ways a core can run several files
// at once, such as a Super Game Boy with its BIOS or a Sufami Turbo with two cartridges.
#pragma once

#include <libretro.h>

#include <string>
#include <vector>

namespace retroz::emu {

struct SubsystemMemory {
    std::string extension; // of its save file, without the dot
    unsigned type = 0;     // for retro_get_memory_data / _size
    bool operator==(const SubsystemMemory&) const = default;
};

struct SubsystemRom {
    std::string description;
    std::vector<std::string> extensions; // lowercase, without the dot
    bool needFullpath = false;
    bool blockExtract = false;
    bool required = false;
    std::vector<SubsystemMemory> memory;
};

struct Subsystem {
    std::string description;
    std::string ident;              // "sgb"
    unsigned id = 0;                // for retro_load_game_special
    std::vector<SubsystemRom> roms; // the most significant first
};

// A copy of the core's list, which ends with an entry without an ident. Null gives none.
std::vector<Subsystem> copySubsystems(const retro_subsystem_info* list);

} // namespace retroz::emu
