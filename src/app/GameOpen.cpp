#include "app/GameOpen.h"

#include "platform/Platform.h"
#include "util/File.h"

#include <array>
#include <cstdio>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace retroz {
namespace {

bool readCloudFile(std::FILE* stream, std::stop_token stop) {
    std::array<char, 64 * 1024> buffer{};
    while (!stop.stop_requested()) {
        if (std::fread(buffer.data(), 1, buffer.size(), stream) < buffer.size())
            return std::feof(stream) && !std::ferror(stream);
    }
    return false;
}

bool checkFile(const fs::path& path, std::string_view descriptor, std::stop_token stop,
               std::vector<fs::path>& references) {
    std::error_code ec;
    if (stop.stop_requested() || !fs::is_regular_file(path, ec)) return false;
    std::optional<platform::FileInfo> info;
    if constexpr (platform::currentOs() == platform::Os::Windows) {
        if (descriptor.empty()) info = platform::fileInfo(path);
    }
    if (stop.stop_requested()) return false;
    const auto stream = file::open(path, file::Mode::Read);
    if (!stream || stop.stop_requested()) return false;

    if (!descriptor.empty()) {
        const auto addReference = [&](std::string_view line) {
            if (auto named = emu::discFileReference(path, descriptor, line); !named.empty())
                references.push_back(std::move(named));
        };
        std::array<char, 4096> buffer{};
        std::string line;
        while (!stop.stop_requested()) {
            const auto count = std::fread(buffer.data(), 1, buffer.size(), stream.get());
            for (const char c : std::string_view(buffer.data(), count)) {
                if (c == '\r' || c == '\n') {
                    if (!line.empty()) addReference(line);
                    line.clear();
                } else {
                    line += c;
                }
            }
            if (count < buffer.size()) {
                if (std::ferror(stream.get())) return false;
                if (!line.empty()) addReference(line);
                return !stop.stop_requested() && std::feof(stream.get());
            }
        }
        return false;
    }
    if (info && !info->local) return readCloudFile(stream.get(), stop);
    std::fgetc(stream.get());
    return !stop.stop_requested() && !std::ferror(stream.get());
}

} // namespace

GameFile checkGameFile(const fs::path& requested, std::stop_token stop, GameCheckOptions options) {
    GameFile game;
    game.requested = requested;
    std::error_code ec;
    const auto absolute = fs::absolute(requested, ec).lexically_normal();
    if (ec || stop.stop_requested()) return game;
    game.path = emu::preferCueSheet(absolute);

    std::set<fs::path> checked;
    std::vector<fs::path> files{game.path};
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (stop.stop_requested()) return game;
        const auto path = files[i];
        if (!checked.insert(path.lexically_normal()).second) continue;
        const auto ext = file::extensionLower(path);
        // A playlist names disc images, and a cue sheet names raw track files.
        // Only the outer list gets to expand a playlist.
        const auto descriptor = ext == "cue" || (i == 0 && ext == "m3u") ? ext : "";
        if (!checkFile(path, descriptor, stop, files)) {
            game.unavailable = path;
            return game;
        }
    }
    if (stop.stop_requested()) return game;
    game.readable = true;
    game.detectionError = emu::detectContent(game.path, game.selection);
    game.autoPatch = options.autoPatch;
    if (options.autoPatch.value_or(false) && !stop.stop_requested() &&
        (game.detectionError.empty() || options.coreOverride)) {
        game.sidecars =
            emu::prepareSidecarPatches(game.path, game.selection, options.coreOverride, stop);
    }
    return game;
}

GameOpen::GameOpen(Check check) : check_(std::move(check)) {}

GameOpen::~GameOpen() { cancel(); }

void GameOpen::request(fs::path path, GameCheckOptions options) {
    stop_.request_stop();
    stop_ = std::stop_source{};
    requested_ = std::move(path);
    work_.start([check = check_, path = *requested_, stop = stop_.get_token(),
                 options](library::FileProgress&) { return check(path, stop, options); });
}

void GameOpen::cancel() {
    requested_.reset();
    stop_.request_stop();
    work_.cancel();
}

std::optional<GameFile> GameOpen::poll() {
    auto game = work_.poll();
    if (!requested_ || work_.running()) return std::nullopt;
    if (!game) {
        game.emplace();
        game->requested = std::move(*requested_);
    }
    requested_.reset();
    return game;
}

} // namespace retroz
