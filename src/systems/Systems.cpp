#include "systems/Systems.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <system_error>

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
         {"cue", "chd", "pbp", "m3u", "iso"},
         {"swanstation", "mednafen_psx_hw"}},
        {SystemId::N64,
         "Nintendo 64",
         "n64",
         {"z64", "n64", "v64"},
         {"mupen64plus_next", "parallel_n64"}},
        {SystemId::NDS, "Nintendo DS", "nds", {"nds", "dsi", "ids"}, {"melondsds", "desmume"}},
    };
    return systems;
}

bool matches(std::span<const std::uint8_t> bytes, std::size_t offset, std::string_view magic) {
    return offset <= bytes.size() && magic.size() <= bytes.size() - offset &&
           std::ranges::equal(bytes.subspan(offset, magic.size()), magic, {}, std::identity{},
                              [](char c) { return static_cast<std::uint8_t>(c); });
}

bool isSnesHeader(std::span<const std::uint8_t> bytes, std::size_t offset, unsigned mapType) {
    if (bytes.size() < offset + 64) return false;
    const auto h = bytes.subspan(offset, 64);
    const unsigned complement = static_cast<unsigned>(h[28]) | (static_cast<unsigned>(h[29]) << 8u);
    const unsigned checksum = static_cast<unsigned>(h[30]) | (static_cast<unsigned>(h[31]) << 8u);
    return (h[21] & 0xE1u) == mapType && (h[61] & 0x80u) != 0 && checksum != 0 &&
           checksum != 0xFFFF && checksum + complement == 0xFFFF;
}

} // namespace

bool System::handheld() const {
    return id == SystemId::GB || id == SystemId::GBC || id == SystemId::GBA || id == SystemId::NDS;
}

std::filesystem::path System::dataSubdirectory() const {
    return id == SystemId::SNES ? std::filesystem::path{} : std::filesystem::path{key};
}

std::span<const System> all() { return table(); }

std::span<const std::string_view> internalResolutionOptionKeys() {
    static constexpr std::array<std::string_view, 4> kKeys{
        "dolphin_efb_scale",                 // Dolphin: 1x..12x of 640x528
        "swanstation_GPU_ResolutionScale",   // SwanStation
        "beetle_psx_hw_internal_resolution", // Beetle PSX HW
        "mupen64plus-EnableNativeResFactor", // Mupen64Plus-Next (GLideN64): 0 is off
    };
    return kKeys;
}

const System* forExtension(std::string_view extension) {
    for (const System& s : table()) {
        if (std::ranges::find(s.extensions, extension) != s.extensions.end()) return &s;
    }
    return nullptr;
}

std::string_view sniffExtension(std::span<const std::uint8_t> bytes) {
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

std::string_view knownCoreLicense(std::string_view libraryName) {
    if (libraryName == "Snes9x") return "NON-COMMERCIAL";
    if (libraryName == "bsnes") return "GPLV3";
    if (libraryName == "Mesen") return "GPLV3";
    if (libraryName == "FCEUmm" || libraryName == "Gambatte") return "GPLV2";
    if (libraryName == "SameBoy") return "MIT";
    if (libraryName == "mGBA") return "MPLV2";
    if (libraryName == "melonDS DS") return "GPLV3";
    if (libraryName == "DeSmuME") return "GPLV2";
    return {};
}

std::string coreFileName(std::string_view coreBaseName, platform::Os os) {
    std::string name(coreBaseName);
    name += "_libretro";
    name += platform::dynamicLibraryExtension(os);
    return name;
}

std::optional<std::filesystem::path> findCore(std::span<const std::string_view> cores,
                                              std::span<const std::filesystem::path> searchPaths,
                                              platform::Os os) {
    for (const auto& dir : searchPaths) {
        for (std::string_view core : cores) {
            auto candidate = dir / coreFileName(core, os);
            std::error_code ec;
            if (std::filesystem::is_regular_file(candidate, ec)) return candidate;
        }
    }
    return std::nullopt;
}

} // namespace retroz::systems
