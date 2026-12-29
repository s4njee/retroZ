// Gives Dolphin's libretro core the player's own cheat codes.
//
// The core's retro_cheat_set only switches codes on or off that it read from its game settings
// files; a code that isn't in one is ignored without a word. So retroZ writes the enabled codes
// to the player's settings file for the game (<saves>/<system>/User/GameSettings/<ID>.ini), in a
// block of its own, and has the core read it again. The rest of that file is left as it is.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace retroz::emu {

// What Dolphin calls the running game, which names its settings file: a disc's ID, read from the
// start of the console's RAM (where the console puts the disc's header, whatever container the
// disc came in), the ID in a WAD's title metadata, or "ID-<name>" for a .dol or .elf. Empty
// until it can be told.
std::string dolphinGameId(const std::filesystem::path& game, std::span<const std::uint8_t> ram);

// `ini` with retroZ's block replaced by one for `codes` (as checkCode() writes them), or taken
// out when there are none. nullopt if a block starts and doesn't end, so nothing of the player's
// is lost.
std::optional<std::string> withDolphinCheats(std::string_view ini,
                                             std::span<const std::string> codes);

// Does that to a file. One that would be left empty is removed. Returns an error message, empty
// on success.
std::string writeDolphinCheats(const std::filesystem::path& ini,
                               std::span<const std::string> codes);

// Takes the block out of every settings file in `folder`: one stays behind when retroZ is
// killed, and Dolphin would start that game with its codes.
void clearDolphinCheats(const std::filesystem::path& folder);

} // namespace retroz::emu
