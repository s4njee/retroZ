#include "emu/CoreAssets.h"

#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <array>
#include <format>
#include <string_view>
#include <system_error>

namespace retroz::emu {
namespace fs = std::filesystem;

namespace {

struct MirroredAssets {
    std::string_view core;  // the core file's name without its extension
    std::string_view dir;   // relative to both the core's directory and the system folder
    std::string_view stamp; // a file beside the core that changes with each version
};

constexpr std::array<MirroredAssets, 1> kMirrored{{
    {"dolphin_libretro", "dolphin-emu/Sys", "dolphin_libretro.json"},
}};

// What the copy in the system folder was made from: the source folder and its version.
std::string sourceId(const fs::path& from, const fs::path& stamp) {
    std::string id = platform::pathToUtf8(from);
    if (const auto text = file::readAll(stamp))
        id += "\n" + std::string(text->begin(), text->end());
    return id;
}

} // namespace

fs::path coreAssetsDir(const fs::path& corePath) { return corePath.parent_path(); }

std::string mirrorCoreAssets(const fs::path& corePath, const fs::path& systemDir) {
    const std::string name = platform::pathToUtf8(corePath.stem());
    for (const MirroredAssets& m : kMirrored) {
        if (name != m.core || systemDir.empty()) continue;
        const fs::path from = coreAssetsDir(corePath) / fs::path(m.dir);
        std::error_code ec;
        if (!fs::is_directory(from, ec)) return {}; // nothing shipped beside this core
        const fs::path to = systemDir / fs::path(m.dir);
        const fs::path marker = to.parent_path() / (to.filename().string() + ".retroz");
        const std::string id = sourceId(from, coreAssetsDir(corePath) / fs::path(m.stamp));
        if (const auto current = file::readAll(marker);
            current && std::string(current->begin(), current->end()) == id &&
            fs::is_directory(to, ec)) {
            return {}; // already copied from this version
        }
        // Copy next to it first, so a failed copy never leaves half a folder in its place.
        const fs::path fresh = to.parent_path() / (to.filename().string() + ".new");
        fs::remove_all(fresh, ec);
        fs::create_directories(to.parent_path(), ec);
        fs::copy(from, fresh, fs::copy_options::recursive, ec);
        if (ec) {
            fs::remove_all(fresh, ec);
            return std::format("Could not copy {} to {}: {}", platform::pathToUtf8(from),
                               platform::pathToUtf8(to), ec.message());
        }
        fs::remove_all(to, ec);
        fs::rename(fresh, to, ec);
        if (ec) {
            return std::format("Could not replace {}: {}", platform::pathToUtf8(to), ec.message());
        }
        if (auto err = file::writeAtomic(marker, std::vector<std::uint8_t>(id.begin(), id.end()));
            !err.empty()) {
            return err;
        }
        log::info("Copied {}'s data to {}", name, platform::pathToUtf8(to));
    }
    return {};
}

} // namespace retroz::emu
