// The library as a running program has it: the index and its file, the scan and the search for
// pictures on their threads, and the history, put together into the items the view shows.
#pragma once

#include "config/Settings.h"
#include "library/FileWork.h"
#include "library/History.h"
#include "library/Library.h"
#include "library/Media.h"
#include "library/Scan.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace retroz::library {

class Shelf {
public:
    // Reads the index in `file` (empty: none is kept). Nothing is scanned yet. `scraped` is the
    // folder of retroZ's own scraping (Scraper.h).
    Shelf(std::vector<std::string>& folders, History& history, std::filesystem::path file,
          std::filesystem::path esDe = defaultEsDeFolder(), std::filesystem::path scraped = {},
          std::filesystem::path portableRoot = {});
    Shelf(const Shelf&) = delete;
    Shelf& operator=(const Shelf&) = delete;

    // The player's folders. add() returns false if the folder was covered already; either way
    // the folders are looked through.
    bool add(const std::filesystem::path& folder);
    void remove(const std::string& folder);

    void scan();
    bool scanning() const { return scanner_.running(); }
    std::size_t found() const { return scanner_.found(); }

    // Looks for pictures and videos again, as there may be new ones.
    void findPictures();

    // Takes in what the threads finished. Returns whether the games or their pictures changed.
    bool poll();

    const Index& index() const { return index_; }
    const std::vector<GameMedia>& media() const { return media_; } // one for each game
    History& history() { return history_; }

private:
    void setIndex(Index index);
    void save() const;

    std::vector<std::string>& folders_;
    History& history_;
    std::filesystem::path file_;
    std::filesystem::path esDe_;
    std::filesystem::path scraped_;
    std::filesystem::path portableRoot_;
    Index index_;
    std::vector<GameMedia> media_;
    Scanner scanner_;

    FileWork<std::vector<GameMedia>> pictures_;
};

} // namespace retroz::library
