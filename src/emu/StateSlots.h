// The savestate slots of one game, as ZSNES 1.51 handled them (zstate.c statesaver,
// stateloader, zst_init, zst_determine_newest).
#pragma once

#include "emu/SaveState.h"
#include "video/Frame.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace retroz::emu {

class Session;

class StateSlots {
public:
    // A game was loaded: its states live in `dir`, named after `rom`. With `startAtLatest`
    // (SAVE OPTIONS > START AT LATEST SAVE, ZSNES's LatestSave) the newest state of all 100
    // slots becomes current; otherwise slot 0.
    void attach(std::filesystem::path dir, std::filesystem::path rom, bool startAtLatest);
    void detach();
    bool attached() const { return !rom_.empty(); }

    int current() const { return current_; }
    void select(int slot);

    std::filesystem::path path(int slot) const;
    int latest(const std::atomic<bool>* cancelled = nullptr) const;
    bool exists(int slot) const;
    // The slot written last on `slot`'s level (its group of ten), or -1 (DetermineNewest).
    int newestOnLevel(int slot) const;
    // The picture saved with a state, or an empty frame (LoadPicture).
    video::Frame thumbnail(int slot) const;
    struct Preview {
        std::array<bool, 10> exists{};
        int newest = -1;
        video::Frame thumbnail;
    };
    Preview preview(int slot, const std::atomic<bool>& cancelled) const;

    // Capture and restore touch the core. The owned snapshot and file result can
    // move between the emulation thread and a file worker.
    struct Snapshot {
        std::filesystem::path file;
        StateFile data;
    };
    struct ReadResult {
        std::filesystem::path file;
        int slot;
        std::optional<StateFile> data;
        std::string message;
    };
    std::optional<Snapshot> capture(Session& session, int slot, const video::Frame& picture,
                                    std::int64_t now, std::string& message) const;
    static bool write(const Snapshot& snapshot);
    static ReadResult read(std::filesystem::path file, int slot);
    static std::string restore(Session& session, const ReadResult& read, bool keepSram,
                               bool& loaded);

    // statesaver: with `autoIncrement` (SAVE OPTIONS > AUTO INCREMENT SAVE SLOT) moves to the
    // next slot first, and back if saving fails. Returns the message to show.
    std::string saveCurrent(Session& session, const video::Frame& picture, std::int64_t now,
                            bool autoIncrement);
    // stateloader for the current slot. `loaded` says whether the game state changed.
    std::string loadCurrent(Session& session, bool keepSram, bool& loaded) const;

    // Any slot, including kAutoState.
    std::string save(Session& session, int slot, const video::Frame& picture,
                     std::int64_t now) const;
    std::string load(Session& session, int slot, bool keepSram, bool& loaded) const;

private:
    std::filesystem::path dir_;
    std::filesystem::path rom_;
    int current_ = 0;
};

// set_state_message: "STATE 12 SAVED.", or "STATE AUTO SAVED." for the auto state.
std::string stateMessage(std::string_view prefix, int slot, std::string_view suffix);

} // namespace retroz::emu
