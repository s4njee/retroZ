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
             fs::path scraped)
    : folders_(folders), history_(history), file_(std::move(file)), esDe_(std::move(esDe)),
      scraped_(std::move(scraped)) {
    if (file_.empty()) return;
    if (auto index = loadIndex(file_)) {
        // The settings say which folders there are; the index may be older.
        index_ = withFolders(*index, toPaths(folders_));
        media_.resize(index_.games.size());
        findPictures();
    }
}

Shelf::~Shelf() {
    scanner_.stop();
    stopPictures();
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
    scanner_.stop(); // it would bring the folder's games back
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
    if (pictures_.joinable() && done_) {
        pictures_.join();
        if (!cancel_ && foundMedia_.size() == index_.games.size() && foundMedia_ != media_) {
            media_ = std::move(foundMedia_);
            changed = true;
        }
        foundMedia_ = {};
    }
    return changed;
}

// The games' pictures stay until the new ones are found.
void Shelf::setIndex(Index index) {
    stopPictures();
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
    stopPictures();
    if (index_.games.empty()) return;
    pictures_ = std::thread([this, index = index_] {
        foundMedia_ = findMedia(index, esDe_, cancel_, scraped_);
        done_ = true;
    });
}

void Shelf::stopPictures() {
    cancel_ = true;
    if (pictures_.joinable()) pictures_.join();
    cancel_ = false;
    done_ = false;
    foundMedia_ = {};
}

void Shelf::save() const {
    if (file_.empty()) return;
    if (const auto error = saveIndex(index_, file_); !error.empty()) {
        log::warn("Could not save the library's index: {}", error);
    }
}

} // namespace retroz::library
