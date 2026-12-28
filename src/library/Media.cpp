#include "library/Media.h"

#include "library/Names.h"
#include "library/Scan.h"
#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::library {
namespace {

constexpr std::uintmax_t kBiggestList = 64 * 1024 * 1024;

std::string keyOf(const fs::path& path) { return matchKey(platform::pathToUtf8(path)); }

// A list may name the .zip of a game that is here unpacked, so extensions don't count.
std::string keyWithoutExtension(const fs::path& path) {
    return keyOf(path.parent_path() / path.stem());
}

struct Kind {
    fs::path GameMedia::* file;
    std::string ListedGame::* listed;
    std::array<std::string_view, 2> folders; // in media/ or downloaded_media/<console>/
    bool video;
};
const std::array<Kind, 4> kKinds = {{
    {&GameMedia::video, &ListedGame::video, {"videos", ""}, true},
    {&GameMedia::screenshot, &ListedGame::screenshot, {"screenshots", ""}, false},
    {&GameMedia::cover, &ListedGame::cover, {"covers", ""}, false},
    {&GameMedia::logo, &ListedGame::logo, {"marquees", "wheels"}, false},
}};

bool isMedia(const fs::path& file, bool video) {
    const auto extension = file::extensionLower(file);
    return video ? extension == "mp4" || extension == "m4v" || extension == "mov"
                 : extension == "png" || extension == "jpg" || extension == "jpeg";
}

// Folders' contents, listed once each: asking about thousands of files one by one is slow on a
// network drive.
class Folders {
public:
    // The file at `path`, whatever the case and Unicode form of its name; empty if there is none.
    fs::path file(const fs::path& path) {
        const auto& names = list(path.parent_path()).byName;
        const auto it = names.find(keyOf(path.filename()));
        return it == names.end() ? fs::path() : path.parent_path() / it->second;
    }
    // The picture or video in `folder` that is called `stem`.
    fs::path media(const fs::path& folder, const fs::path& stem, bool video) {
        const auto& names = list(folder).byStem;
        const auto [from, to] = names.equal_range(keyOf(stem));
        for (auto it = from; it != to; ++it) {
            if (isMedia(it->second, video)) return folder / it->second;
        }
        return {};
    }

private:
    struct Contents {
        std::unordered_map<std::string, fs::path> byName;
        std::multimap<std::string, fs::path> byStem;
    };
    const Contents& list(const fs::path& folder) {
        const auto [it, isNew] = folders_.try_emplace(folder);
        if (!isNew) return it->second;
        std::error_code ec;
        fs::directory_iterator entry(folder, ec);
        for (const fs::directory_iterator end; !ec && entry != end; entry.increment(ec)) {
            const auto name = entry->path().filename();
            it->second.byName.emplace(keyOf(name), name);
            it->second.byStem.emplace(keyOf(name.stem()), name);
        }
        return it->second;
    }
    std::map<fs::path, Contents> folders_;
};

// A gamelist.xml with its games by path and by name.
struct List {
    fs::path folder; // that relative media paths start from
    std::vector<ListedGame> games;
    std::unordered_map<std::string, const ListedGame*> byPath; // without the extension
    std::unordered_map<std::string, const ListedGame*> byName; // null if several share it
    std::unordered_map<std::string, const ListedGame*> folders;
};

// `folder` is where the console's games are, if that is known: absolute paths may start with it.
std::unique_ptr<List> readList(const fs::path& file, const fs::path& folder) {
    const auto info = platform::fileInfo(file);
    if (!info || info->directory || !info->local) return nullptr; // see Scan.h about the cloud
    if (info->size > kBiggestList) {
        log::warn("{} is too big for a game list", platform::pathToUtf8(file));
        return nullptr;
    }
    const platform::NoDownloads guard;
    const auto bytes = file::readAll(file);
    if (!bytes) {
        log::warn("Could not read {}", platform::pathToUtf8(file));
        return nullptr;
    }
    auto parsed = parseGameList({reinterpret_cast<const char*>(bytes->data()), bytes->size()});
    if (!parsed.error.empty()) {
        log::warn("{}: {}; using the {} games before it", platform::pathToUtf8(file), parsed.error,
                  parsed.games.size());
    }
    auto list = std::make_unique<List>();
    list->folder = file.parent_path();
    list->games = std::move(parsed.games);
    for (const auto& game : list->games) {
        // Windows paths may have come to a system that doesn't know backslashes.
        std::string written = game.path;
        std::ranges::replace(written, '\\', '/');
        fs::path path = platform::pathFromUtf8(written).lexically_normal();
        if (path.is_absolute() && !folder.empty()) path = path.lexically_relative(folder);
        if (!path.has_filename()) path = path.parent_path();
        if (game.folder) {
            list->folders.emplace(keyOf(path), &game);
            continue;
        }
        list->byPath.emplace(keyWithoutExtension(path), &game);
        const auto [it, isNew] = list->byName.emplace(keyOf(path.stem()), &game);
        if (!isNew) it->second = nullptr;
    }
    return list;
}

const ListedGame* find(const std::unordered_map<std::string, const ListedGame*>& games,
                       const std::string& key) {
    const auto it = games.find(key);
    return it == games.end() ? nullptr : it->second;
}

class Finder {
public:
    Finder(const Index& index, const fs::path& esDe, const std::atomic<bool>& cancel,
           const fs::path& scraped)
        : index_(index), cancel_(cancel) {
        if (!scraped.empty()) {
            for (const auto& [console, folder] : consoleFolders(scraped / "lists")) {
                if (auto list = readList(folder / "gamelist.xml", {})) {
                    scraped_.emplace(console, std::move(list));
                }
            }
        }
        if (esDe.empty()) return;
        for (const auto& [console, folder] : consoleFolders(esDe / "gamelists")) {
            if (auto list = readList(folder / "gamelist.xml", {})) {
                esDeLists_[console].push_back(std::move(list));
            }
        }
        esDeMedia_ = consoleFolders(esDe / "downloaded_media");
    }

    std::vector<GameMedia> run() {
        std::vector<GameMedia> out(index_.games.size());
        std::map<fs::path, int> gamesIn;
        for (const auto& game : index_.games) {
            if (cancel_) return out;
            const fs::path file = index_.pathOf(game);
            ++gamesIn[file.parent_path()];
            for (const auto& folder : foldersOf(game)) listIn(folder);
        }
        for (std::size_t i = 0; i < out.size() && !cancel_; ++i) {
            const auto& game = index_.games[i];
            out[i] = find(game, gamesIn[index_.pathOf(game).parent_path()] == 1);
        }
        return out;
    }

private:
    // The folders of `parent` that are named after consoles.
    static std::multimap<std::string, fs::path> consoleFolders(const fs::path& parent) {
        std::multimap<std::string, fs::path> out;
        std::error_code ec;
        fs::directory_iterator entry(parent, ec);
        for (const fs::directory_iterator end; !ec && entry != end; entry.increment(ec)) {
            auto console = consoleForFolder(platform::pathToUtf8(entry->path().filename()));
            if (!console.empty()) out.emplace(std::move(console), entry->path());
        }
        return out;
    }

    // From the folder the game is in, up to the one the player added.
    std::vector<fs::path> foldersOf(const Game& game) const {
        const fs::path& top = index_.folders.at(game.folder);
        std::vector<fs::path> out;
        for (fs::path inside = game.relative.parent_path(); !inside.empty();
             inside = inside.parent_path()) {
            out.push_back(top / inside);
        }
        out.push_back(top);
        return out;
    }

    const List* listIn(const fs::path& folder) {
        const auto [it, isNew] = lists_.try_emplace(folder);
        if (!isNew) return it->second.get();
        it->second = readList(folder / "gamelist.xml", folder);
        if (it->second) {
            auto console = consoleForFolder(platform::pathToUtf8(folder.filename()));
            if (!console.empty()) byConsole_.emplace(std::move(console), it->second.get());
        }
        return it->second.get();
    }

    GameMedia find(const Game& game, bool alone) {
        const fs::path file = index_.pathOf(game);
        const auto folders = foldersOf(game);
        const std::string name = keyOf(file.stem());

        // The console's own folder, which ES-DE's paths start from.
        fs::path consoleFolder = folders.back();
        for (const auto& folder : folders) {
            if (consoleForFolder(platform::pathToUtf8(folder.filename())) != game.console) continue;
            consoleFolder = folder;
            break;
        }

        GameMedia out;
        // What the player had retroZ get. Its list has the games' whole paths; the name finds one
        // that was moved since.
        if (const auto it = scraped_.find(game.console); it != scraped_.end()) {
            const auto* listed = library::find(it->second->byPath, keyWithoutExtension(file));
            if (!listed) listed = library::find(it->second->byName, name);
            if (listed) take(*it->second, *listed, out);
        }
        for (const auto& folder : folders) {
            if (const auto* list = listIn(folder)) use(*list, file, folder, name, alone, out);
        }
        if (const auto it = esDeLists_.find(game.console); it != esDeLists_.end()) {
            for (const auto& list : it->second) use(*list, file, consoleFolder, name, alone, out);
        }
        // A game that was moved away from its list.
        const auto [from, to] = byConsole_.equal_range(game.console);
        for (auto it = from; it != to; ++it) {
            if (const auto* listed = library::find(it->second->byName, name)) {
                take(*it->second, *listed, out);
            }
        }

        for (const auto& folder : folders) byName(folder / "media", file, folder, out);
        const auto [first, last] = esDeMedia_.equal_range(game.console);
        for (auto it = first; it != last; ++it) byName(it->second, file, consoleFolder, out);
        return out;
    }

    void use(const List& list, const fs::path& file, const fs::path& start, const std::string& name,
             bool alone, GameMedia& out) {
        const fs::path relative = file.lexically_relative(start);
        const auto* listed = library::find(list.byPath, keyWithoutExtension(relative));
        if (!listed) listed = library::find(list.byName, name);
        if (!listed && alone && relative.has_parent_path()) {
            listed = library::find(list.folders, keyOf(relative.parent_path()));
        }
        if (listed) take(list, *listed, out);
    }

    // Fills in what isn't known yet.
    void take(const List& list, const ListedGame& listed, GameMedia& out) {
        if (out.details == GameDetails{}) out.details = listed.details;
        for (const auto& kind : kKinds) {
            if (!(out.*kind.file).empty()) continue;
            std::string written = listed.*kind.listed;
            std::ranges::replace(written, '\\', '/');
            // Nothing is fetched from another computer because a list says so.
            if (written.empty() || written.starts_with("//")) continue;
            const fs::path path = platform::pathFromUtf8(written);
            out.*kind.file = folders_.file((list.folder / path).lexically_normal());
        }
    }

    void byName(const fs::path& media, const fs::path& file, const fs::path& start,
                GameMedia& out) {
        const fs::path inside = file.lexically_relative(start).parent_path();
        for (const auto& kind : kKinds) {
            for (const auto name : kind.folders) {
                if (name.empty()) continue;
                if ((out.*kind.file).empty()) {
                    out.*kind.file = folders_.media(media / name / inside, file.stem(), kind.video);
                }
                if ((out.*kind.file).empty() && !inside.empty()) {
                    out.*kind.file = folders_.media(media / name, file.stem(), kind.video);
                }
            }
        }
    }

    const Index& index_;
    const std::atomic<bool>& cancel_;
    Folders folders_;
    std::map<fs::path, std::unique_ptr<List>> lists_; // null where there is none
    std::multimap<std::string, const List*> byConsole_;
    std::map<std::string, std::unique_ptr<List>> scraped_;
    std::map<std::string, std::vector<std::unique_ptr<List>>> esDeLists_;
    std::multimap<std::string, fs::path> esDeMedia_;
};

} // namespace

std::vector<GameMedia> findMedia(const Index& index, const fs::path& esDe,
                                 const std::atomic<bool>& cancel, const fs::path& scraped) {
    return Finder(index, esDe, cancel, scraped).run();
}

fs::path defaultEsDeFolder() {
    const auto home = platform::homeDir();
    return home.empty() ? home : home / "ES-DE";
}

} // namespace retroz::library
