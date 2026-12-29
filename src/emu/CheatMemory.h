// The game RAM that CHEAT SEARCH looks at and RAM cheats write to, as the system's own
// addresses.
//
// Cores expose RAM two ways: RETRO_MEMORY_SYSTEM_RAM (one block, no address) and
// SET_MEMORY_MAPS (blocks at their bus addresses). Neither alone is enough: snes9x, SwanStation
// and Mupen64Plus give only the block, mGBA gives only the map, and Mesen's block misses the
// cartridge's work RAM. buildCheatMemory() picks, per system, the RAM a player would search
// (SNES WRAM, NES RAM and cartridge WRAM, GB WRAM and HRAM, GBA EWRAM and IWRAM, PSX and N64 main
// RAM) from whichever the core offers, and places it at the system's addresses.
#pragma once

#include "systems/Systems.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace retroz::emu {

// One retro_memory_descriptor, as SET_MEMORY_MAPS gave it.
struct MemoryDescriptor {
    std::uint64_t flags = 0;
    void* ptr = nullptr;
    std::size_t offset = 0;
    std::size_t start = 0;
    std::size_t len = 0;
};

// A block of RAM at a system address. `byteXor` is for cores that keep RAM in host-endian
// words: Mupen64Plus stores N64 RDRAM as 32-bit words, so N64 byte A is host byte A ^ 3 on a
// little-endian host.
struct MemoryRegion {
    std::uint32_t address = 0;
    std::span<std::uint8_t> data;
    unsigned byteXor = 0;
};

// The searchable RAM: regions in address order, seen as one run of bytes ("offsets") for the
// search. Values use the emulated system's byte order.
class CheatMemory {
public:
    CheatMemory() = default;
    CheatMemory(std::optional<systems::SystemId> system, std::vector<MemoryRegion> regions);

    std::optional<systems::SystemId> system() const { return system_; }
    const std::vector<MemoryRegion>& regions() const { return regions_; }
    bool empty() const { return size_ == 0; }
    std::size_t size() const { return size_; } // bytes in all regions
    bool bigEndian() const {
        using enum systems::SystemId;
        return system_ && (*system_ == N64 || *system_ == GameCube || *system_ == Wii ||
                           systems::usesSega16BitPad(*system_));
    }
    bool snes() const { return !system_ || system_ == systems::SystemId::SNES; }

    // Offset <-> system address; nullopt outside the regions.
    std::optional<std::uint32_t> address(std::size_t offset) const;
    std::optional<std::size_t> offset(std::uint32_t address) const;
    // Whether a value of `bytes` bytes at `offset` lies inside one region.
    bool fits(std::size_t offset, int bytes) const;

    std::uint8_t byte(std::size_t offset) const;
    void setByte(std::size_t offset, std::uint8_t value) const;
    // A `bytes`-byte value at `offset`, in the system's byte order. Bytes past the end read 0.
    std::uint32_t read(std::size_t offset, int bytes) const;
    // Writes a `bytes`-byte value at a system address; bytes outside the regions are skipped.
    void write(std::uint32_t address, std::uint32_t value, int bytes) const;
    // Every byte, by offset.
    std::vector<std::uint8_t> snapshot() const;
    // Combines bytes read from a snapshot in the system's byte order.
    std::uint32_t combine(std::span<const std::uint8_t> bytes) const;

    // Hex digits for showing an address: enough for the highest one, even, at least 4
    // (NES and GB 4, SNES 6, GBA, PSX and N64 8).
    int addressDigits() const;

private:
    std::optional<systems::SystemId> system_;
    std::vector<MemoryRegion> regions_;
    std::vector<std::size_t> starts_; // offset of each region's first byte
    std::size_t size_ = 0;

    // The region holding `offset`, and the offset inside it.
    std::optional<std::pair<std::size_t, std::size_t>> locate(std::size_t offset) const;
};

// Chooses the RAM to search for `system` from the core's memory map and its
// RETRO_MEMORY_SYSTEM_RAM block.
CheatMemory buildCheatMemory(std::optional<systems::SystemId> system,
                             std::span<const MemoryDescriptor> maps,
                             std::span<std::uint8_t> systemRam);

} // namespace retroz::emu
