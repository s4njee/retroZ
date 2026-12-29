// What happens around a running game, as ZSNES 1.51 did it: hotkeys (cpu/execute.asm,
// vcache.asm), savestate slots, fast forward and slow motion, rewind, the F3 slot picker
// (saveselect), snapshots and the on-screen messages. Free of SDL so it can be tested with the
// in-tree test core.
#pragma once

#include "app/Speed.h"
#include "config/Settings.h"
#include "emu/Cheats.h"
#include "emu/Movie.h"
#include "emu/Rewind.h"
#include "emu/StateSlots.h"
#include "gui/Osd.h"
#include "input/Hotkeys.h"
#include "library/FileWork.h"
#include "video/Frame.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <optional>
#include <span>
#include <string>

namespace retroz {

namespace emu {
class Session;
struct Content;
} // namespace emu
namespace systems {
struct System;
}

class InGame {
public:
    // What only the application can do.
    struct Actions {
        std::function<void()> openLoadWindow; // QUICK LOAD
        std::function<void()> quit;           // QUICK EXIT
        std::function<void()> inputChanged;   // USE PLAYER 1/2 WITH 3/4 toggled
        bool backgroundStateFiles = false;
    };

    InGame(emu::Session& session, config::Settings& settings, Actions actions);

    // A game was loaded (after the core is running) or is about to be unloaded.
    void gameLoaded(const std::filesystem::path& rom, const systems::System* system,
                    bool loadAutoState = true);
    void beforeUnload(std::int64_t now);
    // Settings changed in the GUI (rewind depth or interval).
    void settingsChanged();
    // The game resumes from the GUI: hotkeys still held from before don't fire.
    void resumed();

    // One shown frame while the game runs: reads hotkeys through `held`, then emulates as many
    // frames as the speed asks (none while paused). `nowNs` is a monotonic clock for the FPS
    // counter, `now` the wall clock for savestate timestamps.
    std::function<bool()> runNetplay;
    void frame(const std::function<bool(const input::Binding&)>& held, std::uint64_t nowNs,
               std::int64_t now);
    // Whether the game's sound is dropped (paused, fast or slow).
    bool muted() const { return muted_; }
    bool paused() const { return paused_; }
    // GAME FOCUS: the keyboard belongs to the core, and no hotkey but this one works.
    bool gameFocus() const { return gameFocus_; }

    // GAME > DISC: open or close the tray, or insert another disc, with a message.
    void setTrayOpen(bool open);
    void insertDisc(unsigned index);

    // GAME > SAVE STATE / OPEN STATE / PICK STATE.
    int slot() const { return slots_.current(); }
    void setSlot(int slot);
    void saveState(std::int64_t now);
    // Starts the automatic state write for a pending Windows game exit, if enabled.
    bool requestAutoState(std::int64_t now);
    void loadState();
    bool stateSavePending() const { return stateWrite_.valid(); }
    bool stateLoadPending() const { return queuedLoad_ || stateRead_.running(); }
    bool cancelStateLoad();
    // Runs on the game thread. A reported write result lets the app finish a pending exit.
    std::optional<bool> pollStateFiles();

    std::filesystem::path moviePath(int slot) const;
    std::string recordMovie(int slot, emu::MovieStart start);
    std::string playMovie(int slot);
    std::string stopMovie();
    void movieFinished(std::string_view message);
    void showMovieCounter(bool on) { showMovieCounter_ = on; }
    void resumeLiveDump() { paused_ = false; }

    // The F3 slot picker (saveselect), over the paused game.
    enum class PickerKey { Left, Right, Up, Down, Enter, Escape };
    bool pickerOpen() const { return pickerOpen_; }
    void openPicker();
    void pickerKey(PickerKey key);
    void pickerDigit(int digit);
    // The 36 Hz GUI clock, for the picker's blinking cursor.
    void advanceTicks(unsigned ticks);

    // Messages, FPS, clock or the picker for this frame. Returns false when there's nothing.
    bool renderOverlay(video::Frame& out, int hour, int minute, int second) const;

    // CHEAT: the game's cheats, its .cht file (next to its battery save, as ZSNES kept it in
    // the SRAM folder) and the RAM search.
    std::vector<emu::Cheat>& cheats() { return cheats_; }
    void cheatsChanged();
    bool saveCheatFile();
    bool loadCheatFile();
    emu::CheatSearch& cheatSearch() { return search_; }
    // The game's RAM, as CHEAT SEARCH and RAM cheats see it.
    emu::CheatMemory cheatMemory() const;
    // The message for what auto-patching did with the game; empty if there was no patch.
    static std::string patchMessage(const emu::Content& content);
    std::filesystem::path cheatFile() const;

    gui::Osd& osd() { return osd_; }
    const emu::StateSlots& slots() const { return slots_; }
    const emu::Rewind& rewind() const { return rewind_; }
    unsigned lastFps() const { return lastFps_; }

private:
    void handleHotkeys(std::int64_t now);
    void setGameFocus(bool on);
    void selectSlot(int slot);
    void takeSnapshot();
    void configureRewind();
    int rewindInterval() const;
    std::array<std::string, 4> romInfo() const;
    void showLoadedGameInfo();
    void loadPickerThumbnail();
    struct LoadRequest {
        int slot;
        bool keepSram;
    };
    void checkInitialStates(bool openAutoState);
    void startStateLoad(LoadRequest request);
    bool startStateWrite(int slot, std::int64_t now);
    bool finishStateWrite();

    emu::Session& session_;
    config::Settings& settings_;
    Actions actions_;

    gui::Osd osd_;
    emu::StateSlots slots_;
    std::future<bool> stateWrite_;
    int savedSlot_ = 0, previousSlot_ = 0;
    std::uint64_t slotSelection_ = 0, saveSelection_ = 0;
    struct StateRead {
        std::optional<emu::StateSlots::ReadResult> state = std::nullopt;
        bool keepSram = false;
        std::optional<std::uint64_t> selectionAtOpen = std::nullopt;
        int latestSlot = -1;
    };
    library::FileWork<StateRead> stateRead_;
    bool initialStatesPending_ = false;
    std::optional<std::uint64_t> autoStateFrame_; // the frame requestAutoState() saved
    std::optional<LoadRequest> queuedLoad_;
    emu::Rewind rewind_;
    std::vector<emu::Cheat> cheats_;
    emu::CheatSearch search_;
    bool ramCheats_ = false; // any enabled RAM cheat to write each frame
    input::HotkeyState hotkeys_;
    FrameStepper stepper_;
    std::filesystem::path rom_;
    const systems::System* system_ = nullptr;

    bool paused_ = false;       // EMUPause
    bool advanceFrame_ = false; // INCRFrame
    bool ffLock_ = false;       // FastForwardLock (TOGGLED FFWD/SLWDWN)
    bool sdLock_ = false;       // SlowDownLock
    bool fpsOn_ = false;        // FPSOn
    bool muted_ = false;
    bool gameFocus_ = false;
    bool showMovieCounter_ = false;
    SpeedPlan plan_;
    std::uint64_t lastRunNs_ = 0; // when the last frame at normal speed ran, 0 if none did
    int rewindStates_ = -1, rewindFrames_ = -1;

    unsigned fpsCount_ = 0, lastFps_ = 0;
    std::uint64_t fpsWindowNs_ = 0;

    bool pickerOpen_ = false;
    bool pickerWhite_ = true;
    unsigned pickerTicks_ = 0;
    emu::StateSlots::Preview pickerPreview_;
    library::FileWork<emu::StateSlots::Preview> pickerRead_;
};

} // namespace retroz
