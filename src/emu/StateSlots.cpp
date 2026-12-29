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
    current_ = 0;
    if (!startAtLatest) return;
    auto newestTime = fs::file_time_type::min();
    for (int slot = 0; slot < kStateSlots; ++slot) {
        std::error_code ec;
        const auto time = fs::last_write_time(path(slot), ec);
        if (!ec && time > newestTime) {
            newestTime = time;
            current_ = slot;
        }
    }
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
    std::string error;
    auto state = bytes ? decodeState(*bytes, error) : std::nullopt;
    return state ? std::move(state->info.thumbnail) : video::Frame{};
}

std::string StateSlots::save(Session& session, int slot, const video::Frame& picture,
                             std::int64_t now) const {
    if (!attached() || !session.loaded()) return "UNABLE TO SAVE.";
    if (!session.supportsStates()) return "STATES NOT SUPPORTED BY CORE.";
    const auto started = std::chrono::steady_clock::now();
    std::vector<std::uint8_t> payload;
    if (auto err = session.serializeState(payload); !err.empty()) {
        log::error("Could not save state {}: {}", slot, err);
        return "UNABLE TO SAVE.";
    }
    StateInfo info;
    if (const auto* core = session.coreInfo()) {
        info.coreName = core->name;
        info.coreVersion = core->version;
    }
    info.timestamp = now;
    info.thumbnail = captureThumbnail(picture);
    const auto bytes = encodeState(info, payload);
    if (auto err = file::writeAtomic(path(slot), bytes); !err.empty()) {
        log::error("Could not save state {}: {}", platform::pathToUtf8(path(slot)), err);
        return "UNABLE TO SAVE.";
    }
    log::info("Saved state {} ({} KB, {} ms)", platform::pathToUtf8(path(slot)),
              bytes.size() / 1024,
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - started)
                  .count());
    return stateMessage("STATE ", slot, " SAVED.");
}

std::string StateSlots::load(Session& session, int slot, bool keepSram, bool& loaded) const {
    loaded = false;
    if (!attached() || !session.loaded()) return stateMessage("UNABLE TO LOAD STATE ", slot, ".");
    if (!session.supportsStates()) return "STATES NOT SUPPORTED BY CORE.";
    const auto started = std::chrono::steady_clock::now();
    const auto bytes = exists(slot) ? file::readAll(path(slot)) : std::nullopt;
    if (!bytes) return stateMessage("UNABLE TO LOAD STATE ", slot, ".");
    std::string error;
    const auto state = decodeState(*bytes, error);
    if (!state) {
        log::error("Could not load state {}: {}", platform::pathToUtf8(path(slot)), error);
        return stateMessage("STATE ", slot, " TOO OLD.");
    }
    if (const auto* core = session.coreInfo();
        core && (state->info.coreName != core->name || state->info.coreVersion != core->version)) {
        // Dolphin's states only fit the build that made them, and it finds out halfway through
        // loading one, when the running game is already lost.
        if (core->name == "dolphin-emu") {
            log::error("State {} was saved by {} {}, and this is {}: it can only be loaded with "
                       "the version that saved it",
                       slot, state->info.coreName, state->info.coreVersion, core->version);
            return stateMessage("STATE ", slot, otherDolphin(state->info, core->version));
        }
        log::warn("State {} was saved by {} {}; trying it with {} {}", slot, state->info.coreName,
                  state->info.coreVersion, core->name, core->version);
    }
    if (auto err = session.unserializeState(state->payload, keepSram); !err.empty()) {
        log::error("Could not load state {}: {}", platform::pathToUtf8(path(slot)), err);
        return stateMessage("UNABLE TO LOAD STATE ", slot, ".");
    }
    loaded = true;
    log::info("Loaded state {} ({} ms)", platform::pathToUtf8(path(slot)),
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - started)
                  .count());
    return stateMessage("STATE ", slot, " LOADED.");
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
