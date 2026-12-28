#include "library/ui/Consoles.h"

#include "library/Library.h"
#include "systems/Systems.h"

#include <algorithm>
#include <array>
#include <vector>

namespace retroz::library::ui {

std::string_view Console::tierLabel() const {
    if (key == kSwitch) return systems::releaseTierName(systems::ReleaseTier::AddOn);
    const auto* system = systems::forKey(key);
    return system ? systems::releaseTierName(system->releaseTier) : std::string_view{};
}

std::span<const Console> consoles() {
    static constexpr std::array<Console, 31> kConsoles = {{
        {"arcade", "Arcade", Icon::Arcade, 0, false},
        {"atari2600", "Atari 2600", Icon::Atari2600, 1977, false},
        {"nes", "NES", Icon::Nes, 1983, false},
        {"sms", "Master System", Icon::MasterSystem, 1985, false},
        {"atari7800", "Atari 7800", Icon::Atari7800, 1986, false},
        {"pce", "PC Engine / TurboGrafx-16", Icon::PcEngine, 1987, false},
        {"genesis", "Genesis / Mega Drive", Icon::Genesis, 1988, false},
        {"pcecd", "PC Engine CD", Icon::PcEngineCd, 1988, false},
        {"snes", "Super Nintendo", Icon::Snes, 1990, false},
        {"segacd", "Sega CD", Icon::SegaCd, 1991, false},
        {"psx", "PlayStation", Icon::PlayStation, 1994, false},
        {"32x", "Sega 32X", Icon::Sega32x, 1994, false},
        {"saturn", "Sega Saturn", Icon::Saturn, 1994, false},
        {"n64", "Nintendo 64", Icon::N64, 1996, false},
        {"dreamcast", "Sega Dreamcast", Icon::Dreamcast, 1998, false},
        {"ps2", "PlayStation 2", Icon::PlayStation2, 2000, false},
        {"gamecube", "GameCube", Icon::GameCube, 2001, false},
        {"wii", "Wii", Icon::Wii, 2006, false},
        {"wiiu", "Wii U", Icon::WiiU, 2012, false},
        {"switch", "Switch", Icon::Switch, 2017, false},
        {"gb", "Game Boy", Icon::GameBoy, 1989, true},
        {"lynx", "Atari Lynx", Icon::Lynx, 1989, true},
        {"gg", "Game Gear", Icon::GameGear, 1990, true},
        {"virtualboy", "Virtual Boy", Icon::VirtualBoy, 1995, true},
        {"gbc", "Game Boy Color", Icon::GameBoyColor, 1998, true},
        {"ngp", "Neo Geo Pocket / Color", Icon::NeoGeoPocket, 1998, true},
        {"wonderswan", "WonderSwan / Color", Icon::WonderSwan, 1999, true},
        {"gba", "Game Boy Advance", Icon::GameBoyAdvance, 2001, true},
        {"nds", "Nintendo DS", Icon::Ds, 2004, true},
        {"psp", "PSP", Icon::Psp, 2004, true},
        {"3ds", "Nintendo 3DS", Icon::Nintendo3ds, 2011, true},
    }};
    return kConsoles;
}

const Console* console(std::string_view key) {
    const auto all = consoles();
    const auto it = std::ranges::find(all, key, &Console::key);
    return it == all.end() ? nullptr : &*it;
}

std::string extensionList(std::string_view key) {
    if (key == "arcade") return ".zip";
    std::vector<std::string_view> extensions{"nsp", "xci"};
    if (key != kSwitch) {
        extensions.clear();
        for (const auto& system : systems::all()) {
            if (system.key == key) extensions = system.extensions;
        }
        extensions.insert(extensions.end(), {"zip", "7z"});
    }
    std::string out;
    for (std::size_t i = 0; i < extensions.size(); ++i) {
        if (i > 0) out += i + 1 == extensions.size() ? " and " : ", ";
        out += "." + std::string(extensions[i]);
    }
    return out;
}

} // namespace retroz::library::ui
