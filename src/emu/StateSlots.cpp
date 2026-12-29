#include "emu/StateSlots.h"

#include "emu/Session.h"
#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::emu {

std::string stateMessage(std::string_view prefix, int slot, std::string_view suffix) {
    const std::string number = slot == kAutoState ? "AUTO" : std::to_string(slot);
    return std::format("{}{}{}", prefix, number, suffix);
}

namespace {

// " IS FROM DOLPHIN 2609.0.12.", with the rest of the version where that isn't the difference.
std::string otherDolphin(const StateInfo& state, std::string_view running) {
    if (state.coreName != "dolphin-emu") return " IS FROM ANOTHER CORE.";
    std::string version = state.coreVersion;
    const auto number = [](std::string_view v) { return v.substr(0, v.find('+')); };
    if (number(version) != number(running)) version = std::string(number(version));
    std::ranges::transform(version, version.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return std::format(" IS FROM DOLPHIN {}.", version);
}

} // namespace

void StateSlots::attach(fs::path dir, fs::path rom, bool startAtLatest) {
    dir_ = std::move(dir);
    rom_ = std::move(rom);
    current_ = startAtLatest ? std::max(0, latest()) : 0;
}

int StateSlots::latest(const std::atomic<bool>* cancelled) const {
    int latestSlot = -1;
    auto newestTime = fs::file_time_type::min();
    for (int slot = 0; slot < kStateSlots; ++slot) {
        if (cancelled && *cancelled) return -1;
        std::error_code ec;
        const auto time = fs::last_write_time(path(slot), ec);
        if (!ec && time > newestTime) {
            newestTime = time;
            latestSlot = slot;
        }
    }
    return latestSlot;
}

void StateSlots::detach() {
    dir_.clear();
    rom_.clear();
    current_ = 0;
}

void StateSlots::select(int slot) { current_ = ((slot % kStateSlots) + kStateSlots) % kStateSlots; }

fs::path StateSlots::path(int slot) const { return statePath(dir_, rom_, slot); }

bool StateSlots::exists(int slot) const {
    std::error_code ec;
    return attached() && fs::is_regular_file(path(slot), ec);
}

int StateSlots::newestOnLevel(int slot) const {
    const int first = slot / 10 * 10;
    int newest = -1;
    fs::file_time_type newestTime{};
    for (int s = first; s < first + 10; ++s) {
        std::error_code ec;
        const auto time = fs::last_write_time(path(s), ec);
        if (!ec && (newest < 0 || time > newestTime)) {
            newestTime = time;
            newest = s;
        }
    }
    return newest;
}

video::Frame StateSlots::thumbnail(int slot) const {
    if (!exists(slot)) return {};
    const auto bytes = file::readAll(path(slot));
    return bytes ? stateThumbnail(*bytes) : video::Frame{};
}

StateSlots::Preview StateSlots::preview(int slot, const std::atomic<bool>& cancelled) const {
    Preview result;
    const int first = slot / 10 * 10;
    auto newestTime = fs::file_time_type::min();
    for (int index = 0; index < 10 && !cancelled; ++index) {
        const int candidate = first + index;
        if (!exists(candidate) || cancelled) continue;
        result.exists[static_cast<std::size_t>(index)] = true;
        std::error_code ec;
        const auto time = fs::last_write_time(path(candidate), ec);
        if (!ec && (result.newest < 0 || time > newestTime)) {
            newestTime = time;
            result.newest = index;
        }
    }
    if (!cancelled && result.exists[static_cast<std::size_t>(slot - first)]) {
        if (auto bytes = file::readAll(path(slot)); bytes && !cancelled)
            result.thumbnail = stateThumbnail(*bytes);
    }
    return result;
}

std::optional<StateSlots::Snapshot> StateSlots::capture(Session& session, int slot,
                                                        const video::Frame& picture,
                                                        std::int64_t now,
                                                        std::string& message) const {
    if (!attached() || !session.loaded()) {
        message = "UNABLE TO SAVE.";
        return std::nullopt;
    }
    if (!session.supportsStates()) {
        message = "STATES NOT SUPPORTED BY CORE.";
        return std::nullopt;
    }
    Snapshot snapshot{path(slot), {}};
    if (auto err = session.serializeState(snapshot.data.payload); !err.empty()) {
        log::error("Could not save state {}: {}", slot, err);
        message = "UNABLE TO SAVE.";
        return std::nullopt;
    }
    auto& info = snapshot.data.info;
    if (const auto* core = session.coreInfo()) {
        info.coreName = core->name;
        info.coreVersion = core->version;
    }
    info.timestamp = now;
    info.thumbnail = captureThumbnail(picture);
    return snapshot;
}

bool StateSlots::write(const Snapshot& snapshot) {
    const auto started = std::chrono::steady_clock::now();
    const auto bytes = encodeState(snapshot.data.info, snapshot.data.payload);
    if (auto err = file::writeAtomic(snapshot.file, bytes); !err.empty()) {
        log::error("Could not save state {}: {}", platform::pathToUtf8(snapshot.file), err);
        return false;
    }
    log::info("Saved state {} ({} KB, {} ms)", platform::pathToUtf8(snapshot.file),
              bytes.size() / 1024,
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - started)
                  .count());
    return true;
}

StateSlots::ReadResult StateSlots::read(fs::path file, int slot) {
    ReadResult result{std::move(file), slot, {}, {}};
    std::error_code ec;
    const auto bytes =
        fs::is_regular_file(result.file, ec) ? file::readAll(result.file) : std::nullopt;
    if (!bytes) {
        result.message = stateMessage("UNABLE TO LOAD STATE ", slot, ".");
        return result;
    }
    std::string error;
    result.data = decodeState(*bytes, error);
    if (!result.data) {
        log::error("Could not load state {}: {}", platform::pathToUtf8(result.file), error);
        result.message = stateMessage("STATE ", slot, " TOO OLD.");
    }
    return result;
}

std::string StateSlots::restore(Session& session, const ReadResult& result, bool keepSram,
                                bool& loaded) {
    loaded = false;
    if (!result.data) return result.message;
    const auto started = std::chrono::steady_clock::now();
    const auto& state = *result.data;
    const auto slot = result.slot;
    const auto file = platform::pathToUtf8(result.file);
    const auto* core = session.coreInfo();
    // Dolphin's states only fit the build that made them, and it finds out halfway through
    // loading one, when the running game is already lost.
    if (core && core->name == "dolphin-emu" &&
        (state.info.coreName != core->name || state.info.coreVersion != core->version)) {
        log::error("State {} was saved by {} {}, and this is {}: it can only be loaded with "
                   "the version that saved it",
                   file, state.info.coreName, state.info.coreVersion, core->version);
        return stateMessage("STATE ", slot, otherDolphin(state.info, core->version));
    }
    if (core && !state.info.coreName.empty() && state.info.coreName != core->name) {
        log::warn("State {} requires {}, but this game is running on {}", file, state.info.coreName,
                  core->name);
        return stateMessage("STATE ", slot, " NEEDS A DIFFERENT CORE.");
    }
    const bool differentVersion =
        core && !state.info.coreVersion.empty() && state.info.coreVersion != core->version;
    if (differentVersion) {
        log::warn("State {} was saved by {} {}; trying it with {}", file, core->name,
                  state.info.coreVersion, core->version);
    }
    if (auto err = session.unserializeState(state.payload, keepSram); !err.empty()) {
        log::error("Could not load state {}: {}", file, err);
        if (differentVersion) return stateMessage("STATE ", slot, " NEEDS ANOTHER CORE VERSION.");
        return stateMessage("UNABLE TO LOAD STATE ", slot, ".");
    }
    loaded = true;
    log::info("Loaded state {} ({} ms)", file,
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - started)
                  .count());
    return stateMessage("STATE ", slot, " LOADED.");
}

std::string StateSlots::save(Session& session, int slot, const video::Frame& picture,
                             std::int64_t now) const {
    std::string message;
    const auto snapshot = capture(session, slot, picture, now, message);
    if (!snapshot) return message;
    return write(*snapshot) ? stateMessage("STATE ", slot, " SAVED.") : "UNABLE TO SAVE.";
}

std::string StateSlots::load(Session& session, int slot, bool keepSram, bool& loaded) const {
    loaded = false;
    if (!attached() || !session.loaded()) return stateMessage("UNABLE TO LOAD STATE ", slot, ".");
    if (!session.supportsStates()) return "STATES NOT SUPPORTED BY CORE.";
    return restore(session, read(path(slot), slot), keepSram, loaded);
}

std::string StateSlots::saveCurrent(Session& session, const video::Frame& picture, std::int64_t now,
                                    bool autoIncrement) {
    const int previous = current_;
    if (autoIncrement) select(current_ + 1);
    auto message = save(session, current_, picture, now);
    if (message.ends_with(" SAVED.")) return message;
    current_ = previous;
    return message;
}

std::string StateSlots::loadCurrent(Session& session, bool keepSram, bool& loaded) const {
    return load(session, current_, keepSram, loaded);
}

} // namespace retroz::emu
