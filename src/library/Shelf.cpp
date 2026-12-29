#include "library/Shelf.h"

#include "platform/Platform.h"
#include "util/Log.h"

#include <map>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::library {
namespace {

std::vector<fs::path> toPaths(const std::vector<std::string>& folders) {
    std::vector<fs::path> out;
    for (const auto& folder : folders) out.push_back(platform::pathFromUtf8(folder));
    return out;
}

} // namespace

Shelf::Shelf(std::vector<std::string>& folders, History& history, fs::path file, fs::path esDe,
             fs::path scraped, fs::path portableRoot)
    : folders_(folders), history_(history), file_(std::move(file)), esDe_(std::move(esDe)),
      scraped_(std::move(scraped)), portableRoot_(std::move(portableRoot)) {
    if (file_.empty()) return;
    if (auto index = loadIndex(file_)) {
        for (auto& folder : index->folders)
            folder = platform::resolvePortablePath(folder, portableRoot_);
        // The settings say which folders there are; the index may be older.
        index_ = withFolders(*index, toPaths(folders_));
        media_.resize(index_.games.size());
        findPictures();
    }
}

bool Shelf::add(const fs::path& folder) {
    const bool added = addFolder(folders_, folder);
    if (added) setIndex(withFolders(index_, toPaths(folders_)));
    scan();
    return added;
}

void Shelf::remove(const std::string& folder) {
    if (!removeFolder(folders_, platform::pathFromUtf8(folder))) return;
    const bool wasScanning = scanning();
    scanner_.cancel(); // it would bring the folder's games back
    setIndex(withFolders(index_, toPaths(folders_)));
    save();
    if (wasScanning) scan();
}

void Shelf::scan() {
    if (folders_.empty()) return;
    ScanRequest request;
    request.folders = toPaths(folders_);
    request.previous = index_;
    scanner_.start(std::move(request));
}

bool Shelf::poll() {
    bool changed = false;
    if (auto result = scanner_.poll(); result && !result->cancelled) {
        for (const auto& folder : result->unavailable) {
            log::warn("Library: {} can't be read now; its games are kept",
                      platform::pathToUtf8(folder));
        }
        for (const auto& folder : result->unreadable) {
            log::warn("Library: no permission to read {}", platform::pathToUtf8(folder));
        }
        log::info("Library: {} games", result->index.games.size());
        if (result->index != index_) {
            setIndex(std::move(result->index));
            save();
            changed = true;
        } else {
            // The same games, but there may be new pictures.
            findPictures();
        }
    }
    if (auto found = pictures_.poll();
        found && found->size() == index_.games.size() && *found != media_) {
        media_ = std::move(*found);
        changed = true;
    }
    return changed;
}

// The games' pictures stay until the new ones are found.
void Shelf::setIndex(Index index) {
    std::map<fs::path, GameMedia> known;
    for (std::size_t i = 0; i < media_.size(); ++i) {
        known[index_.pathOf(index_.games[i])] = std::move(media_[i]);
    }
    index_ = std::move(index);
    media_.assign(index_.games.size(), {});
    for (std::size_t i = 0; i < media_.size(); ++i) {
        if (const auto it = known.find(index_.pathOf(index_.games[i])); it != known.end()) {
            media_[i] = std::move(it->second);
        }
    }
    findPictures();
}

void Shelf::findPictures() {
    if (index_.games.empty()) {
        pictures_.cancel();
        return;
    }
    pictures_.start([index = index_, esDe = esDe_, scraped = scraped_](FileProgress& progress) {
        return findMedia(index, esDe, progress.cancel, scraped);
    });
}

void Shelf::save() const {
    if (file_.empty()) return;
    const auto store = [&] {
        if (portableRoot_.empty()) return saveIndex(index_, file_);
        auto portable = index_;
        for (auto& folder : portable.folders)
            folder = platform::portableStoredPath(folder, portableRoot_);
        return saveIndex(portable, file_);
    };
    if (const auto error = store(); !error.empty()) {
        log::warn("Could not save the library's index: {}", error);
    }
}

} // namespace retroz::library
