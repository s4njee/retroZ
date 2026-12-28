#include "library/Scraper.h"

#include "platform/Platform.h"
#include "platform/Program.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <format>
#include <optional>
#include <sstream>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace retroz::library {
namespace {

// Few enough that results come in every couple of minutes, and as many as an account may ask for
// at the same time.
constexpr std::size_t kAtOnce = 6;
// A slow request is tried again with ever longer waits, so "stop" can take a while.
constexpr auto kStopTime = 90s;

// The pictures as they come, instead of Skyscraper's collage of three.
constexpr std::string_view kArtwork = R"(<?xml version="1.0" encoding="UTF-8"?>
<!-- Written by retroZ. -->
<artwork>
  <output type="screenshot" resource="screenshot"/>
  <output type="cover" resource="cover"/>
  <output type="marquee" resource="wheel"/>
</artwork>
)";

std::string write(const fs::path& file, std::string_view text) {
    return file::writeAtomic(file,
                             {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
}

std::string readText(const fs::path& file) {
    const auto bytes = file::readAll(file);
    return bytes ? std::string(bytes->begin(), bytes->end()) : std::string();
}

// Games in different folders can have the same file name, so each folder's media are apart.
std::string folderCode(const fs::path& folder) {
    std::uint64_t hash = 14695981039346656037u; // FNV-1a
    for (const char c : platform::pathToUtf8(folder)) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211u;
    }
    return std::format("{:016x}", hash);
}

// The next games that can be looked up together.
std::span<const ScrapeGame> nextFew(std::span<const ScrapeGame> games) {
    std::size_t count = 1;
    while (count < std::min(games.size(), kAtOnce) && games[count].console == games[0].console &&
           games[count].path.parent_path() == games[0].path.parent_path()) {
        ++count;
    }
    return games.first(std::min(count, games.size()));
}

// "#12/40": the 12, and what follows the 40.
std::optional<std::pair<std::size_t, std::string_view>> counted(std::string_view text) {
    if (!text.starts_with('#')) return std::nullopt;
    const char* const end = text.data() + text.size();
    std::size_t at = 0, of = 0;
    const auto first = std::from_chars(text.data() + 1, end, at);
    if (first.ec != std::errc{} || first.ptr == end || *first.ptr != '/') return std::nullopt;
    const auto second = std::from_chars(first.ptr + 1, end, of);
    if (second.ec != std::errc{}) return std::nullopt;
    return std::pair{at, text.substr(static_cast<std::size_t>(second.ptr - text.data()))};
}

} // namespace

std::string_view skyscraperPlatform(std::string_view console) {
    constexpr std::array<std::pair<std::string_view, std::string_view>, 8> kOther{
        {{"gamecube", "gc"},
         {"genesis", "megadrive"},
         {"sms", "mastersystem"},
         {"gg", "gamegear"},
         {"32x", "sega32x"},
         {"pce", "pcengine"},
         {"pcecd", "pcenginecd"},
         {"lynx", "atarilynx"}}};
    const auto it = std::ranges::find(kOther, console, [](const auto& p) { return p.first; });
    return it == kOther.end() ? console : it->second;
}

std::vector<std::string> skyscraperCommand(const ScrapeOrder& order,
                                           std::span<const ScrapeGame> games, bool lookUp) {
    const auto text = [](const fs::path& path) { return platform::pathToUtf8(path); };
    const auto& console = games.front().console;
    const fs::path folder = games.front().path.parent_path();
    std::string flags = "unattend,nohints,nosubdirs";
    if (order.videos) flags += ",videos";
    if (lookUp) {
        flags += ",nomarquees,notextures"; // retroZ doesn't show them
        if (!order.pictures) flags += ",nocovers,noscreenshots,nowheels";
    } else if (platform::currentOs() != platform::Os::Windows) {
        flags += ",symlink"; // a video is in the cache already
    }
    std::vector<std::string> out{text(order.program),
                                 "-p",
                                 std::string(skyscraperPlatform(console)),
                                 "-f",
                                 "emulationstation",
                                 "-i",
                                 text(folder),
                                 "-d",
                                 text(order.folder / "cache" / console),
                                 "-g",
                                 text(order.folder / "run"),
                                 "-o",
                                 text(order.folder / "media" / console / folderCode(folder)),
                                 "-a",
                                 text(order.folder / "artwork.xml"),
                                 "--flags",
                                 flags};
    if (lookUp) out.insert(out.end(), {"-s", "screenscraper"});
    std::string extensions; // Skyscraper doesn't know them all
    for (const auto& system : systems::all()) {
        if (system.key != console) continue;
        for (const auto extension : system.extensions) {
            extensions += std::format("{}*.{}", extensions.empty() ? "" : " ", extension);
        }
    }
    if (!extensions.empty()) out.insert(out.end(), {"--addext", extensions});
    // As arguments: a list in a file loses double spaces in names.
    for (const auto& game : games) out.push_back(text(game.path));
    return out;
}

// --- What it prints ------------------------------------------------------------------------------

void SkyscraperOutput::take(std::string_view bytes) {
    rest_ += bytes;
    std::size_t start = 0;
    for (std::size_t end = 0; (end = rest_.find_first_of("\r\n", start)) != std::string::npos;
         start = end + 1) {
        // Without the colors: ESC [ 1 ; 32 m
        std::string plain;
        for (std::size_t i = start; i < end; ++i) {
            if (rest_[i] != '\x1B') {
                plain += rest_[i];
                continue;
            }
            while (i + 1 < end && !(rest_[i] >= 'A' && rest_[i] <= 'Z') &&
                   !(rest_[i] >= 'a' && rest_[i] <= 'z')) {
                ++i;
            }
        }
        line(plain);
    }
    rest_.erase(0, start);
    if (rest_.size() > 65536) rest_.clear(); // that isn't text
}

void SkyscraperOutput::line(std::string_view text) {
    while (text.starts_with(' ')) text.remove_prefix(1);
    while (text.ends_with(' ')) text.remove_suffix(1);
    if (text.empty()) return;
    lastLine = text;
    // "#3/6, (2/1)" ends a game: two found, one not.
    if (const auto count = counted(text)) {
        const auto [at, after] = *count;
        if (!after.starts_with(", (")) return;
        std::size_t now = 0;
        std::from_chars(after.data() + 3, after.data() + after.size(), now);
        // It was let in after all.
        if (now > found && trouble == ScrapeEnd::NeedsAccount) trouble = ScrapeEnd::Done;
        done = at;
        found = now;
        return;
    }
    const auto says = [&](std::string_view part) {
        return text.find(part) != std::string_view::npos;
    };
    if (says("Game '")) return; // a name can say anything
    if (says("daily ScreenScraper request limit"))
        trouble = ScrapeEnd::DailyLimit;
    else if (says("ScreenScraper login error"))
        trouble = ScrapeEnd::WrongAccount;
    else if (says("handle requests from unregistered"))
        trouble = ScrapeEnd::NeedsAccount;
    else if (says("ScreenScraper API is currently closed"))
        trouble = ScrapeEnd::ServiceDown;
    else if (says("been blacklisted at ScreenScraper"))
        trouble = ScrapeEnd::Blocked;
    else if (says("very little disk space left"))
        trouble = ScrapeEnd::DiskFull;
    else if (says("returned invalid / empty Json") || says("Retrying request with timeout"))
        ++noAnswers;
    if (says("the anonymous limit in the ScreenScraper")) anonymous = true;
    if (const auto end = text.find("/config.ini'"); end != std::string_view::npos) {
        const auto start = text.rfind('\'', end);
        if (start != std::string_view::npos) {
            settingsFile = text.substr(start + 1, end + 10 - start);
        }
    }
}

// --- Its lists -----------------------------------------------------------------------------------

void mergeGames(std::vector<ListedGame>& games, std::vector<ListedGame> written,
                const fs::path& gamesFolder, const fs::path& listFolder) {
    std::unordered_map<std::string, std::size_t> known;
    for (std::size_t i = 0; i < games.size(); ++i) known.emplace(games[i].path, i);
    const auto whole = [&](const std::string& path) {
        return (gamesFolder / platform::pathFromUtf8(path)).lexically_normal();
    };
    for (auto& game : written) {
        if (game.folder) continue;
        game.path = platform::pathToUtf8(whole(game.path));
        for (auto* media : {&game.video, &game.screenshot, &game.cover, &game.logo}) {
            if (media->empty()) continue;
            const auto file = whole(*media);
            const auto relative = file.lexically_relative(listFolder);
            *media = platform::pathToUtf8(relative.empty() ? file : relative);
        }
        const auto [it, isNew] = known.emplace(game.path, games.size());
        if (isNew) {
            games.push_back(std::move(game));
            continue;
        }
        auto& old = games[it->second];
        if (!game.details.name.empty()) old.details = std::move(game.details);
        for (const auto media :
             {&ListedGame::video, &ListedGame::screenshot, &ListedGame::cover, &ListedGame::logo}) {
            if (!(game.*media).empty()) old.*media = std::move(game.*media);
        }
    }
}

// --- What to tell the player ---------------------------------------------------------------------

ScrapeReport describe(const ScrapeProgress& ended) {
    const std::string found = std::format("{} of {} {} found", ended.found, ended.total,
                                          ended.total == 1 ? "game" : "games");
    const std::string account = std::format(
        "in Skyscraper’s own settings, {}, under [screenscraper]: userCreds=\"NAME:PASSWORD\". "
        "Remove the ; in front of both lines if there is one. retroZ never needs to know them.",
        ended.settingsFile.empty() ? "the file config.ini in its folder .skyscraper"
                                   : ended.settingsFile);
    constexpr std::string_view kGoOn =
        " What was found is kept, and starting again goes on from there.";
    switch (ended.end) {
    case ScrapeEnd::Done: return {found + ".", {}, {}};
    case ScrapeEnd::Stopped: return {"Stopped. " + found + ".", {}, {}};
    case ScrapeEnd::DailyLimit:
        if (ended.anonymous) {
            return {"Today’s limit is reached. " + found + ".", "ScreenScraper wants an account",
                    std::format("Without one it answers few requests a day, or none, and today’s "
                                "are used up. Make a free account at screenscraper.fr and write "
                                "its name and password {}{}",
                                account, kGoOn)};
        }
        return {"Today’s limit is reached. " + found + ".", "That was all for today",
                std::format("ScreenScraper, which Skyscraper asks, answers only so many requests a "
                            "day, and today’s are used up. Go on tomorrow.{}",
                            kGoOn)};
    case ScrapeEnd::NeedsAccount:
        return {"ScreenScraper wants an account. " + found + ".", "ScreenScraper wants an account",
                std::format("It is too busy now for people without one. Make a free account at "
                            "screenscraper.fr and write its name and password {}{}",
                            account, kGoOn)};
    case ScrapeEnd::WrongAccount:
        return {"ScreenScraper refused your account. " + found + ".",
                "ScreenScraper refused your account",
                std::format("Check the name and password {}", account)};
    case ScrapeEnd::ServiceDown:
        return {"ScreenScraper doesn’t answer. " + found + ".", "ScreenScraper doesn’t answer",
                std::format("Check that this computer is online, or try again later: the service "
                            "may be down.{}",
                            kGoOn)};
    case ScrapeEnd::Blocked:
        return {"ScreenScraper refuses this Skyscraper. " + found + ".",
                "ScreenScraper refuses this Skyscraper",
                "It no longer lets this version in. A newer Skyscraper may work."};
    case ScrapeEnd::DiskFull:
        return {"The disk is almost full. " + found + ".", "The disk is almost full",
                std::format("Skyscraper stops when less than 200 MB are left. Make room first.{}",
                            kGoOn)};
    case ScrapeEnd::Failed: break;
    }
    return {"Skyscraper failed. " + found + ".", "Skyscraper failed",
            ended.problem.empty() ? "It ended without saying why."
                                  : std::format("It said: {}", ended.problem)};
}

// --- Running it ----------------------------------------------------------------------------------

Scraper::~Scraper() {
    {
        const std::lock_guard lock(mutex_);
        quit_ = stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Scraper::start(ScrapeOrder order) {
    {
        const std::lock_guard lock(mutex_);
        if (progress_.running) return;
        progress_ = {};
        progress_.running = true;
        progress_.total = order.games.size();
        if (!order.games.empty()) {
            progress_.console = order.games.front().console;
            progress_.title = order.games.front().title;
        }
        stop_ = false;
    }
    if (thread_.joinable()) thread_.join();
    thread_ = std::thread([this, order = std::move(order)] { work(order); });
}

void Scraper::stop() {
    {
        const std::lock_guard lock(mutex_);
        if (!progress_.running) return;
        stop_ = progress_.stopping = true;
    }
    wake_.notify_all();
}

void Scraper::hold(bool on) {
    {
        const std::lock_guard lock(mutex_);
        if (hold_ == on) return;
        hold_ = on;
    }
    wake_.notify_all();
}

ScrapeProgress Scraper::progress() const {
    const std::lock_guard lock(mutex_);
    return progress_;
}

bool Scraper::takeResults() {
    const std::lock_guard lock(mutex_);
    return std::exchange(results_, false);
}

void Scraper::work(const ScrapeOrder& order) {
    const auto finish = [&](ScrapeEnd end, std::string problem = {}) {
        log::info("Skyscraper: ended after {} games{}{}", progress().done,
                  problem.empty() ? "" : ": ", problem);
        const std::lock_guard lock(mutex_);
        progress_.running = progress_.stopping = false;
        progress_.end = end;
        progress_.problem = std::move(problem);
    };
    log::info("Skyscraper: {} looks up {} games", platform::pathToUtf8(order.program),
              order.games.size());

    std::error_code ec;
    fs::create_directories(order.folder / "run", ec);
    if (const auto error = write(order.folder / "artwork.xml", kArtwork); !error.empty()) {
        finish(ScrapeEnd::Failed, error);
        return;
    }

    // Games that were never looked up come first: the others may have nothing to find.
    const fs::path askedFile = order.folder / "asked.txt";
    std::unordered_set<std::string> asked;
    std::istringstream lines(readText(askedFile));
    for (std::string line; std::getline(lines, line);) asked.insert(line);
    auto games = order.games;
    std::ranges::stable_partition(games, [&](const ScrapeGame& game) {
        return !asked.contains(platform::pathToUtf8(game.path));
    });

    // Runs Skyscraper to its end. nullopt if it can't be started, with the reason in `error`.
    const auto run = [&](std::span<const ScrapeGame> few, bool lookUp, SkyscraperOutput& output,
                         std::string& error) -> std::optional<int> {
        platform::Program program;
        error = program.start(skyscraperCommand(order, few, lookUp));
        if (!error.empty()) return std::nullopt;
        const std::size_t before = progress().done, foundBefore = progress().found;
        std::optional<int> code;
        std::optional<std::chrono::steady_clock::time_point> told;
        while (!code) {
            code = program.pollExit(); // first, so that nothing it printed is missed
            for (auto text = program.read(code ? 0ms : 100ms); !text.empty();
                 text = program.read(0ms)) {
                output.take(text);
            }
            bool stop = false, quit = false;
            {
                const std::lock_guard lock(mutex_);
                stop = stop_;
                quit = quit_;
                if (lookUp) {
                    progress_.done = before + std::min(output.done, few.size());
                    progress_.found = foundBefore + output.found;
                    const auto& game = few[std::min(output.done, few.size() - 1)];
                    progress_.console = game.console;
                    progress_.title = game.title;
                }
            }
            // Writing the pictures takes a moment, and is worth waiting for.
            const bool enough = (lookUp && (stop || output.trouble == ScrapeEnd::WrongAccount));
            const auto now = std::chrono::steady_clock::now();
            if ((enough || quit) && !told) {
                program.interrupt();
                told = now;
            }
            if (quit) return code.value_or(0);
            if (told && now - *told > kStopTime) program.kill();
        }
        output.take("\n");
        return code;
    };

    int failures = 0;
    std::span<const ScrapeGame> left = games;
    while (!left.empty()) {
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stop_ || !hold_; });
            if (stop_) break;
        }
        const auto together = nextFew(left);
        left = left.subspan(together.size());
        // The list may be old: a game that is gone would end Skyscraper's run, and one that went
        // to the cloud would be downloaded.
        std::vector<ScrapeGame> few;
        for (const auto& game : together) {
            const auto info = platform::fileInfo(game.path);
            if (info && !info->directory && info->local) few.push_back(game);
        }
        const std::size_t after = progress().done + together.size();
        const auto count = [&] {
            const std::lock_guard lock(mutex_);
            progress_.done = after;
        };
        if (few.empty()) {
            count();
            continue;
        }

        SkyscraperOutput output;
        std::string error;
        const auto code = run(few, true, output, error);
        if (!code) {
            finish(ScrapeEnd::Failed, error);
            return;
        }
        {
            const std::lock_guard lock(mutex_);
            if (quit_) return;
            progress_.anonymous = output.anonymous;
            if (!output.settingsFile.empty()) progress_.settingsFile = output.settingsFile;
        }
        if (output.found > 0) {
            const auto& console = few.front().console;
            const fs::path written = order.folder / "run/gamelist.xml";
            const fs::path list = order.folder / "lists" / console / "gamelist.xml";
            fs::remove(written, ec); // what is left from the last few isn't theirs
            SkyscraperOutput writing;
            const auto done = run(few, false, writing, error);
            {
                const std::lock_guard lock(mutex_);
                if (quit_) return;
            }
            auto made = parseGameList(readText(written));
            if (!done || made.games.empty()) {
                finish(ScrapeEnd::Failed, done ? writing.lastLine : error);
                return;
            }
            auto all = parseGameList(readText(list)).games;
            mergeGames(all, std::move(made.games), few.front().path.parent_path(),
                       list.parent_path());
            error = write(list, writeGameList(all));
            if (!error.empty()) {
                finish(ScrapeEnd::Failed, error);
                return;
            }
            const std::lock_guard lock(mutex_);
            results_ = true;
        }
        // The games it got to, as far as that is known: several can be looked up at once.
        std::string looked;
        for (std::size_t i = 0; i < std::min(output.done, few.size()); ++i) {
            const auto path = platform::pathToUtf8(few[i].path);
            if (asked.insert(path).second) looked += path + "\n";
        }
        if (!looked.empty()) {
            const auto text = readText(askedFile) + looked;
            if (error = write(askedFile, text); !error.empty()) log::warn("{}", error);
        }

        auto trouble = output.trouble;
        if (trouble == ScrapeEnd::Done && output.found == 0 && output.done > 0 &&
            output.noAnswers >= output.done) {
            trouble = ScrapeEnd::ServiceDown;
        }
        if (trouble != ScrapeEnd::Done) {
            finish(trouble);
            return;
        }
        {
            const std::lock_guard lock(mutex_);
            if (stop_) break;
        }
        // One game can trip it; if the next ones do too, it is something else.
        failures = output.done == 0 ? failures + 1 : 0;
        if (failures == 2 || (failures == 1 && left.empty())) {
            finish(ScrapeEnd::Failed, output.lastLine);
            return;
        }
        count();
    }
    const std::lock_guard lock(mutex_);
    const bool stopped = stop_;
    progress_.running = progress_.stopping = false;
    progress_.end = stopped ? ScrapeEnd::Stopped : ScrapeEnd::Done;
    log::info("Skyscraper: {} of {} games found{}", progress_.found, progress_.total,
              stopped ? ", stopped" : "");
}

} // namespace retroz::library
