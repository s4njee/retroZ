// Cheats: the codes of CHEAT > ADD CODE and BROWSE, and ZSNES's RAM search (CHEAT > SEARCH).
//
// ZSNES turned every code into a RAM address and value it wrote itself. retroZ hands Game
// Genie, Pro Action Replay, GameShark and similar codes to the core (retro_cheat_set), which
// knows its system's formats and can patch ROM reads, and writes the values found by CHEAT
// SEARCH into the game's RAM (CheatMemory) before each frame, as ZSNES did.
#pragma once

#include "emu/CheatMemory.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

struct Cheat {
    std::string description;
    std::string code; // for the core; empty for a RAM cheat
    bool enabled = true;
    // A RAM cheat (from CHEAT SEARCH): `value`, `bytes` bytes long in the system's byte order,
    // at the system address `address` (as shown: $7E0DBF on SNES, $80123456 on N64).
    bool ram = false;
    std::uint32_t address = 0;
    std::uint32_t value = 0;
    int bytes = 1;

    bool operator==(const Cheat&) const = default;
};

// ZSNES kept at most 255 cheats (NumCheats).
inline constexpr std::size_t kMaxCheats = 255;

// RetroArch's .cht text format, so retroZ and RetroArch can share cheat files:
//   cheats = 2
//   cheat0_desc = "Infinite lives"
//   cheat0_code = "C2A6-D4DD"
//   cheat0_enable = true
// RAM cheats use RetroArch's own handler fields (cheatN_handler = 1, _address, _value,
// _memory_search_size) plus retroZ's cheatN_bytes and cheatN_retroz_address. RetroArch's
// _address is an offset into the RAM it searches; retroZ writes its offset in `memory` there
// and the system address in _retroz_address, and reads _address as an offset in `memory` when
// a file (RetroArch's, or an older retroZ's) has no _retroz_address. Without `memory`,
// offsets and addresses are taken to be the same.
std::string serializeCheats(std::span<const Cheat> cheats, const CheatMemory* memory = nullptr);
std::vector<Cheat> parseCheats(std::string_view text, const CheatMemory* memory = nullptr);
// ZSNES 1.51's binary .cht (28 bytes per cheat): each becomes a SNES PAR code.
std::optional<std::vector<Cheat>> parseZsnesCheats(std::span<const std::uint8_t> bytes);

// Reads a .cht in either format; nullopt if the file can't be read or isn't a cheat file.
std::optional<std::vector<Cheat>> loadCheats(const std::filesystem::path& path,
                                             const CheatMemory* memory = nullptr);
// Returns an error message, empty on success.
std::string saveCheats(const std::filesystem::path& path, std::span<const Cheat> cheats,
                       const CheatMemory* memory = nullptr);

// The enabled core codes, in list order, for Session::applyCheats; with `splitParts`, each
// "+"-joined part on its own (corePartsSeparately).
std::vector<std::string> coreCodes(std::span<const Cheat> cheats, bool splitParts = false);
// Writes the enabled RAM cheats into the game's RAM.
void applyRamCheats(const CheatMemory& memory, std::span<const Cheat> cheats);

// The RAM cheat CHEAT SEARCH's ADD makes: `value` (`bytes` bytes) at `offset` in `memory`.
// With `upperOnly` (USE ONLY UPPER BYTE), just the value's highest non-zero byte, at that
// byte's own address.
Cheat ramCheat(const CheatMemory& memory, std::size_t offset, std::uint32_t value, int bytes,
               bool upperOnly);

// The system's usual codes for a RAM cheat, one per byte, as CHEAT SEARCH shows them:
// PAR (SNES, 7E0DBF63), Mesen's AAAA:VV (NES), GameShark (GB 0163BF0D; PSX 30012345 0063;
// N64 80123456 0063) and CodeBreaker (GBA 32001234 0063). Empty where there's none.
std::vector<std::string> codeEquivalent(std::optional<systems::SystemId> system, const Cheat& cheat,
                                        bool bigEndian);

// ZSNES's cheat search (guicheat.inc CheatCodeSearchInit, CheatCodeSearchProcess) over the
// game's RAM. Candidates are offsets in the CheatMemory.
class CheatSearch {
public:
    enum class Compare { Greater, Less, Equal, NotEqual }; // CheatCompareValue 0..3

    // START: every address is a candidate; the RAM now is the "previous" value.
    void start(const CheatMemory& memory, int bytes);
    void reset() { *this = {}; }
    bool started() const { return !candidates_.empty(); }
    int bytes() const { return bytes_; }

    // EXACT VALUE SEARCH. Like ZSNES, a value one less also matches on the first search (for
    // games that count from 0); the address then has to keep matching that way.
    void searchExact(const CheatMemory& memory, std::uint32_t value);
    // COMPARATIVE SEARCH against the previous values.
    void searchCompare(const CheatMemory& memory, Compare compare);
    // CheatSearchStatus: after START (comparative) or a search, the window says to play on
    // until the GUI is opened again.
    bool waiting() const { return waiting_; }
    void guiOpened() { waiting_ = false; }
    void setWaiting() { waiting_ = true; }
    // CopyRamToggle: after a search, the RAM when the game resumes becomes "previous".
    bool snapshotPending() const { return snapshotPending_; }
    void snapshot(const CheatMemory& memory);

    std::size_t count() const { return count_; }
    // The candidates' offsets, `n` from the `first`th.
    std::vector<std::uint32_t> results(std::size_t first, std::size_t n) const;
    std::uint32_t previous(std::uint32_t offset) const { return value(previous_, offset); }
    std::uint32_t mask() const;

private:
    void recount(); // after every change to candidates_
    // results(), by going through every candidate.
    std::vector<std::uint32_t> scan(std::size_t first, std::size_t n) const;

    std::size_t count_ = 0;
    std::vector<std::uint32_t> found_; // every result, once there are few enough to keep
    int bytes_ = 1;
    bool bigEndian_ = false;
    // The value at `offset` in a snapshot.
    std::uint32_t value(std::span<const std::uint8_t> bytes, std::size_t offset) const;
    std::vector<std::uint8_t> previous_;
    std::vector<std::uint8_t> candidates_; // 1 per offset still in the running
    std::vector<std::uint8_t> minusOne_;   // matched value - 1 on the first exact search
    bool firstSearch_ = true;
    bool snapshotPending_ = false;
    bool waiting_ = false;
};

} // namespace retroz::emu
