#include "library/Scan.h"

#include "emu/Archive.h"
#include "emu/Content.h"
#include "library/Names.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <set>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::library {
namespace {

std::string lowercase(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

// Names other than a system's own key and name.
constexpr std::array<std::pair<std::string_view, std::string_view>, 53> kFolderNames = {{
    {"sfc", "snes"},
    {"super famicom", "snes"},
    {"super nintendo entertainment system", "snes"},
    {"famicom", "nes"},
    {"nintendo entertainment system", "nes"},
    {"family computer", "nes"},
    {"family computer disk system", "nes"},
    {"fds", "nes"},
    {"ps1", "psx"},
    {"sony playstation", "psx"},
    {"psone", "psx"},
    {"playstation 1", "psx"},
    {"sony playstation 2", "ps2"},
    {"ds", "nds"},
    {"gc", "gamecube"},
    {"ngc", "gamecube"},
    {"nintendo gamecube", "gamecube"},
    {"nintendo wii", "wii"},
    {"nintendo wii u", "wiiu"},
    {"sony psp", "psp"},
    {"md", "genesis"},
    {"megadrive", "genesis"},
    {"mega drive", "genesis"},
    {"sega genesis", "genesis"},
    {"mega drive - genesis", "genesis"},
    {"mastersystem", "sms"},
    {"sega master system", "sms"},
    {"master system - mark iii", "sms"},
    {"gamegear", "gg"},
    {"sega game gear", "gg"},
    {"megacd", "segacd"},
    {"mega cd", "segacd"},
    {"mega cd & sega cd", "segacd"},
    {"sega32x", "32x"},
    {"pc engine", "pce"},
    {"pcengine", "pce"},
    {"turbografx-16", "pce"},
    {"tg16", "pce"},
    {"supergrafx", "pce"},
    {"sgx", "pce"},
    {"pc engine cd", "pcecd"},
    {"pcenginecd", "pcecd"},
    {"turbografx-cd", "pcecd"},
    {"tgcd", "pcecd"},
    {"neo geo pocket", "ngp"},
    {"neo geo pocket color", "ngp"},
    {"ngpc", "ngp"},
    {"wonderswan color", "wonderswan"},
    {"wsc", "wonderswan"},
    {"virtual boy", "virtualboy"},
    {"atari lynx", "lynx"},
    {"switch", kSwitch},
    {"nintendo switch", kSwitch},
}};

// Bigger archives are discs, which can't be played from one, and it takes reading all of it to look
// inside.
constexpr std::uint64_t kBiggestArchive = emu::Archive::kUnpackLimit;

// Folders of pictures and videos that scrapers put next to games.
bool holdsMedia(const std::string& lowerName) {
    return lowerName == "media" || lowerName == "downloaded_media";
}

bool plays(const systems::System& system, std::string_view extension) {
    return std::ranges::find(system.extensions, extension) != system.extensions.end();
}

// The start of a small text file.
std::string readText(const fs::path& path) {
    constexpr std::size_t kMost = 64 * 1024;
    std::string text(kMost, '\0');
    const auto stream = file::open(path, file::Mode::Read);
    text.resize(stream ? std::fread(text.data(), 1, text.size(), stream.get()) : 0);
    return text;
}

// The files a .cue or .m3u names.
std::vector<fs::path> filesNamedBy(const fs::path& list, std::string_view extension) {
    std::vector<fs::path> out;
    const std::string text = readText(list);
    for (std::string_view rest = text; !rest.empty();) {
        const auto end = rest.find_first_of("\r\n");
        auto line = rest.substr(0, end);
        rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1);
        while (line.starts_with(' ') || line.starts_with('\t')) line.remove_prefix(1);
        while (line.ends_with(' ') || line.ends_with('\t')) line.remove_suffix(1);
        if (extension == "cue") { // FILE "Game (Track 1).bin" BINARY
            if (lowercase(line.substr(0, 5)) != "file ") continue;
            line.remove_prefix(5);
            if (line.starts_with('"')) {
                line = line.substr(1, line.find('"', 1) - 1);
            } else {
                line = line.substr(0, line.rfind(' '));
            }
        }
        if (line.empty() || line.starts_with('#')) continue;
        const fs::path named = platform::pathFromUtf8(line);
        out.push_back(named.is_absolute() ? named : list.parent_path() / named);
    }
    return out;
}

// A path as a key for finding the same file again, however a list spells it.
std::string sameFile(const fs::path& path) {
    return matchKey(platform::pathToUtf8(path.lexically_normal()));
}

class Scan {
public:
    Scan(const ScanRequest& request, ScanProgress& progress)
        : request_(request), progress_(progress) {}

    ScanResult run() {
        result_.index.folders = request_.folders;
        for (std::size_t i = 0; i < request_.folders.size() && !progress_.cancel; ++i) folder(i);
        result_.cancelled = progress_.cancel;
        if (!result_.cancelled) finish();
        return std::move(result_);
    }

private:
    // What was found in one folder so far.
    struct Found {
        std::map<fs::path, std::string> unpacked; // games' names without extension, and consoles
        bool unreadCue = false;                   // a .cue in the cloud, so its tracks aren't known
    };

    void folder(std::size_t number) {
        const auto& root = request_.folders[number];
        previous_.clear();
        const auto before = std::ranges::find(request_.previous.folders, root);
        if (before != request_.previous.folders.end()) {
            const auto was = static_cast<std::size_t>(before - request_.previous.folders.begin());
            for (const auto& game : request_.previous.games) {
                if (game.folder == was) previous_.emplace(game.relative, &game);
            }
        }
        std::error_code ec;
        fs::directory_iterator entries(root, ec);
        if (!ec) {
            list(entries, number, {}, consoleForFolder(platform::pathToUtf8(root.filename())));
            return;
        }
        result_.unavailable.push_back(root);
        keepPrevious(number, {});
    }

    // Keeps the games the last scan found under `inside`, which can't be read now. finish() drops
    // those this scan has found as well.
    void keepPrevious(std::size_t number, const fs::path& inside) {
        for (const auto& [relative, game] : previous_) {
            if (std::ranges::mismatch(inside, relative).in1 != inside.end()) continue;
            result_.index.games.push_back(*game);
            result_.index.games.back().folder = number;
            ++progress_.found;
        }
    }

    void list(fs::directory_iterator& entries, std::size_t number, const fs::path& inside,
              const std::string& console) {
        // A link can lead back to a folder that was listed already.
        const fs::path here = request_.folders[number] / inside;
        std::error_code ec;
        const fs::path real = fs::canonical(here, ec);
        if (!visited_.insert(ec ? here : real).second) return;

        // Tracks and archives come last. Those that belong to a .cue, or are beside the same game
        // unpacked, are left out without opening them.
        Found found;
        std::vector<fs::path> tracks;
        std::vector<fs::path> archives;
        for (const fs::directory_iterator end; entries != end;) {
            if (progress_.cancel) return;
            const fs::path& path = entries->path();
            const auto extension = file::extensionLower(path);
            if (emu::isArchive(extension)) {
                archives.push_back(path);
            } else if (extension == "bin") {
                tracks.push_back(path);
            } else {
                entry(path, number, inside / path.filename(), console, found);
            }
            entries.increment(ec);
            if (ec) {
                result_.unreadable.push_back(here);
                keepPrevious(number, inside);
                break;
            }
        }
        for (const auto& path : tracks) {
            if (progress_.cancel) return;
            if (found.unreadCue || hidden_.contains(sameFile(path))) continue;
            entry(path, number, inside / path.filename(), console, found);
        }
        for (const auto& path : archives) {
            if (progress_.cancel) return;
            const auto same = found.unpacked.find(path.stem());
            if (same != found.unpacked.end() && (console.empty() || same->second == console)) {
                continue;
            }
            entry(path, number, inside / path.filename(), console, found);
        }
    }

    void entry(const fs::path& path, std::size_t number, const fs::path& relative,
               const std::string& console, Found& found) {
        const std::string name = platform::pathToUtf8(relative.filename());
        if (name.starts_with('.')) return;
        const auto info = request_.info(path);
        if (!info) return;
        if (!info->directory) {
            file(path, *info, number, relative, console, found);
            return;
        }
        if (holdsMedia(lowercase(name))) return;
        std::error_code ec;
        fs::directory_iterator entries(path, ec);
        if (ec) {
            result_.unreadable.push_back(path);
            keepPrevious(number, relative);
            return;
        }
        const std::string own = consoleForFolder(name);
        list(entries, number, relative, own.empty() ? console : own);
    }

    void file(const fs::path& path, const platform::FileInfo& info, std::size_t number,
              const fs::path& relative, const std::string& folderConsole, Found& found) {
        // An empty file is a stand-in for a game kept elsewhere, or a copy that never finished.
        if (info.local && info.size == 0) return;
        const std::string extension = file::extensionLower(relative);
        Game game{number, relative, {}, info.size, info.modified, info.local};
        if (!decide(path, extension, folderConsole, game)) return;
        if (!info.local && extension == "cue") found.unreadCue = true;
        if (info.local && (extension == "cue" || extension == "m3u")) {
            const platform::NoDownloads guard;
            for (const auto& named : filesNamedBy(path, extension)) {
                // Lists that name each other would all vanish.
                const auto other = file::extensionLower(named);
                if (other != extension && other != "m3u") hidden_.insert(sameFile(named));
            }
        }
        found.unpacked.emplace(relative.stem(), game.console);
        result_.index.games.push_back(std::move(game));
        ++progress_.found;
    }

    // Finds the game's console. False if the file isn't a game.
    bool decide(const fs::path& path, const std::string& extension,
                const std::string& folderConsole, Game& game) const {
        if (systems::isSwitchExtension(extension)) {
            game.console = kSwitch;
            return true;
        }
        const bool archive = emu::isArchive(extension);
        const systems::System* only = nullptr;
        std::size_t count = 0;
        for (const auto& system : systems::all()) {
            if (!plays(system, extension)) continue;
            if (system.key == folderConsole) {
                game.console = folderConsole;
                return true;
            }
            only = &system;
            ++count;
        }
        if (archive && !folderConsole.empty() && folderConsole != kSwitch) {
            game.console = folderConsole;
            return true;
        }
        if (count == 1 && extension != "md") {
            game.console = only->key;
            return true;
        }
        if (count == 0 && !archive) return false;

        // Several consoles use the extension, and the folder doesn't say which.
        const auto before = previous_.find(game.relative);
        if (before != previous_.end() && before->second->size == game.size &&
            before->second->modified == game.modified && (before->second->local || !game.local)) {
            game.console = before->second->console;
            return true;
        }
        if (!game.local) return true; // to be settled once it is here
        if (archive && game.size > kBiggestArchive) return false;
        const platform::NoDownloads guard;
        auto contents = request_.identify(path);
        game.console = std::move(contents.console);
        return contents.game;
    }

    // Leaves out the discs a playlist or cue sheet stands for, and sorts.
    void finish() {
        auto& index = result_.index;
        std::erase_if(index.games, [&](const Game& game) {
            return !hidden_.empty() && hidden_.contains(sameFile(index.pathOf(game)));
        });
        const auto place = [](const Game& game) { return std::tie(game.folder, game.relative); };
        std::ranges::stable_sort(index.games, {}, place);
        const auto repeated = std::ranges::unique(index.games, {}, place);
        index.games.erase(repeated.begin(), repeated.end());
    }

    const ScanRequest& request_;
    ScanProgress& progress_;
    ScanResult result_;
    std::map<fs::path, const Game*> previous_; // the current folder's
    std::set<fs::path> visited_;
    std::set<std::string> hidden_;
};

} // namespace

Contents identifyContents(const fs::path& path) {
    if (file::extensionLower(path) == "md" && systems::sniffFileExtension(path) != "md") return {};
    emu::ContentSelection found;
    if (!emu::detectContent(path, found).empty() || !found.system) return {};
    return {true, found.choices.empty() ? std::string(found.system->key) : std::string()};
}

std::string consoleForFolder(std::string_view name) {
    // "Nintendo - Game Boy (20260101-000000)", as collections name them, is "game boy" here.
    std::string lower = lowercase(name.substr(0, name.find(" (")));
    for (const std::string_view maker : {"nintendo - ", "sony - ", "sega - "}) {
        if (lower.starts_with(maker)) lower.erase(0, maker.size());
    }
    for (const auto& system : systems::all()) {
        if (lower == system.key || lower == lowercase(system.name)) return std::string(system.key);
    }
    const auto other = std::ranges::find(kFolderNames, std::string_view(lower),
                                         &decltype(kFolderNames)::value_type::first);
    return other == kFolderNames.end() ? std::string() : std::string(other->second);
}

ScanResult scan(const ScanRequest& request, ScanProgress& progress) {
    return Scan(request, progress).run();
}

void Scanner::start(ScanRequest request) {
    stop();
    progress_ = std::make_unique<ScanProgress>();
    thread_ = std::thread([this, request = std::move(request)] {
        result_ = scan(request, *progress_);
        done_ = true;
    });
}

void Scanner::stop() {
    if (!thread_.joinable()) return;
    progress_->cancel = true;
    thread_.join();
    done_ = false;
    result_ = {};
}

std::optional<ScanResult> Scanner::poll() {
    if (!done_) return std::nullopt;
    thread_.join();
    done_ = false;
    return std::exchange(result_, {});
}

} // namespace retroz::library
