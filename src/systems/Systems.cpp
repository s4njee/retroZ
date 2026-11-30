#include "systems/Systems.h"

#include <algorithm>
#include <system_error>

namespace retroz::systems {
namespace {

const std::vector<System>& table() {
    static const std::vector<System> systems = {
        {SystemId::SNES,
         "Super Nintendo",
         {"sfc", "smc", "swc", "fig", "bs", "st"},
         {"snes9x", "bsnes"}},
    };
    return systems;
}

} // namespace

std::span<const System> all() { return table(); }

const System* forExtension(std::string_view extension) {
    for (const System& s : table()) {
        if (std::ranges::find(s.extensions, extension) != s.extensions.end()) return &s;
    }
    return nullptr;
}

std::string_view knownCoreLicense(std::string_view libraryName) {
    if (libraryName == "Snes9x") return "NON-COMMERCIAL";
    if (libraryName == "bsnes") return "GPLV3";
    return {};
}

std::string coreFileName(std::string_view coreBaseName, platform::Os os) {
    std::string name(coreBaseName);
    name += "_libretro";
    name += platform::dynamicLibraryExtension(os);
    return name;
}

std::optional<std::filesystem::path> findCore(const System& system,
                                              std::span<const std::filesystem::path> searchPaths,
                                              platform::Os os) {
    for (std::string_view core : system.cores) {
        const std::string fileName = coreFileName(core, os);
        for (const auto& dir : searchPaths) {
            auto candidate = dir / fileName;
            std::error_code ec;
            if (std::filesystem::is_regular_file(candidate, ec)) return candidate;
        }
    }
    return std::nullopt;
}

} // namespace retroz::systems
