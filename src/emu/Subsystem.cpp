#include "emu/Subsystem.h"

#include "emu/Content.h"

namespace retroz::emu {
namespace {

std::string text(const char* s) { return s ? s : ""; }

SubsystemRom copyRom(const retro_subsystem_rom_info& in) {
    SubsystemRom rom;
    rom.description = text(in.desc);
    rom.extensions = splitExtensions(text(in.valid_extensions));
    rom.needFullpath = in.need_fullpath;
    rom.blockExtract = in.block_extract;
    rom.required = in.required;
    for (unsigned i = 0; in.memory && i < in.num_memory; ++i) {
        rom.memory.push_back({text(in.memory[i].extension), in.memory[i].type});
    }
    return rom;
}

} // namespace

std::vector<Subsystem> copySubsystems(const retro_subsystem_info* list) {
    std::vector<Subsystem> out;
    for (; list && list->ident; ++list) {
        Subsystem s;
        s.description = text(list->desc);
        s.ident = list->ident;
        s.id = list->id;
        for (unsigned i = 0; list->roms && i < list->num_roms; ++i) {
            s.roms.push_back(copyRom(list->roms[i]));
        }
        out.push_back(std::move(s));
    }
    return out;
}

} // namespace retroz::emu
