#include "systems/Bios.h"

#include "platform/Platform.h"
#include "util/Md5.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::systems {
namespace {

// The files Beetle PSX and SwanStation document, mGBA's optional GBA BIOS, and melonDS DS's
// optional DS BIOS and firmware (it has free replacements built in). Firmware dumps differ
// from console to console, so any firmware.bin counts as found.
constexpr std::array<BiosFile, 10> kManifest{{
    {SystemId::PSX, "scph5500.bin", "JAPAN", "8dd7d5296a650fac7319bce665a6a53c", true},
    {SystemId::PSX, "scph5501.bin", "USA", "490f666e1afb15b7362b406ed1cea246", true},
    {SystemId::PSX, "scph5502.bin", "EUROPE", "32736f17079d0b2b7024407c39bd3050", true},
    {SystemId::PSX, "scph1001.bin", "USA", "924e392ed05558ffdb115408c263dccf", true},
    {SystemId::PSX, "scph7001.bin", "USA", "1e68c231d0896b7eadcad1d7d8e76129", true},
    {SystemId::PSX, "scph101.bin", "USA", "6e3735ff4c7dc899ee98981385f6f3d0", true},
    {SystemId::GBA, "gba_bios.bin", "OPTIONAL", "a860e8c0b6d573d191e4ec7db1b1e4f6", false},
    {SystemId::NDS, "bios7.bin", "OPTIONAL", "df692a80a5b1bc90728bc3dfc76cd948", false},
    {SystemId::NDS, "bios9.bin", "OPTIONAL", "a392174eb3e572fed6447e956bde4b25", false},
    {SystemId::NDS, "firmware.bin", "OPTIONAL", "", false},
}};

std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string upper(std::string_view s) {
    std::string out(s);
    std::ranges::transform(out, out.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

} // namespace

std::span<const BiosFile> biosManifest() { return kManifest; }

std::string_view biosStatusName(BiosStatus status) {
    switch (status) {
    case BiosStatus::Found: return "FOUND";
    case BiosStatus::BadHash: return "BAD DUMP";
    case BiosStatus::Missing: break;
    }
    return "MISSING";
}

fs::path findBiosFile(const fs::path& dir, std::string_view file) {
    std::error_code ec;
    fs::path exact = dir / file;
    if (fs::is_regular_file(exact, ec)) return exact;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (lower(platform::pathToUtf8(it->path().filename())) == file && it->is_regular_file(ec)) {
            return it->path();
        }
    }
    return {};
}

BiosStatus checkBios(const fs::path& dir, const BiosFile& bios) {
    const auto path = findBiosFile(dir, bios.file);
    if (path.empty()) return BiosStatus::Missing;
    if (bios.md5.empty()) return BiosStatus::Found;
    const auto md5 = md5File(path);
    return md5 && *md5 == bios.md5 ? BiosStatus::Found : BiosStatus::BadHash;
}

bool hasRequiredBios(const fs::path& dir, SystemId system) {
    bool needs = false;
    for (const auto& bios : kManifest) {
        if (bios.system != system || !bios.required) continue;
        needs = true;
        if (!findBiosFile(dir, bios.file).empty()) return true;
    }
    return !needs;
}

std::string missingBiosMessage(const fs::path& dir, SystemId system) {
    std::string names;
    for (const auto& bios : kManifest) {
        if (bios.system != system || !bios.required) continue;
        if (!names.empty()) names += ", ";
        names += upper(bios.file) + " (" + std::string(bios.region) + ")";
    }
    return "Put one of " + names + " in " + platform::pathToUtf8(dir);
}

} // namespace retroz::systems
