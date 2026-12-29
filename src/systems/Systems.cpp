#include "systems/Systems.h"

#include "systems/DiscImage.h"
#include "util/File.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace retroz::systems {
namespace {

const std::vector<System>& table() {
    static const std::vector<System> systems = {
        {SystemId::SNES,
         "Super Nintendo",
         "snes",
         {"sfc", "smc", "swc", "fig", "bs", "st"},
         {"snes9x", "bsnes"}},
        {SystemId::NES, "NES", "nes", {"nes", "fds", "unf", "unif"}, {"mesen", "fceumm"}},
        {SystemId::GB, "Game Boy", "gb", {"gb"}, {"gambatte", "sameboy"}},
        {SystemId::GBC, "Game Boy Color", "gbc", {"gbc", "cgb"}, {"gambatte", "sameboy"}},
        {SystemId::GBA, "Game Boy Advance", "gba", {"gba"}, {"mgba"}},
        {SystemId::PSX,
         "PlayStation",
         "psx",
         {"cue", "chd", "pbp", "m3u", "iso", "bin"},
         {"swanstation", "mednafen_psx_hw"}},
        {SystemId::N64,
         "Nintendo 64",
         "n64",
         {"z64", "n64", "v64"},
         {"mupen64plus_next", "parallel_n64"}},
        {SystemId::NDS, "Nintendo DS", "nds", {"nds", "dsi", "ids"}, {"melondsds", "desmume"}},
        // Dolphin reads both consoles' discs in these containers; the header says which.
        {SystemId::GameCube,
         "GameCube",
         "gamecube",
         {"gcm", "tgc", "iso", "rvz", "gcz", "wia", "ciso", "dol", "elf", "m3u"},
         {"dolphin"},
         ReleaseTier::AddOn},
        {SystemId::Wii,
         "Wii",
         "wii",
         {"wbfs", "wad", "iso", "rvz", "gcz", "wia", "ciso", "dol", "elf", "m3u"},
         {"dolphin"},
         ReleaseTier::AddOn},
        // Not .elf, though Cemu's core says it opens them: it stops when one starts (2.6).
        {SystemId::WiiU,
         "Wii U",
         "wiiu",
         {"wua", "wux", "wud", "rpx", "tmd"},
         {"cemu"},
         ReleaseTier::AddOn},
        {SystemId::PSP,
         "PlayStation Portable",
         "psp",
         {"cso", "prx", "iso", "pbp", "elf", "chd"},
         {"ppsspp"},
         ReleaseTier::AddOn},
        {SystemId::Genesis,
         "Genesis / Mega Drive",
         "genesis",
         {"md", "gen", "smd", "bin"},
         {"genesis_plus_gx"}},
        {SystemId::MasterSystem, "Master System", "sms", {"sms", "bin"}, {"genesis_plus_gx"}},
        {SystemId::GameGear, "Game Gear", "gg", {"gg", "bin"}, {"genesis_plus_gx"}},
        {SystemId::SegaCD,
         "Sega CD",
         "segacd",
         {"cue", "chd", "iso", "bin", "m3u"},
         {"genesis_plus_gx"}},
        {SystemId::Sega32X, "Sega 32X", "32x", {"32x", "bin"}, {"picodrive"}},
        {SystemId::Saturn,
         "Sega Saturn",
         "saturn",
         {"cue", "chd", "toc", "ccd", "m3u"},
         {"mednafen_saturn", "kronos"}},
        {SystemId::Dreamcast,
         "Sega Dreamcast",
         "dreamcast",
         {"gdi", "cdi", "chd", "cue", "m3u"},
         {"flycast"}},
        {SystemId::PS2,
         "PlayStation 2",
         "ps2",
         {"iso", "chd", "cue", "bin", "m3u", "zso"},
         platform::arm64() ? std::vector<std::string_view>{"armsx2", "pcsx2"}
                           : std::vector<std::string_view>{"pcsx2", "armsx2"},
         ReleaseTier::AddOn},
        {SystemId::PCE, "PC Engine / TurboGrafx-16", "pce", {"pce", "sgx"}, {"mednafen_pce"}},
        {SystemId::PCECD,
         "PC Engine CD / TurboGrafx-CD",
         "pcecd",
         {"cue", "chd", "iso"},
         {"mednafen_pce"}},
        {SystemId::NGP, "Neo Geo Pocket / Color", "ngp", {"ngp", "ngc"}, {"mednafen_ngp"}},
        {SystemId::WonderSwan,
         "WonderSwan / Color",
         "wonderswan",
         {"ws", "wsc"},
         {"mednafen_wswan"}},
        {SystemId::VirtualBoy, "Virtual Boy", "virtualboy", {"vb", "vboy"}, {"mednafen_vb"}},
        {SystemId::Atari2600, "Atari 2600", "atari2600", {"a26"}, {"stella"}},
        {SystemId::Atari7800, "Atari 7800", "atari7800", {"a78", "bin"}, {"prosystem"}},
        {SystemId::Lynx, "Atari Lynx", "lynx", {"lnx", "lyx"}, {"handy"}},
        {SystemId::Arcade, "Arcade", "arcade", {}, {"fbneo"}},
        {SystemId::N3DS,
         "Nintendo 3DS",
         "3ds",
         {"3ds", "cci", "cxi", "3dsx", "zcci", "zcxi", "z3dsx"},
         {"azahar"},
         ReleaseTier::AddOn},
    };
    return systems;
}

bool matches(std::span<const std::uint8_t> bytes, std::size_t offset, std::string_view magic) {
    return offset <= bytes.size() && magic.size() <= bytes.size() - offset &&
           std::ranges::equal(bytes.subspan(offset, magic.size()), magic, {}, std::identity{},
                              [](char c) { return static_cast<std::uint8_t>(c); });
}

std::string_view sniffSegaCartridge(std::span<const std::uint8_t> bytes) {
    if (matches(bytes, 0x100, "SEGA 32X")) return "32x";
    if (matches(bytes, 0x100, "SEGA")) return "md";
    for (const auto offset : {0x7ff0u, 0x3ff0u, 0x1ff0u}) {
        if (!matches(bytes, offset, "TMR SEGA")) continue;
        const auto region = bytes.size() > offset + 15 ? bytes[offset + 15] >> 4 : 0;
        return region >= 5 && region <= 7 ? "gg" : "sms";
    }
    return {};
}

bool isSnesHeader(std::span<const std::uint8_t> bytes, std::size_t offset, unsigned mapType) {
    if (bytes.size() < offset + 64) return false;
    const auto h = bytes.subspan(offset, 64);
    const unsigned complement = static_cast<unsigned>(h[28]) | (static_cast<unsigned>(h[29]) << 8u);
    const unsigned checksum = static_cast<unsigned>(h[30]) | (static_cast<unsigned>(h[31]) << 8u);
    return (h[21] & 0xE1u) == mapType && (h[61] & 0x80u) != 0 && checksum != 0 &&
           checksum != 0xFFFF && checksum + complement == 0xFFFF;
}

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t offset) {
    if (offset + 4 > b.size()) return 0;
    return static_cast<std::uint32_t>(b[offset]) << 24u |
           static_cast<std::uint32_t>(b[offset + 1]) << 16u |
           static_cast<std::uint32_t>(b[offset + 2]) << 8u |
           static_cast<std::uint32_t>(b[offset + 3]);
}

std::uint32_t le32(std::span<const std::uint8_t> b, std::size_t offset) {
    if (offset + 4 > b.size()) return 0;
    return static_cast<std::uint32_t>(b[offset]) | static_cast<std::uint32_t>(b[offset + 1]) << 8u |
           static_cast<std::uint32_t>(b[offset + 2]) << 16u |
           static_cast<std::uint32_t>(b[offset + 3]) << 24u;
}

bool pspElf(std::span<const std::uint8_t> b) {
    return matches(b, 0,
                   "\x7f"
                   "ELF\x01\x01\x01") &&
           b.size() >= 20 && b[18] == 8 &&
           b[19] == 0; // ELF32 little-endian MIPS, unlike Dolphin's PowerPC ELF
}

bool pspPbp(std::span<const std::uint8_t> b) {
    if (!matches(b, 0, std::string_view("\0PBP", 4)) || b.size() < 40) return false;
    const auto start = le32(b, 8);
    const auto end = le32(b, 12);
    if (start < 40 || end < start || end > b.size()) return false;
    const auto sfo = b.subspan(start, end - start);
    if (!matches(sfo, 0, std::string_view("\0PSF", 4)) || sfo.size() < 20) return false;
    const auto keys = le32(sfo, 8);
    const auto values = le32(sfo, 12);
    const auto entries = le32(sfo, 16);
    if (keys > values || values > sfo.size() || entries > (sfo.size() - 20) / 16 ||
        keys < 20 + entries * 16)
        return false;
    for (std::size_t i = 0; i < entries; ++i) {
        const auto entry = 20 + i * 16;
        const auto key = static_cast<std::size_t>(sfo[entry] | (sfo[entry + 1] << 8));
        if (key > values - keys || 9 > values - keys - key ||
            !matches(sfo, keys + key, std::string_view("CATEGORY\0", 9)))
            continue;
        const auto value = le32(sfo, entry + 12);
        if (le32(sfo, entry + 4) < 3 || value > sfo.size() - values) return false;
        for (const auto category : {"MG", "EG", "UG"}) {
            if (matches(sfo, values + value, std::string_view(category, 3))) return true;
        }
        return false; // ME (PSone Classics) and unknown categories keep the PS1 default.
    }
    return false;
}

constexpr std::size_t kIsoSector = 2048;
constexpr std::size_t kIsoDescriptor = 16 * kIsoSector;

bool isIso9660(std::span<const std::uint8_t> b) {
    return matches(b, kIsoDescriptor,
                   "\x01"
                   "CD001\x01");
}

struct IsoRoot {
    std::uint64_t offset;
    std::size_t size;
};

std::optional<IsoRoot> isoRoot(std::span<const std::uint8_t> b) {
    constexpr auto root = kIsoDescriptor + 156;
    if (!isIso9660(b) || b.size() < root + 34 || b[root] < 34 || !(b[root + 25] & 2))
        return std::nullopt;
    const auto extent = le32(b, root + 2);
    const auto length = le32(b, root + 10);
    if (!extent || !length) return std::nullopt;
    return IsoRoot{static_cast<std::uint64_t>(extent) * kIsoSector,
                   std::min<std::size_t>(length, kHeaderBytes)};
}

std::optional<IsoRoot> isoEntry(std::span<const std::uint8_t> root, std::string_view name,
                                bool directory = false) {
    for (std::size_t pos = 0; pos < root.size();) {
        const auto length = root[pos];
        if (!length) {
            pos = (pos / kIsoSector + 1) * kIsoSector;
            continue;
        }
        if (length < 34 || length > root.size() - pos) return std::nullopt;
        const auto record = root.subspan(pos, length);
        if (record[32] == name.size() && ((record[25] & 2) != 0) == directory &&
            matches(record, 33, name)) {
            return IsoRoot{std::uint64_t{le32(record, 2)} * kIsoSector, le32(record, 10)};
        }
        pos += length;
    }
    return std::nullopt;
}

bool pspIsoDirectory(std::span<const std::uint8_t> root) {
    return isoEntry(root, "PSP_GAME", true) || isoEntry(root, "UMD_DATA.BIN;1");
}

std::optional<IsoRoot> ps2BootFile(std::span<const std::uint8_t> root) {
    if (auto entry = isoEntry(root, "SYSTEM.CNF;1")) return entry;
    return isoEntry(root, "SYSTEM.CNF");
}

bool ps2BootConfig(std::span<const std::uint8_t> data) {
    std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
    while (!text.empty()) {
        const auto newline = std::min(text.find('\n'), text.size());
        const auto line = text.substr(0, newline);
        text.remove_prefix(std::min(newline + 1, text.size()));
        const auto start = line.find_first_not_of(" \t");
        const auto equal = line.find('=');
        if (start == std::string_view::npos || equal == std::string_view::npos || equal <= start) {
            continue;
        }
        const auto last = line.find_last_not_of(" \t", equal - 1);
        auto value = line.substr(equal + 1);
        const auto first = value.find_first_not_of(" \t");
        if (first == std::string_view::npos) continue;
        value.remove_prefix(first);
        if (line.substr(start, last - start + 1) == "BOOT2" && value.starts_with("cdrom0:")) {
            return true;
        }
    }
    return false;
}

bool ps2Iso(std::span<const std::uint8_t> header) {
    const auto root = isoRoot(header);
    if (!root || root->offset >= header.size()) return false;
    const auto at = static_cast<std::size_t>(root->offset);
    const auto config = ps2BootFile(header.subspan(at, std::min(root->size, header.size() - at)));
    if (!config || config->offset >= header.size()) return false;
    const auto start = static_cast<std::size_t>(config->offset);
    return ps2BootConfig(header.subspan(start, std::min(config->size, header.size() - start)));
}

bool pspIso(std::span<const std::uint8_t> b) {
    if (!isIso9660(b)) return false;
    if (matches(b, kIsoDescriptor + 8, "PSP GAME")) return true;
    const auto root = isoRoot(b);
    if (!root || root->offset >= b.size()) return false;
    const auto offset = static_cast<std::size_t>(root->offset);
    return pspIsoDirectory(b.subspan(offset, std::min(root->size, b.size() - offset)));
}

// A GameCube or Wii disc header at `offset`: the magic words at 0x1C and 0x18.
std::optional<SystemId> discAt(std::span<const std::uint8_t> b, std::size_t offset) {
    if (be32(b, offset + 0x1C) == 0xC2339F3Du) return SystemId::GameCube;
    if (be32(b, offset + 0x18) == 0x5D1C9EA3u) return SystemId::Wii;
    return std::nullopt;
}

// Dolphin's test for Wii homebrew: code that reads HID4 (mfspr rD, HID4), which only the Wii
// has. `code` is the program's text.
bool readsHid4(std::span<const std::uint8_t> code) {
    for (std::size_t i = 0; i + 4 <= code.size(); i += 4) {
        if ((be32(code, i) & 0xFC1FFFFFu) == 0x7C13FBA6u) return true;
    }
    return false;
}

// A DOL: seven text sections (offsets at 0x00, sizes at 0x90), all within `header`.
std::optional<SystemId> dolSystem(std::span<const std::uint8_t> b) {
    if (b.size() < 0x100) return std::nullopt;
    bool any = false;
    for (std::size_t i = 0; i < 7; ++i) {
        const std::uint32_t offset = be32(b, i * 4);
        const std::uint32_t size = be32(b, 0x90 + i * 4);
        if (size == 0) continue;
        any = true;
        if (offset >= b.size()) continue; // past what was read: can't tell
        const std::size_t end = std::min<std::size_t>(b.size(), std::size_t{offset} + size);
        if (readsHid4(b.subspan(offset, end - offset))) return SystemId::Wii;
    }
    return any ? std::optional<SystemId>(SystemId::GameCube) : std::nullopt;
}

// A big-endian 32-bit PowerPC ELF: its executable segments, as far as they were read.
std::optional<SystemId> elfSystem(std::span<const std::uint8_t> b) {
    if (b.size() < 0x34 ||
        !matches(b, 0,
                 "\x7F"
                 "ELF") ||
        b[4] != 1 || b[5] != 2) {
        return std::nullopt;
    }
    const std::uint32_t phoff = be32(b, 0x1C);
    const std::size_t count = static_cast<std::size_t>(b[0x2C]) << 8u | b[0x2D];
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t ph = std::size_t{phoff} + i * 32;
        if (ph + 32 > b.size()) break;
        const std::uint32_t flags = be32(b, ph + 24);
        if ((flags & 1u) == 0) continue; // not executable
        const std::uint32_t offset = be32(b, ph + 4);
        const std::uint32_t size = be32(b, ph + 16);
        if (offset >= b.size()) continue;
        const std::size_t end = std::min<std::size_t>(b.size(), std::size_t{offset} + size);
        if (readsHid4(b.subspan(offset, end - offset))) return SystemId::Wii;
    }
    return SystemId::GameCube;
}

} // namespace

std::optional<SegaCdRegion> segaCdRegion(std::span<const std::uint8_t> header) {
    for (const auto offset : {0u, 16u, 24u}) {
        if (!matches(header, offset, "SEGADISCSYSTEM")) continue;
        // Genesis Plus GX selects the BIOS from the disc's security code.
        if (header.size() > offset + 0x20b) {
            if (header[offset + 0x20b] == 0x64) return SegaCdRegion::Europe;
            if (header[offset + 0x20b] == 0xa1) return SegaCdRegion::Japan;
        }
        return SegaCdRegion::USA;
    }
    return std::nullopt;
}

std::optional<SystemId> sniffSystem(std::span<const std::uint8_t> b) {
    if (segaCdRegion(b)) return SystemId::SegaCD;
    for (const auto offset : {0u, 16u, 24u}) {
        if (matches(b, offset, "SEGA SEGASATURN")) return SystemId::Saturn;
        if (matches(b, offset, "SEGA SEGAKATANA")) return SystemId::Dreamcast;
    }
    // Plain GameCube and Wii images (.iso, .gcm), and TGC files (GameCube demo discs).
    if (const auto disc = discAt(b, 0)) return disc;
    if (be32(b, 0) == 0xAE0F38A2u) return SystemId::GameCube; // TGC
    // RVZ and WIA keep a disc type at 0x48: 1 GameCube, 2 Wii.
    if (matches(b, 0, "RVZ\x01") || matches(b, 0, "WIA\x01")) {
        const std::uint32_t type = be32(b, 0x48);
        if (type == 1) return SystemId::GameCube;
        if (type == 2) return SystemId::Wii;
        return std::nullopt;
    }
    // GCZ: little-endian magic, then the sub-type: 0 GameCube, 1 Wii.
    if (le32(b, 0) == 0xB10BC001u) {
        const std::uint32_t type = le32(b, 4);
        if (type == 0) return SystemId::GameCube;
        if (type == 1) return SystemId::Wii;
        return std::nullopt;
    }
    // CISO: a 32 KB block map, then the disc's first block.
    if (matches(b, 0, "CISO")) return discAt(b, 0x8000);
    if (matches(b, 0, "WBFS")) return SystemId::Wii;
    if (ps2Iso(b)) return SystemId::PS2;
    if (pspIso(b) || pspPbp(b) || pspElf(b)) return SystemId::PSP;
    // A PlayStation disc (the same checks as sniffExtension's).
    if (sniffExtension(b) == "iso") return SystemId::PSX;
    return std::nullopt;
}

std::string discTitle(std::span<const std::uint8_t> b) {
    if (!discAt(b, 0) || b.size() < 0x60) return {};
    std::string title(reinterpret_cast<const char*>(b.data() + 0x20), 0x40);
    if (const auto nul = title.find('\0'); nul != std::string::npos) title.resize(nul);
    while (!title.empty() && title.back() == ' ') title.pop_back();
    return title;
}

namespace {

// Every system that lists the extension.
std::vector<const System*> candidatesFor(std::string_view extension) {
    std::vector<const System*> candidates;
    for (const System& s : table()) {
        if (std::ranges::find(s.extensions, extension) != s.extensions.end()) {
            candidates.push_back(&s);
        }
    }
    return candidates;
}

// The one of `candidates` (which share `extension`) that the header shows, or null.
const System* recognize(std::span<const System* const> candidates, std::string_view extension,
                        std::span<const std::uint8_t> header) {
    // Homebrew has no disc header: GameCube unless its code is Wii-only (Dolphin decides the
    // same way, and runs either).
    const auto id = extension == "dol"                      ? dolSystem(header)
                    : extension == "elf" && !pspElf(header) ? elfSystem(header)
                                                            : sniffSystem(header);
    if (id) {
        for (const System* s : candidates) {
            if (s->id == *id) return s;
        }
    }
    return nullptr;
}

// Fills `out` from `offset` in a file, and returns how much of it there was.
using ReadAt = std::function<std::size_t(std::uint64_t offset, std::span<std::uint8_t> out)>;

std::size_t readTrack(DiscTrack& track, std::uint64_t offset, std::span<std::uint8_t> out) {
    std::size_t done = 0;
    std::array<std::uint8_t, kDiscSector> sector;
    while (done < out.size()) {
        const auto index = (offset + done) / kDiscSector;
        if (index > 0xFFFFFFFFu || !track.read(static_cast<std::uint32_t>(index), sector)) break;
        const auto from = std::span(sector).subspan((offset + done) % kDiscSector);
        const auto count = std::min(from.size(), out.size() - done);
        std::ranges::copy(from.first(count), out.subspan(done).begin());
        done += count;
    }
    return done;
}

} // namespace

const System* systemFor(std::string_view extension, std::span<const std::uint8_t> header) {
    if (extension == "bin") {
        if (segaCdRegion(header)) return forId(SystemId::SegaCD);
        if (ps2Iso(header)) return forId(SystemId::PS2);
        const auto sniffed = sniffExtension(header);
        return sniffed.empty() ? nullptr : systemFor(sniffed, header);
    }
    const auto candidates = candidatesFor(extension);
    if (candidates.empty()) {
        const std::string_view sniffed = sniffExtension(header);
        return sniffed.empty() ? nullptr : systemFor(sniffed, header);
    }
    if (candidates.size() == 1) return candidates.front();
    if (const System* found = recognize(candidates, extension, header)) return found;
    return candidates.front(); // the first listed (a PlayStation .iso or .m3u, as before)
}

namespace {

Identified identify(std::string_view extension, const ReadAt& read) {
    std::vector<std::uint8_t> buffer(kHeaderBytes);
    const auto header = std::span(buffer).first(read(0, buffer));

    auto candidates = candidatesFor(extension);
    const auto region = segaCdRegion(header);
    if (extension == "bin" || candidates.size() < 2)
        return {systemFor(extension, header), {}, region};
    const System* found = recognize(candidates, extension, header);
    if (extension != "iso" && extension != "chd" && extension != "cue") {
        return {found ? found : candidates.front(), {}, region};
    }
    // A PS2 disc's BOOT2 entry distinguishes it from a PlayStation CD. PSP discs can
    // sometimes be identified only by their root directory.
    if (!found || found->id == SystemId::PSX) {
        if (const auto root = isoRoot(header)) {
            std::vector<std::uint8_t> directory(root->size);
            directory.resize(read(root->offset, directory));
            const auto ps2 = std::ranges::find(candidates, SystemId::PS2, &System::id);
            if (ps2 != candidates.end()) {
                if (const auto config = ps2BootFile(directory)) {
                    std::array<std::uint8_t, 4096> text{};
                    const auto section = std::span(text).first(std::min(config->size, text.size()));
                    if (ps2BootConfig(section.first(read(config->offset, section)))) found = *ps2;
                }
            }
            const auto psp = std::ranges::find(candidates, SystemId::PSP, &System::id);
            if ((!found || found->id == SystemId::PSX) && psp != candidates.end() &&
                pspIsoDirectory(directory))
                found = *psp;
        }
    }
    if (found) return {found, {}, region};
    // PC Engine CDs don't have a reliable signature. Guess PC Engine only when we read
    // a data sector. A missing cue track keeps its old PlayStation default.
    if (extension == "cue" && header.empty()) return {candidates.front(), {}, region};
    const auto pce = std::ranges::find(candidates, SystemId::PCECD, &System::id);
    if (header.size() >= kDiscSector && pce != candidates.end()) {
        std::rotate(candidates.begin(), pce, pce + 1);
    }
    const System* first = candidates.front();
    return {first, std::move(candidates), region};
}

Identified identifyTrack(std::string_view extension, DiscTrack* track) {
    return identify(extension, [&](std::uint64_t offset, std::span<std::uint8_t> out) {
        return track ? readTrack(*track, offset, out) : 0;
    });
}

} // namespace

Identified identifyFile(const std::filesystem::path& path, std::string_view extension) {
    if (extension == "chd" || extension == "cue")
        return identifyTrack(extension, openDiscTrack(path, extension).get());
    std::ifstream stream(path, std::ios::binary);
    return identify(extension, [&](std::uint64_t offset, std::span<std::uint8_t> out) {
        stream.clear();
        if (!stream.seekg(static_cast<std::streamoff>(offset))) return std::size_t{0};
        stream.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
        return static_cast<std::size_t>(stream.gcount());
    });
}

Identified identifyChd(std::vector<std::uint8_t> image) {
    return identifyTrack("chd", openChd(std::move(image)).get());
}

bool usesSega16BitPad(SystemId id) {
    return id == SystemId::Genesis || id == SystemId::SegaCD || id == SystemId::Sega32X;
}

bool System::handheld() const {
    return id == SystemId::GB || id == SystemId::GBC || id == SystemId::GBA ||
           id == SystemId::NDS || id == SystemId::PSP || id == SystemId::GameGear ||
           id == SystemId::NGP || id == SystemId::WonderSwan || id == SystemId::VirtualBoy ||
           id == SystemId::Lynx || id == SystemId::N3DS;
}

std::filesystem::path System::dataSubdirectory() const {
    return id == SystemId::SNES ? std::filesystem::path{} : std::filesystem::path{key};
}

std::span<const System> all() { return table(); }

const System* forId(SystemId id) {
    const auto& systems = table();
    const auto it = std::ranges::find(systems, id, &System::id);
    return it == systems.end() ? nullptr : &*it;
}

const System* forKey(std::string_view key) {
    const auto& systems = table();
    const auto it = std::ranges::find(systems, key, &System::key);
    return it == systems.end() ? nullptr : &*it;
}

std::string_view releaseTierName(ReleaseTier tier) {
    switch (tier) {
    case ReleaseTier::Supported: return "Supported";
    case ReleaseTier::Preview: return "Preview";
    case ReleaseTier::AddOn: return "Add-on";
    }
    return {};
}

std::span<const std::string_view> internalResolutionOptionKeys() {
    static constexpr std::array<std::string_view, 8> kKeys{
        "reicast_internal_resolution",       // Flycast
        "dolphin_efb_scale",                 // Dolphin: 1x..12x of 640x528
        "swanstation_GPU_ResolutionScale",   // SwanStation
        "beetle_psx_hw_internal_resolution", // Beetle PSX HW
        "mupen64plus-EnableNativeResFactor", // Mupen64Plus-Next (GLideN64): 0 is off
        "ppsspp_internal_resolution",        // PPSSPP: 480x272 and integer multiples
        "cemu_internal_resolution",          // Cemu: 0.25x..3x of the game's own
        "citra_resolution_factor",           // Azahar
    };
    return kKeys;
}

bool canUseVulkan(std::string_view libraryName) {
    return libraryName == "dolphin-emu" || libraryName == "ARMSX2" || libraryName == "LRPS2" ||
           libraryName == "PCSX2";
}

std::span<const OptionDefault> optionDefaults(std::string_view libraryName, platform::Os os) {
    // The game waits for melonDS's render thread in every frame. When a Mac is busy with other
    // work that wait is often long enough to miss a frame, and one thread is fast enough: a heavy
    // 3D scene takes under 4 ms a frame on an M1 Max (docs/config.md).
    static constexpr std::array kMelonDs{OptionDefault{"melonds_threaded_renderer", "disabled"}};
    // Off, Dolphin ignores every code (emu/DolphinCheats.h). On, it changes nothing without one.
    static constexpr std::array kDolphin{OptionDefault{"dolphin_cheats_enabled", "enabled"}};
    if (libraryName == "dolphin-emu") return kDolphin;
    static constexpr std::array kFlycast{
        OptionDefault{"reicast_per_content_vmus", "All VMUs"},
        OptionDefault{"reicast_analog_stick_deadzone", "0%"},
    };
    static constexpr std::array kBeetleSaturn{
        OptionDefault{"beetle_saturn_analog_stick_deadzone", "0%"},
        OptionDefault{"beetle_saturn_trigger_deadzone", "0%"},
    };
    if (os == platform::Os::MacOS && libraryName == "melonDS DS") return kMelonDs;
    if (libraryName == "Flycast") return kFlycast;
    if (libraryName == "Beetle Saturn") return kBeetleSaturn;
    return {};
}

const System* forExtension(std::string_view extension) {
    for (const System& s : table()) {
        if (std::ranges::find(s.extensions, extension) != s.extensions.end()) return &s;
    }
    return nullptr;
}

bool isSwitchExtension(std::string_view extension) {
    return extension == "xci" || extension == "nsp" || extension == "nro";
}

std::string_view sniffExtension(std::span<const std::uint8_t> bytes) {
    if (matches(bytes, 0, "3DSX")) return "3dsx";
    if (matches(bytes, 0x100, "NCSD")) return "3ds";
    if (matches(bytes, 0x100, "NCCH")) return "cxi";
    if (segaCdRegion(bytes)) return "iso";
    if (bytes.size() >= 128 && bytes[0] != 0 && matches(bytes, 1, "ATARI7800")) return "a78";
    if (bytes.size() >= 64 && bytes[8] == 1 && bytes[9] == 0 && matches(bytes, 0, "LYNX"))
        return "lnx";
    if (pspElf(bytes)) return "prx"; // unique PSP mapping when the file has no known extension
    if (pspPbp(bytes)) return "pbp";
    if (pspIso(bytes) || ps2Iso(bytes)) return "iso";
    if (matches(bytes, 0, "NES\x1A")) return "nes";
    if (matches(bytes, 0, "FDS\x1A")) return "fds";
    if (matches(bytes, 0, "UNIF")) return "unif";
    if (matches(bytes, 0, "\x80\x37\x12\x40")) return "z64";
    if (matches(bytes, 0, "\x37\x80\x40\x12")) return "v64";
    if (matches(bytes, 0, "\x40\x12\x37\x80")) return "n64";

    // Cartridge logo prefixes, paired with the fixed GBA header byte or the GB model flag.
    constexpr std::string_view kNintendoLogo =
        "\x24\xFF\xAE\x51\x69\x9A\xA2\x21\x3D\x84\x82\x0A\x84\xE4\x09\xAD";
    if (bytes.size() >= 0xC0 && bytes[0xB2] == 0x96 && matches(bytes, 4, kNintendoLogo)) {
        return "gba";
    }
    // Nintendo DS: the same logo at 0xC0, and its fixed CRC (0xCF56) at 0x15C.
    if (bytes.size() >= 0x160 && bytes[0x15C] == 0x56 && bytes[0x15D] == 0xCF &&
        matches(bytes, 0xC0, kNintendoLogo)) {
        return "nds";
    }
    if (bytes.size() >= 0x150 &&
        matches(bytes, 0x104,
                std::string_view{"\xCE\xED\x66\x66\xCC\x0D\x00\x0B\x03\x73\x00\x83\x00\x0C\x00\x0D",
                                 16})) {
        return bytes[0x143] == 0x80 || bytes[0x143] == 0xC0 ? "gbc" : "gb";
    }
    if (const auto sega = sniffSegaCartridge(bytes); !sega.empty()) return sega;

    // ISO 9660 volume descriptor at sector 16. Raw MODE1 and MODE2 sectors have headers.
    for (const auto offset : {16 * 2048, 16 * 2352 + 16, 16 * 2352 + 24}) {
        const auto descriptor = static_cast<std::size_t>(offset);
        if (matches(bytes, descriptor,
                    "\x01"
                    "CD001\x01") &&
            matches(bytes, descriptor + 8, "PLAYSTATION"))
            return "iso";
    }
    for (const auto offset : {4 * 2048, 4 * 2352 + 24}) {
        const auto license = static_cast<std::size_t>(offset);
        if (matches(bytes, license + 10, "Licensed  by") &&
            matches(bytes, license + 32, "Sony Computer Entertainment"))
            return "iso";
    }

    for (const std::size_t copierHeader : {0u, 512u}) {
        if (isSnesHeader(bytes, 0x7FC0 + copierHeader, 0x20) ||
            isSnesHeader(bytes, 0xFFC0 + copierHeader, 0x21))
            return "sfc";
    }
    return {};
}

std::string_view sniffFileExtension(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return {};
    std::array<std::uint8_t, kHeaderBytes> header;
    stream.read(reinterpret_cast<char*>(header.data()),
                static_cast<std::streamsize>(header.size()));
    return sniffExtension(std::span(header).first(static_cast<std::size_t>(stream.gcount())));
}

std::string_view alternateExtension(std::string_view extension) {
    if (extension == "cgb") return "gbc";
    if (extension == "unf") return "unif";
    if (extension == "unif") return "unf";
    return {};
}

std::filesystem::path gameName(const std::filesystem::path& file) {
    const auto extension = file::extensionLower(file);
    const auto folder = file.parent_path();
    std::filesystem::path name;
    if (extension == "tmd") name = folder.filename();
    if (extension == "rpx" && folder.filename() == "code") name = folder.parent_path().filename();
    return name.empty() ? file.stem() : name;
}

std::string_view knownCoreLicense(std::string_view libraryName) {
    if (libraryName == "Snes9x" || libraryName == "Genesis Plus GX" || libraryName == "PicoDrive" ||
        libraryName == "FinalBurn Neo")
        return "NON-COMMERCIAL";
    if (libraryName == "bsnes") return "GPLV3";
    if (libraryName == "Mesen") return "GPLV3";
    if (libraryName == "FCEUmm" || libraryName == "Gambatte" || libraryName == "Beetle PCE")
        return "GPLV2";
    if (libraryName == "SameBoy") return "MIT";
    if (libraryName == "mGBA") return "MPLV2";
    if (libraryName == "melonDS DS") return "GPLV3";
    if (libraryName == "DeSmuME") return "GPLV2";
    if (libraryName == "PPSSPP") return "GPLV2";
    if (libraryName == "Cemu") return "MPLV2";
    if (libraryName == "Azahar") return "GPLV2+";
    if (libraryName == "ARMSX2" || libraryName == "LRPS2" || libraryName == "PCSX2") return "GPLV3";
    if (libraryName == "Beetle Saturn" || libraryName == "Kronos" || libraryName == "Flycast")
        return "GPLV2";
    if (libraryName == "Beetle NeoPop" || libraryName == "Beetle WonderSwan" ||
        libraryName == "Beetle VB" || libraryName == "Stella" || libraryName == "ProSystem")
        return "GPLV2";
    if (libraryName == "Handy") return "ZLIB";
    return {};
}

std::string coreFileName(std::string_view coreBaseName, platform::Os os) {
    std::string name(coreBaseName);
    name += "_libretro";
    name += platform::dynamicLibraryExtension(os);
    return name;
}

std::optional<std::filesystem::path>
findCore(std::span<const std::string_view> cores,
         std::span<const std::filesystem::path> searchPaths, platform::Os os,
         const std::function<bool(const std::filesystem::path&)>& usable) {
    for (const auto& dir : searchPaths) {
        for (std::string_view core : cores) {
            auto candidate = dir / coreFileName(core, os);
            std::error_code ec;
            if (std::filesystem::is_regular_file(candidate, ec) && (!usable || usable(candidate))) {
                return candidate;
            }
        }
    }
    return std::nullopt;
}

} // namespace retroz::systems
