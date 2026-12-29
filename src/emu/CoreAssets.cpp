#include "emu/CoreAssets.h"

#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <array>
#include <format>
#include <set>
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

constexpr std::array<MirroredAssets, 2> kMirrored{{
    {"dolphin_libretro", "dolphin-emu/Sys", "dolphin_libretro.json"},
    {"ppsspp_libretro", "PPSSPP", "ppsspp_libretro.json"},
}};

// What the copy in the system folder was made from: the source folder and its version.
std::string sourceId(const fs::path& from, const fs::path& stamp) {
    std::string id = platform::pathToUtf8(from);
    if (const auto text = file::readAll(stamp))
        id += "\n" + std::string(text->begin(), text->end());
    return id;
}

// The marker beside the copy: the source's id, then the files it copied, one a line, so an
// update can tell them from files the player added.
constexpr std::string_view kFilesLine = "\n-- files --\n";

std::string markerText(const std::string& id, const fs::path& from) {
    std::string text = id + std::string(kFilesLine);
    std::error_code ec;
    for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fileEc;
        if (it->is_regular_file(fileEc)) {
            text += it->path().lexically_relative(from).generic_string() + "\n";
        }
    }
    return text;
}

struct Marker {
    std::string id;
    std::set<std::string> files; // generic relative paths
};

Marker readMarker(const fs::path& path) {
    Marker m;
    const auto data = file::readAll(path);
    if (!data) return m;
    const std::string text(data->begin(), data->end());
    const auto split = text.find(kFilesLine);
    m.id = text.substr(0, split);
    if (split == std::string::npos) return m;
    std::string_view rest = std::string_view(text).substr(split + kFilesLine.size());
    while (!rest.empty()) {
        const auto nl = rest.find('\n');
        if (nl != 0) m.files.emplace(rest.substr(0, nl));
        if (nl == std::string_view::npos) break;
        rest.remove_prefix(nl + 1);
    }
    return m;
}

} // namespace

fs::path coreAssetsDir(const fs::path& corePath) { return corePath.parent_path(); }

std::string_view pinnedDolphinCommit() {
#ifdef RETROZ_DOLPHIN_COMMIT
    return RETROZ_DOLPHIN_COMMIT;
#else
    return {};
#endif
}

std::string staleDolphinWarning(const fs::path& corePath, std::string_view pinned) {
    if (pinned.empty() || corePath.stem() != "dolphin_libretro") return {};
    const auto stamp = file::readAll(corePath.parent_path() / "dolphin_libretro.json");
    if (!stamp) return {}; // not one install-dolphin.py made
    const std::string text(stamp->begin(), stamp->end());
    // install-dolphin-nightly.py's: not the pinned version on purpose.
    if (text.find("\"nightly\"") != std::string::npos) return {};
    // The stamp is small JSON written by the script: find "commit": "<hash>".
    const auto key = text.find("\"commit\"");
    const auto open = key == std::string::npos ? key : text.find('"', text.find(':', key) + 1);
    const auto close = open == std::string::npos ? open : text.find('"', open + 1);
    if (close == std::string::npos) return {};
    const std::string_view commit = std::string_view(text).substr(open + 1, close - open - 1);
    if (commit == pinned) return {};
    return std::format("The Dolphin core in {} was built from {}, but this retroZ pins {}: run "
                       "python3 tools/install-dolphin.py to rebuild it",
                       platform::pathToUtf8(corePath.parent_path()), commit.substr(0, 12),
                       pinned.substr(0, 12));
}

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
        const Marker previous = readMarker(marker);
        if (previous.id == id && fs::is_directory(to, ec)) {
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
        // Keep what the player added to the old copy (a GameCube IPL in GC/<region>/): files
        // neither copied last time nor in the core's data now.
        std::error_code walkEc;
        for (fs::recursive_directory_iterator it(to, walkEc), end; !walkEc && it != end;
             it.increment(walkEc)) {
            std::error_code fileEc;
            if (!it->is_regular_file(fileEc)) continue;
            const fs::path relative = it->path().lexically_relative(to);
            if (previous.files.contains(relative.generic_string())) continue;
            if (fs::exists(from / relative, fileEc)) continue;
            fs::create_directories((fresh / relative).parent_path(), fileEc);
            fs::copy_file(it->path(), fresh / relative, fs::copy_options::overwrite_existing,
                          fileEc);
        }
        fs::remove_all(to, ec);
        fs::rename(fresh, to, ec);
        if (ec) {
            return std::format("Could not replace {}: {}", platform::pathToUtf8(to), ec.message());
        }
        const std::string text = markerText(id, from);
        if (auto err =
                file::writeAtomic(marker, std::vector<std::uint8_t>(text.begin(), text.end()));
            !err.empty()) {
            return err;
        }
        log::info("Copied {}'s data to {}", name, platform::pathToUtf8(to));
    }
    return {};
}

} // namespace retroz::emu
