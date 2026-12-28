#include "systems/Bios.h"

#include "platform/Platform.h"
#include "util/Md5.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::systems {
namespace {

// The files Beetle PSX and SwanStation document, mGBA's optional GBA BIOS, and melonDS DS's
// optional DS BIOS and firmware (it has free replacements built in), and the GameCube's
// optional IPL for each region, where Dolphin's libretro core looks for it (it boots games
// without one). Firmware dumps differ from console to console, so any firmware.bin counts as
// found; so does any IPL, since there are several revisions of each.
constexpr std::array<BiosFile, 36> kManifest{{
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
    {SystemId::GameCube, "dolphin-emu/sys/gc/usa/ipl.bin", "OPTIONAL", "", false},
    {SystemId::GameCube, "dolphin-emu/sys/gc/eur/ipl.bin", "OPTIONAL", "", false},
    {SystemId::GameCube, "dolphin-emu/sys/gc/jap/ipl.bin", "OPTIONAL", "", false},
    {SystemId::Genesis, "bios_MD.bin", "OPTIONAL", "45e298905a08f9cfb38fd504cd6dbc84", false},
    {SystemId::MasterSystem, "bios_U.sms", "USA", "840481177270d5642a14ca71ee72844c", false},
    {SystemId::MasterSystem, "bios_E.sms", "EUROPE", "840481177270d5642a14ca71ee72844c", false},
    {SystemId::MasterSystem, "bios_J.sms", "JAPAN", "24a519c53f67b00640d0048ef7089105", false},
    {SystemId::GameGear, "bios.gg", "OPTIONAL", "672e104c3be3a238301aceffc3b23fd6", false},
    {SystemId::SegaCD, "bios_CD_U.bin", "USA", "854b9150240a198070150e4566ae1290", true},
    {SystemId::SegaCD, "bios_CD_E.bin", "EUROPE", "e66fa1dc5820d254611fdcdba0662372", true},
    {SystemId::SegaCD, "bios_CD_J.bin", "JAPAN", "278a9397d192149e84e820ac621a8edd", true},
    {SystemId::PCECD, "syscard3.pce", "CD", "38179df8f4ac870017db21ebcbf53114", true},
    {SystemId::Saturn, "sega_101.bin", "JAPAN", "85ec9ca47d8f6807718151cbcca8b964", true},
    {SystemId::Saturn, "mpr-17933.bin", "USA/EUROPE", "3240872c70984b6cbfda1586cab68dbe", true},
    {SystemId::Saturn, "kronos/saturn_bios.bin", "KRONOS", "", false},
    {SystemId::Saturn, "mpr-18811-mx.ic1", "KOF '95 CART", "255113ba943c92a54facd25a10fd780c",
     false},
    {SystemId::Saturn, "mpr-19367-mx.ic1", "ULTRAMAN CART", "1cd19988d1d72a3e7caa0b73234c96b4",
     false},
    {SystemId::Dreamcast, "dc/dc_boot.bin", "OPTIONAL", "e10c53c2f8b90bab96ead2d368858623", false},
    {SystemId::Dreamcast, "dc/dc_flash.bin", "OPTIONAL", "", false},
    {SystemId::Atari7800, "7800 BIOS (U).rom", "USA", "0763f1ffb006ddbe32e52d497ee848ae", false},
    {SystemId::Atari7800, "7800 BIOS (E).rom", "EUROPE", "397bb566584be7b9764e7a68974c4263", false},
    {SystemId::Lynx, "lynxboot.img", "OPTIONAL", "fcd403db69f54290b51035d82f835e7b", false},
    {SystemId::SNES, "STBIOS.bin", "SUFAMI TURBO", "d3a44ba7d42a74d3ac58cb9c14c6a5ca", false},
    {SystemId::SNES, "BS-X.bin", "SATELLAVIEW", "fed4d8242cfbed61343d53d48432aced", false},
    {SystemId::SNES, "SGB1.sfc", "SUPER GAME BOY", "b15ddb15721c657d82c5bab6db982ee9", false},
    {SystemId::SNES, "SGB2.sfc", "SUPER GAME BOY 2", "8ecd73eb4edf7ed7e81aef1be80031d5", false},
}};

bool requiredFor(const BiosFile& bios, SystemId system, std::optional<SegaCdRegion> cdRegion) {
    if (!bios.required || bios.system != system) return false;
    if (system != SystemId::SegaCD || !cdRegion) return true;
    switch (*cdRegion) {
    case SegaCdRegion::USA: return bios.region == "USA";
    case SegaCdRegion::Europe: return bios.region == "EUROPE";
    case SegaCdRegion::Japan: return bios.region == "JAPAN";
    }
    return false;
}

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

bool exactBiosName(SystemId system) {
    return system == SystemId::SNES || system == SystemId::SegaCD || system == SystemId::PCECD ||
           system == SystemId::Saturn || system == SystemId::Dreamcast ||
           system == SystemId::Atari7800 || system == SystemId::Lynx;
}

fs::path installedBios(const fs::path& dir, const BiosFile& bios) {
    if (!exactBiosName(bios.system)) return findBiosFile(dir, bios.file);
    std::error_code ec;
    auto path = dir / bios.file;
    return fs::is_regular_file(path, ec) ? path : fs::path{};
}

// Whether a keys.txt has a key: 32 hex digits, on a line that may go on with a comment. Cemu
// writes a file with an example when there is none, which doesn't count.
bool listsWiiUKeys(const fs::path& path) {
    constexpr std::string_view kExample = "541b9889519b27d363cd21604b97c67a";
    if (path.empty()) return false;
    std::ifstream stream(path);
    for (std::string line; std::getline(stream, line);) {
        line.resize(std::min(line.size(), line.find_first_of("#;")));
        std::erase_if(line, [](char c) { return c == ' ' || c == '\t' || c == '\r'; });
        const bool hex =
            std::ranges::all_of(line, [](unsigned char c) { return std::isxdigit(c) != 0; });
        if (hex && line.size() == 32 && lower(line) != kExample) return true;
    }
    return false;
}

} // namespace

bool hasWiiUDiscKey(const fs::path& dir, const fs::path& image) {
    std::error_code ec;
    return fs::is_regular_file(fs::path(image).replace_extension(".key"), ec) ||
           listsWiiUKeys(findBiosFile(dir, kWiiUKeys));
}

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
    // Each part of the path (dolphin-emu/sys/gc/usa/ipl.bin), whatever its case.
    fs::path at = dir;
    std::string_view rest = file;
    while (!rest.empty()) {
        const auto slash = rest.find('/');
        const auto part = lower(std::string(rest.substr(0, slash)));
        rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);
        fs::path next;
        for (fs::directory_iterator it(at, ec), end; !ec && it != end; it.increment(ec)) {
            if (lower(platform::pathToUtf8(it->path().filename())) == part) {
                next = it->path();
                break;
            }
        }
        if (next.empty()) return {};
        at = next;
    }
    return fs::is_regular_file(at, ec) ? at : fs::path{};
}

BiosStatus checkBios(const fs::path& dir, const BiosFile& bios) {
    const auto path = installedBios(dir, bios);
    if (path.empty()) return BiosStatus::Missing;
    if (bios.md5.empty()) return BiosStatus::Found;
    const auto md5 = md5File(path);
    return md5 && *md5 == bios.md5 ? BiosStatus::Found : BiosStatus::BadHash;
}

bool hasRequiredBios(const fs::path& dir, SystemId system, std::optional<SegaCdRegion> cdRegion) {
    bool needs = false;
    for (const auto& bios : kManifest) {
        if (!requiredFor(bios, system, cdRegion)) continue;
        needs = true;
        if (!installedBios(dir, bios).empty()) return true;
    }
    return !needs;
}

std::string missingBiosMessage(const fs::path& dir, SystemId system,
                               std::optional<SegaCdRegion> cdRegion) {
    std::string names;
    int count = 0;
    for (const auto& bios : kManifest) {
        if (!requiredFor(bios, system, cdRegion)) continue;
        if (!names.empty()) names += ", ";
        names += (exactBiosName(system) ? std::string(bios.file) : upper(bios.file)) + " (" +
                 std::string(bios.region) + ")";
        ++count;
    }
    return (count == 1 ? "Put " : "Put one of ") + names + " in " + platform::pathToUtf8(dir);
}

} // namespace retroz::systems
