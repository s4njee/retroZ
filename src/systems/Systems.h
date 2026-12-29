#pragma once

#include "platform/Platform.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::systems {

enum class SystemId {
    SNES,
    NES,
    GB,
    GBC,
    GBA,
    PSX,
    N64,
    NDS,
    GameCube,
    Wii,
    WiiU,
    PSP,
    Genesis,
    MasterSystem,
    GameGear,
    SegaCD,
    Sega32X,
    Saturn,
    Dreamcast,
    PCE,
    PCECD,
    NGP,
    WonderSwan,
    VirtualBoy,
    Atari2600,
    Atari7800,
    Lynx,
    Arcade,
    PS2,
    N3DS
};

bool usesSega16BitPad(SystemId id);

enum class SegaCdRegion { USA, Europe, Japan };
std::optional<SegaCdRegion> segaCdRegion(std::span<const std::uint8_t> header);

enum class ReleaseTier { Supported, Preview, AddOn };
std::string_view releaseTierName(ReleaseTier tier);

struct System {
    SystemId id;
    std::string_view name;
    std::string_view key;
    std::vector<std::string_view> extensions; // lowercase, without dot
    std::vector<std::string_view> cores;      // core basenames in preference order
    ReleaseTier releaseTier = ReleaseTier::Preview;

    bool handheld() const;
    // Keep the original save location for SNES. Separate systems can have same-named games.
    std::filesystem::path dataSubdirectory() const;
};

std::span<const System> all();
const System* forId(SystemId id);
const System* forKey(std::string_view key);

// The system a lowercase file extension belongs to, or nullptr.
const System* forExtension(std::string_view extension);

// Switch titles are passed to Eden, not registered as a libretro system.
bool isSwitchExtension(std::string_view extension); // lowercase, without dot

// Canonical core extension for a recognizable ROM or disc header, or empty. Expects at most
// kHeaderBytes from the start of the file, so callers needn't load the whole ROM to sniff it.
inline constexpr std::size_t kHeaderBytes = 0x10200;
std::string_view sniffExtension(std::span<const std::uint8_t> bytes);
std::string_view sniffFileExtension(const std::filesystem::path& path);

// The system a file belongs to, from its lowercase extension and the start of the file (up to
// kHeaderBytes). An extension several systems share (.iso, .m3u, .rvz, .dol...) is settled by
// the header; an unknown one by sniffExtension(). nullptr when nothing matches.
const System* systemFor(std::string_view extension, std::span<const std::uint8_t> header);

struct Identified {
    const System* system = nullptr; // the best guess; null when nothing matches
    // For a disc image that no check recognizes, and that more than one system could play: those
    // systems, so that the player can choose. `system` is the first of them.
    std::vector<const System*> choices;
    std::optional<SegaCdRegion> cdRegion;
};
// The same for a file, by its lowercase extension. Looks inside a .chd, and at the disc a .cue
// describes. For a disc without a system's header it may also read the root directory.
Identified identifyFile(const std::filesystem::path& path, std::string_view extension);
Identified identifyChd(std::vector<std::uint8_t> image);

// The system a shared disc or executable header identifies.
std::optional<SystemId> sniffSystem(std::span<const std::uint8_t> header);

// A GameCube or Wii disc's title, from a plain image's header (empty for anything else).
std::string discTitle(std::span<const std::uint8_t> header);

// Extension to use if the core doesn't advertise the original spelling.
std::string_view alternateExtension(std::string_view extension);

// What a game is called on screen and in the names of its own files (snapshots, settings): the
// file's name without its extension or, for a Wii U game that is a folder of files, the folder's
// (Splatoon/code/Gambit.rpx and Splatoon/title.tmd are both Splatoon).
std::filesystem::path gameName(const std::filesystem::path& file);

// The license of a core we know, by the name it reports (retro_system_info::library_name).
// libretro has no license field; this covers the cores retroZ picks by default.
std::string_view knownCoreLicense(std::string_view libraryName);

// The core options that set a 3D core's internal resolution, for VIDEO's 3D tab: Dolphin's,
// SwanStation's, Beetle PSX HW's, Mupen64Plus-Next's, PPSSPP's and Cemu's. A core declares at most
// one of them.
std::span<const std::string_view> internalResolutionOptionKeys();

// retroZ's own option for cores that can draw with OpenGL or Vulkan: "opengl" or "vulkan". It is
// kept with the core's options.
inline constexpr std::string_view kRendererOption = "retroz_renderer";
// Whether a core, by the name it reports, is one that retroZ offers that choice for.
bool canUseVulkan(std::string_view libraryName);

// Core options that retroZ starts a core with, where its own default suits the system less. A value
// the user chose comes first.
struct OptionDefault {
    std::string_view key, value;
};
std::span<const OptionDefault> optionDefaults(std::string_view libraryName, platform::Os os);

// "snes9x" -> "snes9x_libretro.so" (per-OS suffix).
std::string coreFileName(std::string_view coreBaseName, platform::Os os);

// Searches each directory in order, using the first preferred core in that directory.
std::optional<std::filesystem::path>
findCore(std::span<const std::string_view> cores,
         std::span<const std::filesystem::path> searchPaths, platform::Os os,
         const std::function<bool(const std::filesystem::path&)>& usable = {});

} // namespace retroz::systems
