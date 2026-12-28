// The player's favourites, and when and how long each game was played. One file in retroZ's data
// folder holds it for every part of retroZ; nothing is written next to the games.
//
// A game is known by its console and its file name without the extension, as its saves are. So it
// can be moved, its folder renamed, or its zip unpacked. Two games of one console with the same
// name share an entry, as they share a save.
#pragma once

#include "library/Library.h"

#include <compare>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace retroz::library {

struct GameKey {
    std::string console; // as Game::console
    std::string name;    // UTF-8

    GameKey(std::string_view consoleKey, const std::filesystem::path& file);
    explicit GameKey(const Game& game) : GameKey(game.console, game.relative) {}
    auto operator<=>(const GameKey&) const = default;
};

struct PlayRecord {
    bool favourite = false;
    std::int64_t lastPlayed = 0; // seconds since 1970; 0 = never
    std::uint64_t seconds = 0;   // played in total

    bool operator==(const PlayRecord&) const = default;
};

class History {
public:
    // Reads `file` if it exists. An empty path keeps the history in memory only.
    explicit History(std::filesystem::path file);

    PlayRecord get(const GameKey& game) const; // all zero for a game without an entry
    const std::map<GameKey, PlayRecord>& all() const { return records_; }

    void setFavourite(const GameKey& game, bool favourite);
    // The game was started. Takes over what was kept while its console wasn't known.
    void started(const GameKey& game, std::int64_t now);
    void addPlayTime(const GameKey& game, std::uint64_t seconds);

    // Writes the file if anything changed. Returns an error message, or empty.
    std::string save();

private:
    bool parse(std::string_view text); // false if anything had to be left out

    std::filesystem::path file_;
    std::map<GameKey, PlayRecord> records_;
    bool changed_ = false;
    bool damaged_ = false;    // the file has lines that weren't understood: keep a copy of it
    bool unreadable_ = false; // the file is there but can't be read: don't replace it
};

// Counts the time a game is really played, and saves it as it goes.
class PlayTimer {
public:
    explicit PlayTimer(History& history) : history_(history) {}

    void start(const GameKey& game, std::int64_t now); // `now` is the wall clock
    // Call often. `playing` is false while the game is paused or behind the GUI. `nowNs` is a
    // monotonic clock.
    void tick(std::uint64_t nowNs, bool playing);
    void stop();

private:
    void store();
    void save();

    History& history_;
    std::optional<GameKey> game_;
    std::optional<std::uint64_t> lastNs_; // the last tick, if the game was being played then
    std::uint64_t pendingNs_ = 0;         // played, but not in the history yet
    bool failed_ = false;                 // a save failed, and the log says so
};

} // namespace retroz::library
