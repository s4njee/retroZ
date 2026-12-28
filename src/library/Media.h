// Finds what Skyscraper, or another scraper that writes the same files, made for the games in the
// index: details, pictures and videos. It only reads.
//
// Three layouts are known:
//   EmulationStation   <roms>/<console>/gamelist.xml, and media/ beside it
//   ES-DE              ~/ES-DE/gamelists/<console>/gamelist.xml, and
//                      ~/ES-DE/downloaded_media/<console>/, whose files are named after the games
//   retroZ's own       lists/<console>/gamelist.xml in the folder Scraper.h describes, which wins
//
// The lists may come from another computer, so a path in one is only a hint. A game is matched by
// that path, then by its file name, then by the folder it is alone in; media that the list doesn't
// give, or that isn't where it says, is looked for by the game's name.
#pragma once

#include "library/GameList.h"
#include "library/Library.h"

#include <atomic>
#include <filesystem>
#include <vector>

namespace retroz::library {

struct GameMedia {
    GameDetails details;
    // Files that exist (they may still be in the cloud), or empty.
    std::filesystem::path video;
    std::filesystem::path screenshot;
    std::filesystem::path cover;
    std::filesystem::path logo;

    bool operator==(const GameMedia&) const = default;
};

// One entry for each of `index.games`, in the same order. `esDe` is ES-DE's folder, and `scraped`
// the one retroZ has Skyscraper write to; either can be empty.
// Lists folders and reads the lists, so it belongs on a worker thread; setting `cancel` makes it
// return early with entries missing.
std::vector<GameMedia> findMedia(const Index& index, const std::filesystem::path& esDe,
                                 const std::atomic<bool>& cancel,
                                 const std::filesystem::path& scraped = {});

// Where ES-DE keeps its files unless it is told otherwise.
std::filesystem::path defaultEsDeFolder();

} // namespace retroz::library
