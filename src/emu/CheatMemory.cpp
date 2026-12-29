#include "emu/CheatMemory.h"

#include <algorithm>
#include <array>
#include <bit>

namespace retroz::emu {
namespace {

using systems::SystemId;

struct Window {
    std::uint64_t begin, end; // [begin, end) in system addresses
};

// Where each system's searchable RAM is, and where RETRO_MEMORY_SYSTEM_RAM goes when the core
// has no map for it.
struct Layout {
    std::vector<Window> windows; // taken from the memory map
    std::uint32_t base = 0;      // RETRO_MEMORY_SYSTEM_RAM's address
    unsigned byteXor = 0;
    std::size_t maxFallback = std::dynamic_extent;
    std::size_t fallbackOffset = 0;
};

Layout layoutFor(std::optional<SystemId> system) {
    if (!system) return {};
    constexpr unsigned wordSwap = std::endian::native == std::endian::little ? 1 : 0;
    switch (*system) {
    case SystemId::Genesis: return {{{0xff0000, 0x1000000}}, 0xff0000, wordSwap};
    case SystemId::SegaCD:
        return {{{0xff0000, 0x1000000}, {0x200000, 0x240000}, {0x80020000, 0x800a0000}},
                0xff0000,
                wordSwap};
    case SystemId::Sega32X:
        return {{{0xff0000, 0x1000000}, {0x06000000, 0x06040000}}, 0xff0000, wordSwap};
    case SystemId::MasterSystem:
    case SystemId::GameGear: return {{{0xc000, 0xe000}}, 0xc000, 0, 0x2000};
    case SystemId::PCE:
    case SystemId::PCECD: return {{{0x1f0000, 0x1f8000}}, 0x1f0000};
    case SystemId::NGP: return {{{0x4000, 0x8000}}, 0x4000};
    case SystemId::WonderSwan:
    case SystemId::Lynx: return {{{0, 0x10000}}, 0};
    case SystemId::VirtualBoy: return {{{0x05000000, 0x05010000}}, 0x05000000};
    case SystemId::Atari2600: return {{{0x80, 0x100}}, 0x80};
    case SystemId::Atari7800: return {{{0x1800, 0x2800}}, 0x1800, 0, 0x1000, 0x1800};
    case SystemId::PSP: return {{}, 0x08000000};
    case SystemId::Saturn:
    case SystemId::Dreamcast:
    case SystemId::PS2:
    case SystemId::N3DS:
    case SystemId::Arcade: return {};
    case SystemId::SNES: return {{{0x7E0000, 0x800000}}, 0x7E0000};
    // Internal RAM (not its mirrors) and the cartridge's work RAM.
    case SystemId::NES: return {{{0x0000, 0x0800}, {0x6000, 0x8000}}, 0x0000};
    // WRAM banks 0 and 1, HRAM, and (gambatte, Game Boy Color) WRAM banks 2-7 at 0x10000.
    case SystemId::GB:
    case SystemId::GBC: return {{{0xC000, 0xE000}, {0xFF80, 0xFFFF}, {0x10000, 0x16000}}, 0xC000};
    case SystemId::GBA: return {{{0x02000000, 0x02040000}, {0x03000000, 0x03008000}}, 0x02000000};
    case SystemId::PSX: return {{{0x80000000, 0x80200000}}, 0x80000000};
    case SystemId::N64:
        return {{}, 0x80000000, std::endian::native == std::endian::little ? 3u : 0u};
    // Main RAM (4 MB; melonDS DS maps its mirrors and the ARM9's TCMs too).
    case SystemId::NDS: return {{{0x02000000, 0x02400000}}, 0x02000000};
    // Dolphin maps MEM1 (24 MB) and, on a Wii, MEM2 (64 MB).
    case SystemId::GameCube: return {{{0x80000000, 0x90000000}}, 0x80000000};
    case SystemId::Wii: return {{{0x80000000, 0x90000000}, {0x90000000, 0xA0000000}}, 0x80000000};
    case SystemId::WiiU: return {}; // a gigabyte, more than CHEAT SEARCH can go through
    }
    return {};
}

bool overlaps(const MemoryRegion& r, std::uint64_t begin, std::uint64_t end) {
    return begin < r.address + std::uint64_t{r.data.size()} && r.address < end;
}

} // namespace

CheatMemory::CheatMemory(std::optional<systems::SystemId> system, std::vector<MemoryRegion> regions)
    : system_(system), regions_(std::move(regions)) {
    for (const auto& r : regions_) {
        starts_.push_back(size_);
        size_ += r.data.size();
    }
}

std::optional<std::pair<std::size_t, std::size_t>> CheatMemory::locate(std::size_t offset) const {
    if (offset >= size_) return std::nullopt;
    const auto it = std::ranges::upper_bound(starts_, offset);
    const auto index = static_cast<std::size_t>(it - starts_.begin()) - 1;
    return std::pair{index, offset - starts_[index]};
}

std::optional<std::uint32_t> CheatMemory::address(std::size_t offset) const {
    const auto at = locate(offset);
    if (!at) return std::nullopt;
    return regions_[at->first].address + static_cast<std::uint32_t>(at->second);
}

std::optional<std::size_t> CheatMemory::offset(std::uint32_t address) const {
    for (std::size_t i = 0; i < regions_.size(); ++i) {
        const auto& r = regions_[i];
        if (address >= r.address && address - r.address < r.data.size())
            return starts_[i] + (address - r.address);
    }
    return std::nullopt;
}

bool CheatMemory::fits(std::size_t offset, int bytes) const {
    const auto first = locate(offset);
    const auto last = locate(offset + static_cast<std::size_t>(std::max(bytes, 1)) - 1);
    return first && last && first->first == last->first;
}

std::uint8_t CheatMemory::byte(std::size_t offset) const {
    const auto at = locate(offset);
    if (!at) return 0;
    const auto& r = regions_[at->first];
    return r.data[at->second ^ r.byteXor];
}

void CheatMemory::setByte(std::size_t offset, std::uint8_t value) const {
    const auto at = locate(offset);
    if (!at) return;
    const auto& r = regions_[at->first];
    r.data[at->second ^ r.byteXor] = value;
}

std::uint32_t CheatMemory::combine(std::span<const std::uint8_t> bytes) const {
    std::uint32_t v = 0;
    for (std::size_t b = 0; b < bytes.size() && b < 4; ++b) {
        const std::size_t shift = bigEndian() ? bytes.size() - 1 - b : b;
        v |= std::uint32_t{bytes[b]} << (8u * shift);
    }
    return v;
}

std::uint32_t CheatMemory::read(std::size_t offset, int bytes) const {
    std::array<std::uint8_t, 4> buf{};
    const auto n = static_cast<std::size_t>(std::clamp(bytes, 1, 4));
    for (std::size_t b = 0; b < n; ++b) buf[b] = byte(offset + b);
    return combine(std::span(buf).first(n));
}

void CheatMemory::write(std::uint32_t address, std::uint32_t value, int bytes) const {
    const auto n = static_cast<unsigned>(std::clamp(bytes, 1, 4));
    for (unsigned b = 0; b < n; ++b) {
        const unsigned shift = bigEndian() ? n - 1 - b : b;
        if (const auto at = offset(address + b))
            setByte(*at, static_cast<std::uint8_t>(value >> (8u * shift)));
    }
}

std::vector<std::uint8_t> CheatMemory::snapshot() const {
    std::vector<std::uint8_t> out;
    out.reserve(size_);
    for (const auto& r : regions_) {
        if (r.byteXor == 0) {
            out.insert(out.end(), r.data.begin(), r.data.end());
        } else {
            const std::size_t at = out.size();
            out.resize(at + r.data.size());
            for (std::size_t i = 0; i < r.data.size(); ++i) out[at + i] = r.data[i ^ r.byteXor];
        }
    }
    return out;
}

int CheatMemory::addressDigits() const {
    std::uint64_t highest = 0;
    for (const auto& r : regions_) {
        if (!r.data.empty())
            highest = std::max(highest, r.address + std::uint64_t{r.data.size()} - 1);
    }
    int digits = 1;
    while (highest >>= 4u) ++digits;
    digits += digits % 2;
    return std::max(digits, 4);
}

CheatMemory buildCheatMemory(std::optional<systems::SystemId> system,
                             std::span<const MemoryDescriptor> maps,
                             std::span<std::uint8_t> systemRam) {
    const Layout layout = layoutFor(system);
    std::vector<MemoryRegion> regions;
    for (const auto& d : maps) {
        if (!d.ptr || d.len == 0) continue;
        auto* base = static_cast<std::uint8_t*>(d.ptr) + d.offset;
        const std::uint64_t begin = d.start, end = std::uint64_t{d.start} + d.len;
        for (const auto& w : layout.windows) {
            const std::uint64_t from = std::max(begin, w.begin), to = std::min(end, w.end);
            if (from >= to) continue;
            // A second descriptor for the same addresses (a mirror) adds nothing.
            if (std::ranges::any_of(regions, [&](const auto& r) { return overlaps(r, from, to); }))
                continue;
            regions.push_back(
                {static_cast<std::uint32_t>(from),
                 std::span(base + (from - begin), static_cast<std::size_t>(to - from)),
                 layout.byteXor});
        }
    }
    std::ranges::sort(regions, {}, &MemoryRegion::address);
    // Join neighbours that are one block in memory too (Mesen maps RAM in 256-byte pages).
    std::vector<MemoryRegion> merged;
    for (const auto& r : regions) {
        if (!merged.empty()) {
            auto& last = merged.back();
            if (last.address + last.data.size() == r.address &&
                last.data.data() + last.data.size() == r.data.data()) {
                last.data = std::span(last.data.data(), last.data.size() + r.data.size());
                continue;
            }
        }
        merged.push_back(r);
    }
    if (merged.empty() && systemRam.size() > layout.fallbackOffset) {
        const auto ram = systemRam.subspan(layout.fallbackOffset);
        merged.push_back(
            {layout.base, ram.first(std::min(ram.size(), layout.maxFallback)), layout.byteXor});
    }
    return CheatMemory(system, std::move(merged));
}

} // namespace retroz::emu
