// Reads a gamelist.xml, the file EmulationStation and ES-DE keep about a console's games and
// Skyscraper writes. Writes one only for retroZ's own folder (Scraper.h).
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::library {

// What is known about a game, for the player to read. Empty or zero where nothing is.
struct GameDetails {
    std::string name;
    std::string description;
    std::string developer;
    std::string publisher;
    std::string genre;
    std::string players; // "2" or "1-4"
    int released = 0;    // 19911121, or 19910000 when only the year is known
    float rating = 0;    // 0 to 1

    bool operator==(const GameDetails&) const = default;
};

struct ListedGame {
    bool folder = false; // describes a folder with a game in it, not a file
    std::string path;    // as it is written, usually "./Game.sfc"
    GameDetails details;
    // Media files, as they are written.
    std::string video;
    std::string screenshot;
    std::string cover;
    std::string logo;
};

struct GameList {
    std::vector<ListedGame> games;
    std::string error; // why reading stopped early; `games` holds what came before
};

GameList parseGameList(std::string_view xml);
// parseGameList() reads the same games from it.
std::string writeGameList(std::span<const ListedGame> games);

} // namespace retroz::library
