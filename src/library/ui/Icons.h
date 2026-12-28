// The library's icons: xxplorer's own, and the console glyphs drawn to its rules (a 24-unit grid
// and a round 2-unit stroke). They are paths, so they are sharp at any size.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace retroz::library::ui {

enum class Icon : std::uint8_t {
    AllGames,
    Star,
    Recent,
    Sliders,
    List,
    Videos,
    Details,
    Search,
    Close,
    ChevronDown,
    Check,
    Cloud,
    // Consoles
    Nes,
    Snes,
    PlayStation,
    N64,
    GameCube,
    Wii,
    WiiU,
    Switch,
    GameBoy,
    GameBoyColor,
    GameBoyAdvance,
    Ds,
    Psp,
    Genesis,
    MasterSystem,
    GameGear,
    SegaCd,
    Sega32x,
    PcEngine,
    PcEngineCd,
    NeoGeoPocket,
    WonderSwan,
    VirtualBoy,
    Atari2600,
    Atari7800,
    Lynx,
    Saturn,
    Dreamcast,
    Arcade,
    PlayStation2,
    Nintendo3ds,
    Cartridge, // any other
    Count
};

// How much of each pixel the icon covers, `side` x `side` bytes.
const std::vector<std::uint8_t>& iconMask(Icon icon, int side);

// The points of an SVG path's lines, with curves cut into short ones: pairs of ends. Knows the
// commands the icons use (M L H V C A Z, absolute and relative; arcs of circles).
struct Segment {
    float ax, ay, bx, by;
};
std::vector<Segment> pathSegments(std::string_view path);

} // namespace retroz::library::ui
