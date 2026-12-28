// BIOS files the default cores look for in the BIOS folder (the libretro system directory),
// with the MD5 of known-good dumps.
#pragma once

#include "systems/Systems.h"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace retroz::systems {

struct BiosFile {
    SystemId system;
    std::string_view file;   // core's spelling, perhaps with folders
    std::string_view region; // as the BIOS window shows it
    std::string_view md5;    // empty: any dump will do (DS firmware)
    bool required; // the system needs one of its required files; optional ones add accuracy
};

std::span<const BiosFile> biosManifest();

enum class BiosStatus { Found, Missing, BadHash };
std::string_view biosStatusName(BiosStatus status); // "FOUND", "MISSING", "BAD DUMP"

// Where `file` is in `dir`, whatever its case; empty if it isn't there.
std::filesystem::path findBiosFile(const std::filesystem::path& dir, std::string_view file);
BiosStatus checkBios(const std::filesystem::path& dir, const BiosFile& bios);

// Wii U disc images (.wud, .wux) are encrypted. Cemu looks for a disc's key in a .key file beside
// the image and in this file in the BIOS folder; whether one of them is there.
inline constexpr std::string_view kWiiUKeys = "Cemu/keys.txt";
bool hasWiiUDiscKey(const std::filesystem::path& dir, const std::filesystem::path& image);

// Whether `system` can start: it needs no BIOS, or one of its required files is present (a
// bad dump still counts; the core may accept it).
bool hasRequiredBios(const std::filesystem::path& dir, SystemId system,
                     std::optional<SegaCdRegion> cdRegion = {});
std::string missingBiosMessage(const std::filesystem::path& dir, SystemId system,
                               std::optional<SegaCdRegion> cdRegion = {});

} // namespace retroz::systems
