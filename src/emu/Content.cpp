#include "emu/Content.h"

#include "platform/Platform.h"
#include "systems/DiscImage.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <fstream>
#include <memory>
#include <random>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool knownArcadeRomset(const fs::path& archive) {
    static const auto drivers = [] {
        auto dirs = platform::coreSearchPaths();
        const auto program = platform::executableDir();
        dirs.insert(dirs.begin(), program);
        if (platform::currentOs() == platform::Os::Linux && program.filename() == "bin") {
            dirs.insert(dirs.begin(), program.parent_path() / "share" / "retroz");
        }
        std::vector<std::string> names;
        for (const auto& dir : dirs) {
            const auto list = dir / "fbneo-arcade.txt";
            std::error_code ec;
            const auto size = fs::file_size(list, ec);
            if (dir.empty() || ec || size > 512 * 1024) continue;
            std::ifstream stream(list);
            for (std::string line; std::getline(stream, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) names.push_back(std::move(line));
            }
            if (!names.empty()) break;
        }
        std::ranges::sort(names);
        return names;
    }();
    return std::ranges::binary_search(drivers, lower(platform::pathToUtf8(archive.stem())));
}

std::string acceptedExtension(std::string_view ext,
                              const std::function<bool(std::string_view)>& accepts) {
    if (accepts(ext)) return std::string(ext);
    const auto other = systems::alternateExtension(ext);
    return !other.empty() && accepts(other) ? std::string(other) : std::string{};
}

// Different sessions (including other processes) can extract same-named ROMs concurrently.
std::string stageContent(const fs::path& tempDir, const fs::path& filename,
                         std::span<const std::uint8_t> bytes, Content& out) {
    std::error_code ec;
    fs::create_directories(tempDir, ec);
    if (ec) return std::format("Could not create temporary directory: {}", ec.message());
    std::random_device random;
    for (int attempt = 0; attempt < 10; ++attempt) {
        const auto dir = tempDir / std::format("rom-{:08x}", random());
        if (!fs::create_directory(dir, ec)) {
            if (ec) return std::format("Could not create temporary directory: {}", ec.message());
            continue;
        }
        out.tempDirectory = dir;
        out.corePath = dir / filename;
        auto error = file::writeAtomic(out.corePath, bytes);
        if (!error.empty()) releaseContent(out);
        return error;
    }
    return "Could not create a temporary ROM directory";
}

// --- Soft-patching ------------------------------------------------------------------------------

bool discImage(std::string_view ext) {
    for (const char* disc :
         {"cue", "bin", "img", "iso", "chd", "pbp", "m3u", "ccd",  "mds",  "cdi", "gdi",
          "toc", "ecm", "gcm", "tgc", "rvz", "gcz", "wia", "ciso", "wbfs", "wad", "cso"}) {
        if (ext == disc) return true;
    }
    return false;
}

// Bare PC Engine disc images can contain cooked sectors or raw sectors with the CD sync header.
std::string_view isoTrackMode(const fs::path& path) {
    constexpr std::array<std::uint8_t, 12> sync{0,    0xff, 0xff, 0xff, 0xff, 0xff,
                                                0xff, 0xff, 0xff, 0xff, 0xff, 0};
    std::array<std::uint8_t, 16> header{};
    std::ifstream stream(path, std::ios::binary);
    if (stream.read(reinterpret_cast<char*>(header.data()),
                    static_cast<std::streamsize>(header.size())) &&
        std::ranges::equal(sync, std::span(header).first(sync.size()))) {
        if (header[15] == 1) return "MODE1/2352";
        if (header[15] == 2) return "MODE2/2352";
    }
    return "MODE1/2048";
}

// The file's name without its directory and extension ("dir/Game.sfc" -> "Game").
std::string_view stemOf(std::string_view name) {
    name = name.substr(name.find_last_of("/\\") + 1);
    const auto dot = name.find_last_of('.');
    return dot == std::string_view::npos ? name : name.substr(0, dot);
}

fs::path memberSidecarBase(const fs::path& source, std::string_view entry) {
    return source.parent_path() / platform::pathFromUtf8(std::string(stemOf(entry)) + ".x");
}

std::optional<SidecarPatch> readSidecar(const fs::path& source, std::stop_token stop = {}) {
    for (const auto& candidate : patchCandidates(source)) {
        if (stop.stop_requested()) break;
        std::error_code ec;
        if (!fs::is_regular_file(candidate, ec)) continue;
        auto bytes = file::readAll(candidate);
        if (bytes)
            return SidecarPatch{platform::pathToUtf8(candidate.filename()), std::move(*bytes)};
    }
    return std::nullopt;
}

std::optional<SidecarPatch> readEmbeddedPatch(const fs::path& source, std::string_view entry,
                                              Archive* archive) {
    if (!archive || entry.empty()) return std::nullopt;
    const auto dirEnd = entry.find_last_of("/\\");
    const std::string prefix(dirEnd == std::string_view::npos ? std::string_view{}
                                                              : entry.substr(0, dirEnd + 1));
    for (const char* ext : {".bps", ".ups", ".ips"}) {
        const std::string wanted = lower(prefix + std::string(stemOf(entry)) + ext);
        for (unsigned i = 0; i < archive->count(); ++i) {
            const auto name = archive->name(i);
            if (!name || lower(*name) != wanted) continue;
            if (auto bytes = archive->extract(i)) {
                return SidecarPatch{platform::pathToUtf8(source.filename()) + "/" + *name,
                                    std::move(*bytes)};
            }
        }
    }
    return std::nullopt;
}

// Prefer a patch beside the game, then one named after the archive member, then an embedded patch.
const SidecarPatch* findPatch(const fs::path& source, std::string_view entry, Archive* archive,
                              const SidecarPatches* prepared, std::optional<SidecarPatch>& local) {
    if (prepared) {
        if (prepared->source) return &*prepared->source;
        const auto member = prepared->members.find(stemOf(entry));
        if (member != prepared->members.end()) return &member->second;
    } else {
        local = readSidecar(source);
        if (!local && !entry.empty()) local = readSidecar(memberSidecarBase(source, entry));
        if (local) return &*local;
    }
    local = readEmbeddedPatch(source, entry, archive);
    return local ? &*local : nullptr;
}

void applyFound(const SidecarPatch& patch, std::vector<std::uint8_t>& data, Content& out) {
    out.patchName = patch.name;
    auto result = applyPatch(patch.bytes, data);
    // A UPS or BPS patch made for a SNES game without the 512-byte copier header some dumps
    // have: patch the game without it.
    if (result.status == PatchStatus::WrongGame && data.size() % 1024 == 512) {
        std::vector<std::uint8_t> headerless(data.begin() + 512, data.end());
        if (applyPatch(patch.bytes, headerless).status == PatchStatus::Applied) {
            data = std::move(headerless);
            result = {PatchStatus::Applied, {}};
            log::info("Patched without the game's 512-byte header");
        }
    }
    out.patchStatus = result.status;
    out.patchError = result.error;
    if (result.status == PatchStatus::Applied) {
        log::info("Applied patch {}", patch.name);
    } else {
        log::warn("Patch {} not applied: {}", patch.name, result.error);
    }
}

} // namespace

std::vector<std::string> splitExtensions(std::string_view list) {
    std::vector<std::string> out;
    while (!list.empty()) {
        const auto bar = list.find('|');
        std::string ext = lower(std::string(list.substr(0, bar)));
        if (!ext.empty()) out.push_back(std::move(ext));
        if (bar == std::string_view::npos) break;
        list.remove_prefix(bar + 1);
    }
    return out;
}

fs::path preferCueSheet(const fs::path& path) {
    const auto ext = file::extensionLower(path);
    if (ext != "bin" && ext != "img") return path;
    const auto sniffed = systems::sniffFileExtension(path);
    if (!sniffed.empty() && sniffed != "iso") return path;
    std::error_code ec;
    for (const char* cue : {".cue", ".CUE", ".Cue"}) {
        auto candidate = path;
        candidate.replace_extension(cue);
        if (fs::is_regular_file(candidate, ec)) return candidate;
    }
    return path;
}

fs::path discFileReference(const fs::path& descriptor, std::string_view extension,
                           std::string_view line) {
    const auto trim = [](std::string_view text) {
        constexpr std::string_view space = " \t\r";
        const auto first = text.find_first_not_of(space);
        if (first == std::string_view::npos) return std::string_view{};
        return text.substr(first, text.find_last_not_of(space) - first + 1);
    };
    if (line.starts_with("\xef\xbb\xbf")) line.remove_prefix(3);
    line = trim(line);
    if (extension == "cue") {
        if (line.size() < 5 || (line[4] != ' ' && line[4] != '\t') ||
            lower(std::string(line.substr(0, 4))) != "file")
            return {};
        line = trim(line.substr(5));
        if (line.starts_with('"')) {
            const auto end = line.find('"', 1);
            if (end == std::string_view::npos) return {};
            line = line.substr(1, end - 1);
        } else {
            const auto type = line.find_last_of(" \t");
            if (type == std::string_view::npos) return {};
            line = trim(line.substr(0, type));
        }
    } else if (extension != "m3u" || line.starts_with('#')) {
        return {};
    }
    if (line.empty()) return {};
    return descriptor.parent_path() / platform::pathFromUtf8(line);
}

namespace {

// The first file an .m3u playlist lists, relative to the playlist; empty if none.
fs::path firstPlaylistEntry(const fs::path& playlist) {
    std::ifstream stream(playlist);
    for (std::string line; std::getline(stream, line);)
        if (auto entry = discFileReference(playlist, "m3u", line); !entry.empty()) return entry;
    return {};
}

systems::Identified systemOf(const fs::path& path, const std::string& extension) {
    if (extension == "m3u") {
        // A playlist belongs to the system of its discs.
        const fs::path first = firstPlaylistEntry(path);
        if (!first.empty() && file::extensionLower(first) != "m3u") {
            const auto playlists = [](const systems::System* s) {
                return s && std::ranges::find(s->extensions, "m3u") != s->extensions.end();
            };
            auto disc = systems::identifyFile(first, file::extensionLower(first));
            std::erase_if(disc.choices, std::not_fn(playlists));
            if (!playlists(disc.system) && !disc.choices.empty())
                disc.system = disc.choices.front();
            if (disc.choices.size() < 2) disc.choices.clear();
            if (playlists(disc.system)) return disc;
        }
        return {systems::forExtension(extension), {}, {}};
    }
    return systems::identifyFile(path, extension);
}

bool patchableContent(std::string_view ext, const ContentSelection* selection) {
    if (ext == "bin" && selection && selection->system)
        return selection->system->id == systems::SystemId::Genesis;
    return !discImage(ext);
}

bool useHeaderExtension(std::string_view extension, const systems::System* system) {
    if (!system) return false;
    if (extension == "bin")
        return system->id != systems::SystemId::Genesis &&
               system->id != systems::SystemId::SegaCD && system->id != systems::SystemId::PSX;
    return !systems::forExtension(extension);
}

bool dolphinSystem(const systems::System* s) {
    return s && (s->id == systems::SystemId::GameCube || s->id == systems::SystemId::Wii);
}

// Why an archive, or a file in it, can't be read.
std::string archiveError(const fs::path& path, Archive::Problem problem) {
    const auto name = platform::pathToUtf8(path.filename());
    if (problem == Archive::Problem::TooBig)
        return std::format("{} is too big to open: extract it first", name);
    if (problem == Archive::Problem::Unsupported)
        return std::format("{} has a password or a compression retroZ can't read: extract it first",
                           name);
    return std::format("{} is damaged", name);
}

std::shared_ptr<Archive> openArchive(const fs::path& path, const std::string& extension,
                                     std::string& error) {
    std::error_code ec;
    if (extension == "7z" && fs::file_size(path, ec) > Archive::kUnpackLimit && !ec) {
        error = archiveError(path, Archive::Problem::TooBig); // don't read gigabytes to say so
        return nullptr;
    }
    auto bytes = file::readAll(path);
    if (!bytes) {
        error = std::format("Could not read {}", platform::pathToUtf8(path));
        return nullptr;
    }
    auto problem = Archive::Problem::None;
    std::shared_ptr<Archive> archive = Archive::open(std::move(*bytes), extension, problem);
    if (problem == Archive::Problem::Damaged) {
        error = std::format("{} is not a valid {} file", platform::pathToUtf8(path), extension);
    } else if (!archive) {
        error = archiveError(path, problem);
    }
    return archive;
}

} // namespace

SidecarPatches prepareSidecarPatches(const fs::path& path, const ContentSelection& selection,
                                     bool coreOverride, std::stop_token stop) {
    SidecarPatches patches;
    const auto ext = file::extensionLower(path);
    if (!isArchive(ext)) {
        const bool possibleGenesis =
            ext == "bin" && std::ranges::any_of(selection.choices, [](const auto* system) {
                return system->id == systems::SystemId::Genesis;
            });
        if (patchableContent(ext, &selection) ||
            (!selection.extension.empty() && patchableContent(selection.extension, &selection)) ||
            possibleGenesis)
            patches.source = readSidecar(path, stop);
        return patches;
    }

    auto archive = selection.archive;
    if (!archive && coreOverride && !stop.stop_requested()) {
        std::string error;
        archive = openArchive(path, ext, error);
    }
    if (!archive || (!coreOverride && !patchableContent(selection.extension, &selection)))
        return patches;

    patches.source = readSidecar(path, stop);
    if (patches.source) return patches;

    const unsigned first = coreOverride ? 0 : selection.archiveIndex;
    const unsigned end = coreOverride ? archive->count() : first + 1;
    for (unsigned i = first; i < end && !stop.stop_requested(); ++i) {
        const auto entry = archive->name(i);
        if (!entry || !archive->supported(i)) continue;
        const auto stem = std::string(stemOf(*entry));
        if (stem.empty() || patches.members.contains(stem)) continue;
        if (auto patch = readSidecar(memberSidecarBase(path, *entry), stop))
            patches.members.emplace(stem, std::move(*patch));
    }
    return patches;
}

std::string detectContent(const fs::path& path, ContentSelection& out) {
    out = {};
    const auto extension = file::extensionLower(path);
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        return std::format("File not found: {}", platform::pathToUtf8(path));
    }
    if (!isArchive(extension)) {
        out.extension = extension;
        auto identified = systemOf(path, extension);
        out.system = identified.system;
        out.choices = std::move(identified.choices);
        out.cdRegion = identified.cdRegion;
        if (useHeaderExtension(extension, out.system))
            out.extension = systems::sniffFileExtension(path);
        return out.system ? std::string{} : std::string(kUnsupportedFile);
    }

    std::string error;
    auto archive = openArchive(path, extension, error);
    if (!archive) return error;
    const std::string_view advice = extension == "zip" ? "unzip it first" : "extract it first";
    for (unsigned i = 0; i < archive->count(); ++i) {
        const auto name = archive->name(i);
        if (!name || !archive->supported(i)) continue;
        auto ext = file::extensionLower(platform::pathFromUtf8(*name));
        const auto* system = systems::forExtension(ext);
        std::vector<const systems::System*> choices;
        std::optional<systems::SegaCdRegion> cdRegion;
        if (ext == "cue" || ext == "m3u") {
            return std::format("A .{} needs its other files: {}", ext, advice);
        }
        if (ext == "chd") {
            auto image = archive->extract(i);
            if (!image) {
                if (error.empty()) error = archiveError(path, archive->problem());
                continue;
            }
            auto disc = systems::identifyChd(std::move(*image));
            system = disc.system;
            choices = std::move(disc.choices);
            cdRegion = disc.cdRegion;
        } else if (!system || ext == "md" || ext == "bin" || ext == "iso" || ext == "pbp" ||
                   ext == "elf") {
            const auto header = archive->header(i);
            if (archive->problem() != Archive::Problem::None) {
                // Perhaps the game: say so if no other file is one.
                if (error.empty()) error = archiveError(path, archive->problem());
                continue;
            }
            if (ext == "md" && systems::sniffExtension(header) != "md") continue;
            system = systems::systemFor(ext, header);
            if (useHeaderExtension(ext, system)) ext = systems::sniffExtension(header);
            cdRegion = systems::segaCdRegion(header);
        }
        if (system && system->id == systems::SystemId::PSP)
            return std::format("PSP games can't be opened from a .{}: {}", extension, advice);
        if (dolphinSystem(system) ||
            (system && system->id == systems::SystemId::WiiU && ext != "rpx")) {
            // A disc is gigabytes: unpacked into memory it would be too big to open.
            return std::format("{} discs can't be opened from a .{}: {}", system->name, extension,
                               advice);
        }
        if (system) {
            out = {system, std::move(ext), std::move(choices), std::move(archive), i, cdRegion};
            return {};
        }
    }
    if (!error.empty()) return error;
    if (extension == "zip" && knownArcadeRomset(path)) {
        out.system = systems::forId(systems::SystemId::Arcade);
        out.extension = extension;
        return {};
    }
    return std::string(kUnsupportedFile);
}

std::string openContent(const fs::path& path, const std::function<bool(std::string_view)>& accepts,
                        const std::function<bool(std::string_view)>& needFullpath,
                        const fs::path& tempDir, Content& out, const ContentSelection* selection,
                        bool blockExtract, bool autoPatch, const SidecarPatches* sidecars) {
    releaseContent(out);
    out = Content{};
    out.sourcePath = path;
    out.corePath = path;
    out.extension = file::extensionLower(path);
    const std::string pathUtf8 = platform::pathToUtf8(path);

    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return std::format("File not found: {}", pathUtf8);

    const bool archived = isArchive(out.extension);
    const bool useMember = archived && selection && selection->archive && !blockExtract;
    const bool extract = archived && (useMember || (!blockExtract && !accepts(out.extension)));
    if (!extract) {
        const std::string original = out.extension;
        if (selection && !selection->extension.empty() && !archived) {
            out.extension = acceptedExtension(selection->extension, accepts);
        }
        if (out.extension.empty() || !accepts(out.extension)) {
            out.extension = acceptedExtension(original, accepts);
        }
        if (out.extension.empty() && original == "cue" && selection && selection->system &&
            selection->system->id == systems::SystemId::PS2) {
            const auto track = systems::cueDataFile(path);
            const auto ext = file::extensionLower(track);
            if (track.empty() || !accepts(ext)) {
                return "Open the PlayStation 2 disc as an ISO, CHD or single-track BIN";
            }
            if (!fs::is_regular_file(track, ec))
                return "The PlayStation 2 disc track was not found";
            out.corePath = track;
            out.extension = ext;
            if (!needFullpath(ext)) {
                auto data = file::readAll(track);
                if (!data) return "Could not read the PlayStation 2 disc track";
                out.data = std::move(*data);
            }
            return {};
        }
        const bool pceIso = original == "iso" && selection && selection->system &&
                            selection->system->id == systems::SystemId::PCECD;
        // A disc image for a core that needs a cue sheet. A bare PlayStation BIN/IMG is
        // assumed to be MODE2/2352. A PC Engine ISO can also have cooked sectors.
        if (out.extension.empty() && (original == "bin" || original == "img" || pceIso) &&
            accepts("cue")) {
            const auto absolute = platform::pathToUtf8(fs::absolute(path));
            if (absolute.find_first_of("\"\r\n") != std::string::npos)
                return "Rename the disc image so its path can be written in a cue sheet";
            const std::string sheet =
                std::format("FILE \"{}\" BINARY\n  TRACK 01 {}\n    INDEX 01 00:00:00\n", absolute,
                            pceIso ? isoTrackMode(path) : "MODE2/2352");
            auto name = path.filename();
            name.replace_extension("cue");
            out.extension = "cue";
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(sheet.data());
            return stageContent(tempDir, name, std::span(bytes, sheet.size()), out);
        }
        if (out.extension.empty()) {
            return std::format("This core can't open .{} files", original);
        }
        const bool renamed = out.extension != original;
        const bool byPath = needFullpath(out.extension);
        // Not an archive the core opens itself: a patch is for the game, not the archive.
        std::optional<SidecarPatch> localPatch;
        const auto* patch = autoPatch && !archived && patchableContent(out.extension, selection)
                                ? findPatch(path, {}, nullptr, sidecars, localPatch)
                                : nullptr;
        if (byPath && !renamed && !patch) return {};
        std::error_code sizeEc;
        if (byPath && fs::file_size(path, sizeEc) > std::uintmax_t{256} * 1024 * 1024) {
            if (!renamed) return {}; // too big to copy: the core reads it, unpatched
            return std::format("This core can't open .{} files", original); // no 700 MB copies
        }
        auto data = file::readAll(path);
        if (!data) return std::format("Could not read {}", pathUtf8);
        if (patch) applyFound(*patch, *data, out);
        if (byPath && !renamed && !out.patched()) return {};
        if (renamed || out.patched()) {
            auto name = path.filename();
            name.replace_extension(out.extension);
            if (byPath) return stageContent(tempDir, name, *data, out);
            if (renamed) out.corePath.replace_extension(out.extension);
        }
        out.data = std::move(*data);
        return {};
    }

    std::string error;
    const auto archive = useMember ? selection->archive : openArchive(path, out.extension, error);
    if (!archive) return error;
    auto index = useMember ? std::optional(selection->archiveIndex) : std::nullopt;
    std::string ext = useMember ? acceptedExtension(selection->extension, accepts) : std::string{};
    if (useMember && ext.empty()) {
        return std::format("This core can't open .{} files", selection->extension);
    }
    if (!index) {
        for (unsigned i = 0; i < archive->count(); ++i) {
            const auto name = archive->name(i);
            if (!name || !archive->supported(i)) continue;
            ext = acceptedExtension(file::extensionLower(platform::pathFromUtf8(*name)), accepts);
            if (!ext.empty()) {
                index = i;
                break;
            }
        }
    }
    if (!index) return std::format("No playable file found in {}", pathUtf8);
    const auto entry = archive->name(*index);
    if (!entry) return std::format("Could not find selected entry in {}", pathUtf8);
    auto data = archive->extract(*index);
    if (!data) {
        return archive->problem() == Archive::Problem::Damaged
                   ? std::format("Could not extract {} from {}", *entry, pathUtf8)
                   : archiveError(path, archive->problem());
    }
    if (autoPatch && patchableContent(ext, selection)) {
        std::optional<SidecarPatch> localPatch;
        if (const auto* patch = findPatch(path, *entry, archive.get(), sidecars, localPatch))
            applyFound(*patch, *data, out);
    }

    out.entryName = *entry;
    out.extension = ext;
    if (needFullpath(ext)) {
        // Use a safe basename, with no directory or drive from the archive member.
        const auto base = std::string_view(*entry).substr(entry->find_last_of("/\\") + 1);
        auto filename =
            !base.empty() && base != "." && base != ".." && base.find(':') == std::string_view::npos
                ? platform::pathFromUtf8(base)
                : path.filename();
        if (selection && selection->saveBySourceName) filename = path.filename();
        if (file::extensionLower(filename) != ext) filename.replace_extension(ext);
        return stageContent(tempDir, filename, *data, out);
    }
    // RetroArch convention for archive members: "archive.zip#entry".
    out.corePath = platform::pathFromUtf8(pathUtf8 + "#" + *entry);
    if (file::extensionLower(out.corePath) != ext) out.corePath.replace_extension(ext);
    out.data = std::move(*data);
    return {};
}

void releaseContent(Content& content) {
    if (!content.tempDirectory.empty()) {
        std::error_code ec;
        fs::remove(content.corePath, ec);
        fs::remove(content.tempDirectory, ec);
        content.tempDirectory.clear();
    }
}

} // namespace retroz::emu
