// Cheats: the codes of CHEAT > ADD CODE and BROWSE, and ZSNES's RAM search (CHEAT > SEARCH).
//
// ZSNES turned every code into a RAM address and value it wrote itself. retroZ hands Game
// Genie, Pro Action Replay and similar codes to the core (retro_cheat_set), which knows its
// system's formats, and writes the values found by CHEAT SEARCH into the core's system RAM
// before each frame, as ZSNES did.
#pragma once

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
    // A RAM cheat (from CHEAT SEARCH): `bytes` little-endian bytes of `value` at offset
    // `address` of RETRO_MEMORY_SYSTEM_RAM.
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
// _memory_search_size) plus retroZ's cheatN_bytes.
std::string serializeCheats(std::span<const Cheat> cheats);
std::vector<Cheat> parseCheats(std::string_view text);
// ZSNES 1.51's binary .cht (28 bytes per cheat): each becomes a SNES PAR code.
std::optional<std::vector<Cheat>> parseZsnesCheats(std::span<const std::uint8_t> bytes);

// Reads a .cht in either format; nullopt if the file can't be read or isn't a cheat file.
std::optional<std::vector<Cheat>> loadCheats(const std::filesystem::path& path);
// Returns an error message, empty on success.
std::string saveCheats(const std::filesystem::path& path, std::span<const Cheat> cheats);

// The enabled core codes, in list order, for Session::applyCheats.
std::vector<std::string> coreCodes(std::span<const Cheat> cheats);
// Writes the enabled RAM cheats into `ram`.
void applyRamCheats(std::span<std::uint8_t> ram, std::span<const Cheat> cheats);

// The address ZSNES showed for a RAM offset: SNES work RAM starts at $7E0000.
std::uint32_t displayAddress(std::uint32_t offset, bool snes);

// ZSNES's cheat search (guicheat.inc CheatCodeSearchInit, CheatCodeSearchProcess) over
// RETRO_MEMORY_SYSTEM_RAM.
class CheatSearch {
public:
    enum class Compare { Greater, Less, Equal, NotEqual }; // CheatCompareValue 0..3

    // START: every address is a candidate; the RAM now is the "previous" value.
    void start(std::span<const std::uint8_t> ram, int bytes);
    void reset() { *this = {}; }
    bool started() const { return !candidates_.empty(); }
    int bytes() const { return bytes_; }

    // EXACT VALUE SEARCH. Like ZSNES, a value one less also matches on the first search (for
    // games that count from 0); the address then has to keep matching that way.
    void searchExact(std::span<const std::uint8_t> ram, std::uint32_t value);
    // COMPARATIVE SEARCH against the previous values.
    void searchCompare(std::span<const std::uint8_t> ram, Compare compare);
    // CheatSearchStatus: after START (comparative) or a search, the window says to play on
    // until the GUI is opened again.
    bool waiting() const { return waiting_; }
    void guiOpened() { waiting_ = false; }
    void setWaiting() { waiting_ = true; }
    // CopyRamToggle: after a search, the RAM when the game resumes becomes "previous".
    bool snapshotPending() const { return snapshotPending_; }
    void snapshot(std::span<const std::uint8_t> ram);

    std::size_t count() const;
    // The candidates' offsets, `n` from the `first`th.
    std::vector<std::uint32_t> results(std::size_t first, std::size_t n) const;
    std::uint32_t previous(std::uint32_t offset) const { return read(previous_, offset); }
    std::uint32_t read(std::span<const std::uint8_t> ram, std::uint32_t offset) const;
    std::uint32_t mask() const;

private:
    int bytes_ = 1;
    std::vector<std::uint8_t> previous_;
    std::vector<std::uint8_t> candidates_; // 1 per offset still in the running
    std::vector<std::uint8_t> minusOne_;   // matched value - 1 on the first exact search
    bool firstSearch_ = true;
    bool snapshotPending_ = false;
    bool waiting_ = false;
};

} // namespace retroz::emu
