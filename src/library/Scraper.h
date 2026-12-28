// Gets pictures and videos by running the player's own copy of Skyscraper, a separate program that
// looks games up at ScreenScraper (docs/library-plan.md, section 4).
//
// It runs again and again for a few games at a time: once to look them up, which fills
// Skyscraper's cache, and once to turn that into pictures and a gamelist.xml. That list is added
// to retroZ's own, so results show while the rest is still being looked up. All of it is in one
// folder of retroZ's:
//   lists/<console>/gamelist.xml   what findMedia() reads
//   media/<console>/...            the pictures, and links to the videos in the cache
//   cache/<console>/               Skyscraper's
//   asked.txt                      the games looked up so far, found or not
// Nothing is written beside the games. The ScreenScraper account stays in Skyscraper's own
// settings; retroZ neither asks for it nor reads it.
#pragma once

#include "library/GameList.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace retroz::library {

struct ScrapeGame {
    std::string console; // as Game::console
    std::filesystem::path path;
    std::string title; // for the player
};

struct ScrapeOrder {
    std::filesystem::path program; // platform::findSkyscraper()
    std::filesystem::path folder;  // retroZ's, see above
    std::vector<ScrapeGame> games; // files that are on this computer
    bool pictures = true;
    bool videos = true;
};

enum class ScrapeEnd : std::uint8_t {
    Done,         // every game was looked up
    Stopped,      // by the player
    DailyLimit,   // ScreenScraper answers so many requests a day
    NeedsAccount, // it is too busy for people without one
    WrongAccount, // the name or password in Skyscraper's settings
    ServiceDown,
    Blocked, // ScreenScraper refuses this version of Skyscraper
    DiskFull,
    Failed, // see ScrapeProgress::problem
};

struct ScrapeProgress {
    bool running = false;
    bool stopping = false; // it finishes the game it is at
    std::size_t done = 0;
    std::size_t found = 0;
    std::size_t total = 0;
    std::string console; // of the game being looked up
    std::string title;
    ScrapeEnd end = ScrapeEnd::Done; // once it isn't running
    std::string problem;             // for Failed: what Skyscraper said
    std::string settingsFile;        // for the accounts: Skyscraper's, if it named it
    bool anonymous = false;          // it has no account in its settings

    bool operator==(const ScrapeProgress&) const = default;
};

// How a run ended, in words for the player: a line, and for what needs doing something about, a
// title and an explanation.
struct ScrapeReport {
    std::string line;
    std::string title, message; // empty if the line says it all
};
ScrapeReport describe(const ScrapeProgress& ended);

class Scraper {
public:
    Scraper() = default;
    // Tells Skyscraper to stop and doesn't wait for it.
    ~Scraper();
    Scraper(const Scraper&) = delete;
    Scraper& operator=(const Scraper&) = delete;

    void start(ScrapeOrder order); // does nothing while it runs
    // Keeps what was found so far.
    void stop();
    // While a game is played, the next few games wait.
    void hold(bool on);

    ScrapeProgress progress() const;
    // Whether there are new results since the last call.
    bool takeResults();

private:
    void work(const ScrapeOrder& order);

    std::thread thread_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    ScrapeProgress progress_;
    bool results_ = false;
    bool stop_ = false, quit_ = false, hold_ = false;
};

// --- The parts, for tests ---

// Skyscraper's name for a console.
std::string_view skyscraperPlatform(std::string_view console);

// The command for a few games of one console that are in the same folder: to look them up, or to
// write their pictures and list.
std::vector<std::string> skyscraperCommand(const ScrapeOrder& order,
                                           std::span<const ScrapeGame> games, bool lookUp);

// Understands what Skyscraper prints.
class SkyscraperOutput {
public:
    void take(std::string_view bytes);

    std::size_t done = 0; // games in this run
    std::size_t found = 0;
    std::size_t noAnswers = 0; // requests ScreenScraper didn't answer properly
    ScrapeEnd trouble = ScrapeEnd::Done;
    std::string settingsFile;
    bool anonymous = false;
    std::string lastLine;

private:
    void line(std::string_view text);
    std::string rest_; // of a line that isn't complete
};

// Puts the games of a list Skyscraper wrote into retroZ's: a known game's entry gets what is new.
// Paths of media become relative to `listFolder`; `written` is relative to `gamesFolder`.
void mergeGames(std::vector<ListedGame>& games, std::vector<ListedGame> written,
                const std::filesystem::path& gamesFolder, const std::filesystem::path& listFolder);

} // namespace retroz::library
