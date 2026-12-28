#include "library/History.h"

#include "library/Fields.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <format>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::library {
namespace {

constexpr std::string_view kFirstLine = "retroz-history 1";
constexpr std::uint64_t kSecond = 1'000'000'000;
constexpr std::uint64_t kSaveEvery = 60 * kSecond;

} // namespace

GameKey::GameKey(std::string_view consoleKey, const fs::path& file)
    : console(consoleKey), name(platform::pathToUtf8(systems::gameName(file))) {}

History::History(fs::path file) : file_(std::move(file)) {
    std::error_code ec;
    if (file_.empty() || (!fs::exists(file_, ec) && !ec)) return;
    const auto bytes = file::readAll(file_);
    if (!bytes) {
        unreadable_ = true;
        log::warn("Could not read {}: play history isn't kept", platform::pathToUtf8(file_));
        return;
    }
    damaged_ = !parse({reinterpret_cast<const char*>(bytes->data()), bytes->size()});
    if (damaged_)
        log::warn("{} is damaged: using the entries that are intact", platform::pathToUtf8(file_));
}

bool History::parse(std::string_view text) {
    bool complete = text.ends_with('\n');
    if (take(text, '\n') != kFirstLine) complete = false;
    while (!text.empty()) {
        auto line = take(text, '\n');
        PlayRecord record;
        const auto console = take(line, '\t');
        const auto favourite = take(line, '\t');
        const bool good = (favourite == "0" || favourite == "1") &&
                          number(take(line, '\t'), record.lastPlayed) &&
                          number(take(line, '\t'), record.seconds);
        const auto name = unescaped(line);
        if (!good || !name || name->empty()) {
            complete = false;
            continue;
        }
        record.favourite = favourite == "1";
        GameKey key(console, {});
        key.name = *name;
        records_[std::move(key)] = record;
    }
    return complete;
}

PlayRecord History::get(const GameKey& game) const {
    const auto it = records_.find(game);
    return it == records_.end() ? PlayRecord{} : it->second;
}

void History::setFavourite(const GameKey& game, bool favourite) {
    if (get(game).favourite == favourite) return;
    auto& record = records_[game];
    record.favourite = favourite;
    if (record == PlayRecord{}) records_.erase(game);
    changed_ = true;
}

void History::started(const GameKey& game, std::int64_t now) {
    auto& record = records_[game];
    record.lastPlayed = now;
    changed_ = true;
    if (game.console.empty()) return;
    GameKey unknown = game;
    unknown.console.clear();
    if (const auto it = records_.find(unknown); it != records_.end()) {
        record.favourite = record.favourite || it->second.favourite;
        record.seconds += it->second.seconds;
        records_.erase(it);
    }
}

void History::addPlayTime(const GameKey& game, std::uint64_t seconds) {
    if (seconds == 0) return;
    records_[game].seconds += seconds;
    changed_ = true;
}

std::string History::save() {
    if (!changed_ || file_.empty()) return {};
    if (unreadable_) return std::format("{} can't be read", platform::pathToUtf8(file_));
    if (damaged_) {
        fs::path copy = file_;
        copy += ".damaged";
        std::error_code ec;
        fs::copy_file(file_, copy, fs::copy_options::overwrite_existing, ec);
        if (ec) return std::format("Could not keep a copy of the damaged file: {}", ec.message());
        damaged_ = false;
    }
    std::string text(kFirstLine);
    text += '\n';
    for (const auto& [key, record] : records_) {
        text += std::format("{}\t{}\t{}\t{}\t{}\n", key.console, record.favourite ? 1 : 0,
                            record.lastPlayed, record.seconds, escaped(key.name));
    }
    auto error =
        file::writeAtomic(file_, {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
    if (error.empty()) changed_ = false;
    return error;
}

void PlayTimer::start(const GameKey& game, std::int64_t now) {
    stop();
    game_ = game;
    history_.started(game, now);
    save();
}

void PlayTimer::tick(std::uint64_t nowNs, bool playing) {
    if (!game_) return;
    // A gap means that nothing ran: the window was minimized, or the computer was asleep.
    if (playing && lastNs_ && nowNs > *lastNs_) pendingNs_ += std::min(nowNs - *lastNs_, kSecond);
    const bool paused = lastNs_ && !playing;
    lastNs_ = playing ? std::optional(nowNs) : std::nullopt;
    if (paused || pendingNs_ >= kSaveEvery) store();
}

void PlayTimer::stop() {
    if (game_) store();
    game_.reset();
    lastNs_.reset();
    pendingNs_ = 0;
}

void PlayTimer::store() {
    history_.addPlayTime(*game_, pendingNs_ / kSecond);
    pendingNs_ %= kSecond;
    save();
}

void PlayTimer::save() {
    const auto error = history_.save();
    if (!error.empty() && !failed_) log::warn("Could not save the play history: {}", error);
    failed_ = !error.empty();
}

} // namespace retroz::library
