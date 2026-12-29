// Recognizes the cheat code formats of each system before a code goes to the core.
//
// Cores say nothing when retro_cheat_set gets a code they can't read: a typo just does
// nothing. checkCode() knows what each bundled core accepts, so CHEAT > ADD CODE can refuse a
// bad code, and it writes codes the way the cores parse them (mGBA, for one, drops a GBA code
// typed without the space in the middle).
//
//   SNES (snes9x)       Game Genie DF4C-0D0D; PAR 7E0DBF63; 7E0DBF:63
//   NES (Mesen)         Game Genie SXIOPO or 8 letters; Pro Action Rocky (8 hex); 0123:45 and
//                       0123?67:45
//   Game Boy (gambatte, mGBA)
//                       Game Genie 00A-17B or 00A-17B-C49; GameShark 010FC2D0
//   GBA (mGBA)          GameShark / Action Replay 0123ABCD 4567EF01; CodeBreaker 3200A4C3 0063
//   PlayStation (SwanStation), N64 (Mupen64Plus)
//                       GameShark 8009C6E4 0FFF
//   Nintendo DS (melonDS DS)
//                       Action Replay DS 22123456 00000063
//   GameCube, Wii (Dolphin)
//                       Gecko 04123456 00000063; Action Replay with AR: in front, since its
//                       lines look the same but mean other things (AR:04123456 00000063), or
//                       encrypted, with or without it (1A2B-3C4D-5E6F7)
//
// A code may have several parts (lines), joined with "+" as in RetroArch's .cht files; spaces
// also separate parts where that's unambiguous.
#pragma once

#include "systems/Systems.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

struct CheckedCode {
    std::string code;               // normalized: upper case, parts joined with "+"
    std::vector<std::string> parts; // each line of the code
    std::string type;               // the first part's format, as the GUI names it
};

// nullopt if `text` isn't a code for `system`. For an unknown system, any non-empty text is
// accepted, in upper case.
std::optional<CheckedCode> checkCode(std::optional<systems::SystemId> system,
                                     std::string_view text);

// How a decrypted Action Replay code for the GameCube or Wii starts.
inline constexpr std::string_view kActionReplayPrefix = "AR:";
// Whether a GameCube or Wii code that checkCode() wrote is Action Replay's rather than Gecko's.
bool isActionReplay(std::string_view code);

// The formats CHEAT > ADD CODE lists for `system` ("GAME GENIE AND PAR").
std::string_view codeFormats(std::optional<systems::SystemId> system);

// Whether the system's core takes one code part per retro_cheat_set call, so retroZ sends each
// part on its own (Mesen ignores a code with "+" in it).
bool corePartsSeparately(std::optional<systems::SystemId> system);

} // namespace retroz::emu
