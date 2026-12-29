#include "app/InGame.h"

#include "emu/CheatCodes.h"
#include "emu/Session.h"
#include "emu/Snapshot.h"
#include "gui/screens/FileList.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"

#include <libretro.h>
#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <exception>
#include <format>
#include <optional>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace retroz {
namespace {

using config::Hotkey;

std::string upper(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

} // namespace

InGame::InGame(emu::Session& session, config::Settings& settings, Actions actions)
    : session_(session), settings_(settings), actions_(std::move(actions)) {}

void InGame::gameLoaded(const fs::path& rom, const systems::System* system, bool loadAutoState) {
    rom_ = rom;
    system_ = system;
    const fs::path dir = platform::pathFromUtf8(settings_.paths.states) /
                         (system ? system->dataSubdirectory() : fs::path{});
    slots_.attach(dir, rom, settings_.saves.startAtLatest && !actions_.backgroundStateFiles);
    paused_ = advanceFrame_ = ffLock_ = sdLock_ = false;
    muted_ = gameFocus_ = false;
    lastRunNs_ = 0;
    pickerOpen_ = false;
    stepper_.reset();
    fpsOn_ = settings_.options.fpsAtStart; // FPSAtStart
    fpsCount_ = lastFps_ = 0;
    fpsWindowNs_ = 0;
    rewindStates_ = rewindFrames_ = -1;
    configureRewind();
    osd_.clear();
    hotkeys_.swallowHeld();
    cheats_.clear();
    search_.reset();
    if (settings_.cheats.autoLoad) loadCheatFile(); // AutoLoadCht
    cheatsChanged();

    autoStateFrame_.reset();
    const bool openAutoState = loadAutoState && settings_.saves.autoState;
    if (actions_.backgroundStateFiles && (settings_.saves.startAtLatest || openAutoState)) {
        checkInitialStates(openAutoState);
        return;
    }
    showLoadedGameInfo();
    const auto patch = patchMessage(session_.content());
    if (openAutoState && slots_.exists(emu::kAutoState)) {
        bool loaded = false;
        const auto message =
            slots_.load(session_, emu::kAutoState, !settings_.saves.loadSramWithState, loaded);
        osd_.show(message);
    }
    if (!patch.empty() && !session_.content().patched()) osd_.show(patch);
}

void InGame::showLoadedGameInfo() {
    if (settings_.options.showRomInfo) osd_.showInfo(romInfo());
    if (session_.content().patched()) osd_.show(patchMessage(session_.content()));
}

std::string InGame::patchMessage(const emu::Content& content) {
    if (!content.patchStatus) return {};
    // The format, from the patch's extension ("Game.bps" -> "BPS").
    std::string format = file::extensionLower(platform::pathFromUtf8(content.patchName));
    std::ranges::transform(format, format.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    switch (*content.patchStatus) {
    case emu::PatchStatus::Applied: return std::format("{} PATCH APPLIED.", format);
    case emu::PatchStatus::WrongGame: return std::format("{} PATCH IS FOR ANOTHER ROM.", format);
    case emu::PatchStatus::Damaged: return std::format("{} PATCH IS DAMAGED.", format);
    case emu::PatchStatus::Unknown: return std::format("{} FILE IS NOT A PATCH.", format);
    }
    return {};
}

void InGame::beforeUnload(std::int64_t now) {
    if (auto error = stopMovie(); !error.empty()) log::error("{}", error);
    cancelStateLoad();
    pickerOpen_ = false;
    pickerRead_.cancel();
    if (stateSavePending()) finishStateWrite();
    // requestAutoState() may have written it already. A direct reload doesn't ask for that.
    const bool written = actions_.backgroundStateFiles &&
                         (!session_.supportsStates() || session_.frameCount() == 0 ||
                          autoStateFrame_ == session_.frameCount());
    if (!written && settings_.saves.autoState && session_.loaded() && slots_.attached()) {
        slots_.save(session_, emu::kAutoState, session_.frame(), now); // SaveSecondState
    }
    slots_.detach();
    rewind_.newGame();
    cheats_.clear();
    search_.reset();
    ramCheats_ = false;
    osd_.clear();
    pickerOpen_ = gameFocus_ = false;
    rom_.clear();
    system_ = nullptr;
}

void InGame::settingsChanged() { configureRewind(); }

void InGame::resumed() {
    hotkeys_.swallowHeld();
    lastRunNs_ = 0; // the time in the GUI isn't the game's
    // Unbound in the GUI just now: nothing else could end it.
    if (settings_.hotkeys[static_cast<std::size_t>(Hotkey::GameFocus)].empty()) gameFocus_ = false;
    if (search_.snapshotPending()) search_.snapshot(cheatMemory()); // CopyRamToggle
}

// --- Cheats ----------------------------------------------------------------------------------

emu::CheatMemory InGame::cheatMemory() const { return session_.cheatMemory(); }

fs::path InGame::cheatFile() const {
    const fs::path srm = session_.sramFile();
    return srm.empty() ? fs::path{} : fs::path(srm).replace_extension(".cht");
}

void InGame::cheatsChanged() {
    if (session_.netplayActive()) return;
    if (session_.movieMode() != emu::MovieMode::Inactive) return;
    const auto system = system_ ? std::optional(system_->id) : std::nullopt;
    session_.applyCheats(emu::coreCodes(cheats_, emu::corePartsSeparately(system)));
    ramCheats_ =
        std::ranges::any_of(cheats_, [](const emu::Cheat& c) { return c.ram && c.enabled; });
}

bool InGame::saveCheatFile() {
    // CheatCodeSave: nothing to write without cheats.
    if (cheats_.empty() || cheatFile().empty()) return false;
    const auto memory = cheatMemory();
    if (auto err = emu::saveCheats(cheatFile(), cheats_, &memory); !err.empty()) {
        log::error("Could not save cheats: {}", err);
        return false;
    }
    log::info("Saved {} cheats to {}", cheats_.size(), platform::pathToUtf8(cheatFile()));
    return true;
}

bool InGame::loadCheatFile() {
    if (session_.netplayActive()) return false;
    const auto memory = cheatMemory();
    auto loaded = cheatFile().empty() ? std::nullopt : emu::loadCheats(cheatFile(), &memory);
    if (!loaded) return false;
    cheats_ = std::move(*loaded);
    // Codes the system's core wouldn't understand load switched off, so they can be fixed.
    const auto system = system_ ? std::optional(system_->id) : std::nullopt;
    for (auto& c : cheats_) {
        if (c.ram) continue;
        if (const auto checked = emu::checkCode(system, c.code)) {
            c.code = checked->code;
        } else {
            c.enabled = false;
            log::warn("Cheat \"{}\": {} isn't a code for this system; switched off", c.description,
                      c.code);
        }
    }
    cheatsChanged();
    log::info("Loaded {} cheats from {}", cheats_.size(), platform::pathToUtf8(cheatFile()));
    return true;
}

int InGame::rewindInterval() const {
    // ActualRewindFrames: RewindFrames fifths of a second.
    const bool pal = session_.loaded() && session_.avInfo().timing.fps < 55.0;
    return settings_.saves.rewindFrames * (pal ? 10 : 12);
}

void InGame::configureRewind() {
    const auto& s = settings_.saves;
    if (s.rewindStates == rewindStates_ && s.rewindFrames == rewindFrames_) return;
    rewindStates_ = s.rewindStates;
    rewindFrames_ = s.rewindFrames;
    rewind_.configure(s.rewindStates, rewindInterval());
}

void InGame::frame(const std::function<bool(const input::Binding&)>& held, std::uint64_t nowNs,
                   std::int64_t now) {
    if (pickerOpen_ && !session_.netplayActive()) return;
    hotkeys_.update(settings_.hotkeys, settings_.hotkeyEnable, held);
    if (session_.netplayActive()) {
        const auto pressed = [&](Hotkey key) { return hotkeys_.pressed(key); };
        if (pressed(Hotkey::LoadState) || pressed(Hotkey::SaveState) ||
            pressed(Hotkey::PickState) || pressed(Hotkey::Rewind) || pressed(Hotkey::QuickReset) ||
            pressed(Hotkey::Pause) || pressed(Hotkey::FrameAdvance) ||
            pressed(Hotkey::FastForward) || pressed(Hotkey::SlowDown) || pressed(Hotkey::SpeedUp) ||
            pressed(Hotkey::SpeedDown) || pressed(Hotkey::DiscEject) || pressed(Hotkey::DiscNext) ||
            pressed(Hotkey::DiscPrevious))
            osd_.show("THAT CONTROL IS DISABLED DURING NETPLAY.");
        if (pressed(Hotkey::Snapshot)) takeSnapshot();
        if (pressed(Hotkey::QuickExit) && actions_.quit) actions_.quit();
        plan_ = {};
        muted_ = false;
        if (runNetplay && runNetplay()) ++fpsCount_;
        osd_.frameDrawn();
        return;
    }
    handleHotkeys(now);
    if (pickerOpen_ || stateLoadPending()) {
        muted_ = true;
        lastRunNs_ = 0;
        return;
    }

    const bool toggled = settings_.speed.ffToggle;
    const auto keyHeld = [&](Hotkey h) { return !gameFocus_ && hotkeys_.held(h); };
    const bool ff = toggled ? ffLock_ : keyHeld(Hotkey::FastForward);
    const bool sd = toggled ? sdLock_ : keyHeld(Hotkey::SlowDown);
    plan_ = speedPlan(settings_.speed, ff, sd);
    const bool movieActive = session_.movieMode() != emu::MovieMode::Inactive;
    session_.setThrottle(movieActive               ? RETRO_THROTTLE_NONE
                         : paused_                 ? RETRO_THROTTLE_FRAME_STEPPING
                         : plan_.framesPerDraw > 1 ? RETRO_THROTTLE_FAST_FORWARD
                         : plan_.drawsPerFrame > 1 ? RETRO_THROTTLE_SLOW_MOTION
                                                   : RETRO_THROTTLE_NONE,
                         movieActive ? 1.0
                         : paused_   ? 0.0
                                     : plan_.factor());
    // At normal speed the core is told how long its last frame really took, unless something
    // held the application up.
    constexpr std::uint64_t kStallNs = 250'000'000;
    const bool realTime = !paused_ && plan_.normal();
    std::optional<std::int64_t> elapsedUsec;
    if (realTime && lastRunNs_ != 0 && nowNs > lastRunNs_ && nowNs - lastRunNs_ < kStallNs) {
        elapsedUsec = static_cast<std::int64_t>((nowNs - lastRunNs_) / 1000);
    }
    lastRunNs_ = realTime ? nowNs : 0;

    int run = 0;
    if (paused_) {
        run = advanceFrame_ ? 1 : 0;
        advanceFrame_ = false;
    } else {
        run = stepper_.next(plan_);
    }
    // ZSNES only kept rewind states while a rewind key was bound (UpdateRewind).
    muted_ = paused_ || !plan_.normal();
    const bool rewinding =
        !movieActive && !settings_.hotkeys[static_cast<std::size_t>(Hotkey::Rewind)].empty();
    for (int i = 0; i < run; ++i) {
        if (ramCheats_) emu::applyRamCheats(session_.cheatMemory(), cheats_);
        session_.runFrame(elapsedUsec);
        if (rewinding) rewind_.frame(session_);
    }

    // showfps: frames emulated in the last second.
    fpsCount_ += static_cast<unsigned>(run);
    if (fpsWindowNs_ == 0) fpsWindowNs_ = nowNs;
    if (nowNs - fpsWindowNs_ >= 1'000'000'000) {
        const double seconds = static_cast<double>(nowNs - fpsWindowNs_) / 1e9;
        lastFps_ = static_cast<unsigned>(std::lround(fpsCount_ / seconds));
        fpsCount_ = 0;
        fpsWindowNs_ = nowNs;
    }
    osd_.frameDrawn();
}

void InGame::setGameFocus(bool on) {
    gameFocus_ = on;
    if (on) {
        const auto& binding = settings_.hotkeys[static_cast<std::size_t>(Hotkey::GameFocus)];
        std::string name = binding.shortName();
        std::erase(name, ' ');
        osd_.show(std::format("GAME FOCUS ON. {} TURNS IT OFF.", name));
    } else {
        session_.releaseKeys();
        hotkeys_.swallowHeld(); // keys meant for the core don't act as hotkeys now
        osd_.show("GAME FOCUS OFF.");
    }
}

void InGame::handleHotkeys(std::int64_t now) {
    const bool movieActive = session_.movieMode() != emu::MovieMode::Inactive;
    const auto pressed = [&](Hotkey h) { return hotkeys_.pressed(h); };
    if (!movieActive && pressed(Hotkey::GameFocus)) {
        setGameFocus(!gameFocus_);
        return;
    }
    if (gameFocus_) return;
    if (pressed(Hotkey::ChapterInsert)) osd_.show(session_.movieChapter(emu::MovieChapter::Insert));
    if (pressed(Hotkey::ChapterPrevious))
        osd_.show(session_.movieChapter(emu::MovieChapter::Previous));
    if (pressed(Hotkey::ChapterNext)) osd_.show(session_.movieChapter(emu::MovieChapter::Next));
    auto& speed = settings_.speed;

    // vcache.asm cachevideo.
    if (speed.ffToggle) {
        if (pressed(Hotkey::FastForward)) ffLock_ = !ffLock_;
        if (pressed(Hotkey::SlowDown)) sdLock_ = !sdLock_;
    }
    if (pressed(Hotkey::SpeedDown) && speed.emuSpeed > 0) --speed.emuSpeed;
    if (pressed(Hotkey::SpeedUp) && speed.emuSpeed < 58) ++speed.emuSpeed;
    if (pressed(Hotkey::ResetSpeed)) speed.emuSpeed = 29;
    if (pressed(Hotkey::Panic)) {
        speed.emuSpeed = 29;
        ffLock_ = sdLock_ = false;
        osd_.show("ALL SWITCHES NORMAL");
    }
    if (pressed(Hotkey::VolumeUp) || pressed(Hotkey::VolumeDown)) {
        auto& volume = settings_.sound.volume;
        volume = std::clamp(volume + (pressed(Hotkey::VolumeUp) ? 1 : -1), 0, 100);
        osd_.show(std::format("VOLUME LEVEL : {}", volume));
    }
    if (pressed(Hotkey::GammaUp) || pressed(Hotkey::GammaDown)) {
        auto& gamma = settings_.video.effects.gamma;
        gamma = std::clamp(gamma + (pressed(Hotkey::GammaUp) ? 1 : -1), 0, 15);
        if (gamma != 0) settings_.video.shaderPreset.clear();
        osd_.show(std::format("GAMMA LEVEL: {:2}", gamma));
    }
    if (pressed(Hotkey::FrameRateUp) && speed.frameskip != 10) {
        fpsOn_ = false;
        ++speed.frameskip;
        osd_.show(std::format("FRAME SKIP SET TO {}", speed.frameskip - 1));
    }
    if (pressed(Hotkey::FrameRateDown) && speed.frameskip != 0) {
        --speed.frameskip;
        osd_.show(speed.frameskip == 0 ? std::string("AUTO FRAMERATE ENABLED")
                                       : std::format("FRAME SKIP SET TO {}", speed.frameskip - 1));
    }
    if (pressed(Hotkey::ShowFps) && speed.frameskip == 0) fpsOn_ = !fpsOn_;
    for (int n = 0; n < 10; ++n) {
        if (pressed(static_cast<Hotkey>(static_cast<int>(Hotkey::Slot0) + n))) {
            selectSlot(slots_.current() / 10 * 10 + n); // stateselcomp keeps the level
        }
    }
    if (pressed(Hotkey::SlotUp)) selectSlot((slots_.current() + 1) % emu::kStateSlots);
    if (pressed(Hotkey::SlotDown)) {
        selectSlot((slots_.current() + emu::kStateSlots - 1) % emu::kStateSlots);
    }
    if (pressed(Hotkey::SwapPlayers)) {
        auto& swap = settings_.input.swap12and34;
        swap = !swap;
        osd_.show(swap ? "USE PLAYER 1/2 with 3/4 ON" : "USE PLAYER 1/2 with 3/4 OFF");
        if (actions_.inputChanged) actions_.inputChanged();
    }

    // cpu/execute.asm.
    if (pressed(Hotkey::Snapshot)) takeSnapshot();
    if (pressed(Hotkey::Clock)) settings_.options.showClock = !settings_.options.showClock;
    if (pressed(Hotkey::Pause)) paused_ = !paused_;
    if (pressed(Hotkey::FrameAdvance)) {
        if (paused_) {
            advanceFrame_ = true;
        } else {
            paused_ = true;
        }
    }
    if (!movieActive && pressed(Hotkey::Rewind)) {
        if (rewind_.rewind(session_)) {
            if (settings_.saves.pauseAfterRewind || paused_) paused_ = true; // PauseRewind
        } else if (rewind_.tooBig()) {
            osd_.show("REWIND IS OFF: THIS GAME'S STATES ARE TOO BIG.");
        }
    }
    // DISC: the tray, and the next or previous disc (opening and closing the tray around it).
    if (const unsigned discs = session_.discCount(); discs > 0 && !movieActive) {
        if (pressed(Hotkey::DiscEject)) setTrayOpen(!session_.trayOpen());
        if (pressed(Hotkey::DiscNext)) insertDisc((session_.discIndex() + 1) % discs);
        if (pressed(Hotkey::DiscPrevious)) insertDisc((session_.discIndex() + discs - 1) % discs);
    }
    if (pressed(Hotkey::SaveState)) saveState(now);
    if (pressed(Hotkey::LoadState)) loadState();
    if (pressed(Hotkey::PickState)) openPicker();
    if (pressed(Hotkey::QuickReset)) {
        cancelStateLoad();
        session_.reset();
    }
    if (pressed(Hotkey::QuickLoad) && actions_.openLoadWindow) actions_.openLoadWindow();
    if (pressed(Hotkey::QuickExit) && actions_.quit) actions_.quit();
}

void InGame::setSlot(int slot) {
    ++slotSelection_;
    slots_.select(slot);
}

void InGame::selectSlot(int slot) {
    setSlot(slot);
    osd_.show(std::format("STATE SLOT {:02} SELECTED", slots_.current())); // sselm
}

void InGame::setTrayOpen(bool open) {
    if (session_.netplayActive()) {
        osd_.show("DISCONNECT NETPLAY FIRST.");
        return;
    }
    if (session_.movieMode() != emu::MovieMode::Inactive) {
        osd_.show("STOP THE CURRENT MOVIE FIRST.");
        return;
    }
    if (!session_.setTrayOpen(open)) {
        osd_.show("UNABLE TO CHANGE THE DISC TRAY.");
        return;
    }
    osd_.show(open ? "DISC TRAY OPEN." : "DISC TRAY CLOSED.");
}

void InGame::insertDisc(unsigned index) {
    if (session_.netplayActive()) {
        osd_.show("DISCONNECT NETPLAY FIRST.");
        return;
    }
    if (session_.movieMode() != emu::MovieMode::Inactive) {
        osd_.show("STOP THE CURRENT MOVIE FIRST.");
        return;
    }
    if (!session_.insertDisc(index)) {
        osd_.show("UNABLE TO CHANGE DISCS.");
        return;
    }
    osd_.show(std::format("DISC {} OF {} INSERTED.", index + 1, session_.discCount()));
}

void InGame::saveState(std::int64_t now) {
    if (session_.netplayActive()) {
        osd_.show("DISCONNECT NETPLAY FIRST.");
        return;
    }
    if (initialStatesPending_) return;
    if (!actions_.backgroundStateFiles) {
        osd_.show(
            slots_.saveCurrent(session_, session_.frame(), now, settings_.saves.autoIncrementSlot));
        return;
    }
    if (stateSavePending()) {
        osd_.show("STATE SAVE IN PROGRESS.");
        return;
    }
    cancelStateLoad();
    const int previous = slots_.current();
    const int target =
        settings_.saves.autoIncrementSlot ? (previous + 1) % emu::kStateSlots : previous;
    if (!startStateWrite(target, now)) return;
    previousSlot_ = previous;
    if (previous != target) setSlot(target);
    saveSelection_ = slotSelection_;
}

bool InGame::requestAutoState(std::int64_t now) {
    // A player can leave while startup is still checking for a previous state.
    if (!settings_.saves.autoState || !session_.supportsStates() || session_.frameCount() == 0)
        return true;
    if (!startStateWrite(emu::kAutoState, now)) return false;
    autoStateFrame_ = session_.frameCount();
    return true;
}

bool InGame::startStateWrite(int slot, std::int64_t now) {
    if (stateSavePending()) return false;
    std::string message;
    auto snapshot = slots_.capture(session_, slot, session_.frame(), now, message);
    if (!snapshot) {
        osd_.show(std::move(message));
        return false;
    }
    try {
        stateWrite_ = std::async(std::launch::async, [snapshot = std::move(*snapshot)] {
            return emu::StateSlots::write(snapshot);
        });
    } catch (const std::system_error& error) {
        log::error("Could not start state save: {}", error.what());
        osd_.show("UNABLE TO SAVE.");
        return false;
    }
    savedSlot_ = slot;
    osd_.show(emu::stateMessage("SAVING STATE ", slot, "."));
    return true;
}

void InGame::loadState() {
    if (session_.netplayActive()) {
        osd_.show("DISCONNECT NETPLAY FIRST.");
        return;
    }
    if (session_.movieMode() != emu::MovieMode::Inactive) {
        osd_.show("STOP THE CURRENT MOVIE FIRST.");
        return;
    }
    if (initialStatesPending_) return;
    if (actions_.backgroundStateFiles) {
        if (!slots_.attached() || !session_.loaded()) {
            osd_.show(emu::stateMessage("UNABLE TO LOAD STATE ", slots_.current(), "."));
        } else if (!session_.supportsStates()) {
            osd_.show("STATES NOT SUPPORTED BY CORE.");
        } else {
            const LoadRequest request{slots_.current(), !settings_.saves.loadSramWithState};
            cancelStateLoad();
            if (stateSavePending()) {
                queuedLoad_ = request;
                osd_.show("WAITING FOR STATE SAVE. ESC CANCELS.");
            } else {
                startStateLoad(request);
            }
        }
        return;
    }
    bool loaded = false;
    osd_.show(slots_.loadCurrent(session_, !settings_.saves.loadSramWithState, loaded));
    if (loaded && (settings_.saves.pauseAfterLoad || paused_)) paused_ = true; // PauseLoad
}

fs::path InGame::moviePath(int slot) const {
    if (!slots_.attached() || slot < 0 || slot > 9) return {};
    const auto dir = slots_.path(0).parent_path();
    return dir / rom_.stem().concat(std::format(".{}.rzm", slot));
}

std::string InGame::recordMovie(int slot, emu::MovieStart start) {
    if (session_.movieMode() != emu::MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    const auto path = moviePath(slot);
    if (path.empty()) return "NO GAME LOADED.";
    if (!session_.supportsStates()) return "MOVIE COULD NOT BE STARTED.";
    cancelStateLoad();
    if (gameFocus_) setGameFocus(false);
    if (start == emu::MovieStart::Reset) session_.reset();
    session_.applyCheats({});
    if (auto error = session_.recordMovie(path); !error.empty()) {
        cheatsChanged();
        return error;
    }
    ramCheats_ = paused_ = false;
    rewind_.newGame();
    osd_.show("MOVIE RECORDING.");
    return {};
}

std::string InGame::playMovie(int slot) {
    if (session_.movieMode() != emu::MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    const auto path = moviePath(slot);
    if (path.empty()) return "NO GAME LOADED.";
    cancelStateLoad();
    if (gameFocus_) setGameFocus(false);
    session_.applyCheats({});
    std::string warning;
    if (auto error = session_.playMovie(path, warning); !error.empty()) {
        cheatsChanged();
        return error;
    }
    ramCheats_ = paused_ = false;
    rewind_.newGame();
    if (!warning.empty()) log::warn("{}", warning);
    osd_.show(warning.empty() ? "MOVIE STARTED." : warning);
    return {};
}

std::string InGame::stopMovie() {
    if (session_.movieMode() == emu::MovieMode::Inactive) return {};
    if (auto error = session_.stopMovie(); !error.empty()) {
        log::error("Could not save movie: {}", error);
        return "MOVIE COULD NOT BE SAVED.";
    }
    movieFinished("MOVIE FINISHED.");
    return {};
}

void InGame::movieFinished(std::string_view message) {
    cheatsChanged();
    osd_.show(std::string(message));
}

void InGame::checkInitialStates(bool openAutoState) {
    stateRead_.start([slots = slots_, selection = slotSelection_, saves = settings_.saves,
                      openAutoState,
                      supportsStates = session_.supportsStates()](library::FileProgress& progress) {
        StateRead result{.keepSram = !saves.loadSramWithState, .selectionAtOpen = selection};
        if (saves.startAtLatest) result.latestSlot = slots.latest(&progress.cancel);
        if (openAutoState && !progress.cancel && slots.exists(emu::kAutoState) &&
            !progress.cancel) {
            if (supportsStates) {
                result.state = emu::StateSlots::read(slots.path(emu::kAutoState), emu::kAutoState);
            } else {
                result.state.emplace(emu::StateSlots::ReadResult{
                    {}, emu::kAutoState, {}, "STATES NOT SUPPORTED BY CORE."});
            }
        }
        return result;
    });
    initialStatesPending_ = true;
    osd_.show("CHECKING STATES. ESC CANCELS.");
}

void InGame::startStateLoad(LoadRequest request) {
    stateRead_.start([file = slots_.path(request.slot), request](library::FileProgress&) {
        return StateRead{.state = emu::StateSlots::read(file, request.slot),
                         .keepSram = request.keepSram};
    });
    osd_.show(emu::stateMessage("LOADING STATE ", request.slot, ". ESC CANCELS."));
}

bool InGame::cancelStateLoad() {
    if (!stateLoadPending()) return false;
    queuedLoad_.reset();
    stateRead_.cancel();
    initialStatesPending_ = false;
    osd_.show("STATE LOAD CANCELED.");
    return true;
}

bool InGame::finishStateWrite() {
    bool saved = false;
    try {
        saved = stateWrite_.get();
    } catch (const std::exception& error) {
        log::error("Could not save state: {}", error.what());
    }
    if (!saved && savedSlot_ != emu::kAutoState && slotSelection_ == saveSelection_)
        setSlot(previousSlot_);
    osd_.show(saved ? emu::stateMessage("STATE ", savedSlot_, " SAVED.") : "UNABLE TO SAVE.");
    if (pickerOpen_) loadPickerThumbnail();
    if (const auto next = std::exchange(queuedLoad_, {});
        next && (saved || next->slot != savedSlot_))
        startStateLoad(*next);
    return saved;
}

std::optional<bool> InGame::pollStateFiles() {
    std::optional<bool> saved;
    if (stateSavePending() &&
        stateWrite_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        saved = finishStateWrite();

    const bool reading = stateRead_.running();
    if (auto result = stateRead_.poll()) {
        initialStatesPending_ = false;
        if (result->selectionAtOpen) {
            if (result->latestSlot >= 0 && *result->selectionAtOpen == slotSelection_)
                setSlot(result->latestSlot);
            osd_.clear();
            showLoadedGameInfo();
        }
        if (result->state) {
            bool loaded = false;
            osd_.show(emu::StateSlots::restore(session_, *result->state, result->keepSram, loaded));
            if (loaded && !result->selectionAtOpen && settings_.saves.pauseAfterLoad)
                paused_ = true;
        }
        if (result->selectionAtOpen && !session_.content().patched()) {
            const auto patch = patchMessage(session_.content());
            if (!patch.empty()) osd_.show(patch);
        }
    } else if (reading && !stateRead_.running()) {
        initialStatesPending_ = false;
        osd_.show("UNABLE TO LOAD STATE.");
    }
    if (auto preview = pickerRead_.poll()) pickerPreview_ = std::move(*preview);
    return saved;
}

void InGame::takeSnapshot() {
    const fs::path dir = platform::pathFromUtf8(settings_.paths.screenshots);
    fs::path written;
    const bool png = settings_.options.screenshotFormat == 1;
    if (auto err = emu::saveSnapshot(dir, rom_, session_.frame(), png, &written); !err.empty()) {
        log::error("Could not save snapshot: {}", err);
        osd_.show("UNABLE TO SAVE SNAPSHOT.");
        return;
    }
    log::info("Saved snapshot {}", platform::pathToUtf8(written));
    osd_.show("SNAPSHOT SAVED."); // a retroZ addition; ZSNES saved silently
}

// --- The F3 slot picker -----------------------------------------------------------------------

void InGame::openPicker() {
    cancelStateLoad();
    pickerOpen_ = true;
    pickerWhite_ = true;
    pickerTicks_ = 0;
    osd_.clear(); // saveselect cut the current message short
    loadPickerThumbnail();
}

void InGame::loadPickerThumbnail() {
    if (actions_.backgroundStateFiles) {
        pickerPreview_ = {};
        pickerRead_.start([slots = slots_](library::FileProgress& progress) {
            return slots.preview(slots.current(), progress.cancel);
        });
    } else {
        pickerPreview_.thumbnail = slots_.thumbnail(slots_.current());
    }
}

void InGame::pickerKey(PickerKey key) {
    if (!pickerOpen_) return;
    const int slot = slots_.current();
    int level = slot / 10;
    int digit = slot % 10;
    switch (key) {
    case PickerKey::Left: digit = digit == 0 ? 9 : digit - 1; break;
    case PickerKey::Right: digit = digit == 9 ? 0 : digit + 1; break;
    case PickerKey::Up: level = level == 0 ? 9 : level - 1; break;
    case PickerKey::Down: level = level == 9 ? 0 : level + 1; break;
    case PickerKey::Enter:
    case PickerKey::Escape:
        pickerOpen_ = false;
        pickerRead_.cancel();
        hotkeys_.swallowHeld();
        return;
    }
    setSlot(level * 10 + digit);
    loadPickerThumbnail();
}

void InGame::pickerDigit(int digit) {
    if (!pickerOpen_ || digit < 0 || digit > 9) return;
    setSlot(slots_.current() / 10 * 10 + digit);
    loadPickerThumbnail();
}

void InGame::advanceTicks(unsigned ticks) {
    if (!pickerOpen_) return;
    // The cursor alternates white and red about four times a second.
    pickerTicks_ += ticks;
    pickerWhite_ = (pickerTicks_ / 9) % 2 == 0;
}

bool InGame::renderOverlay(video::Frame& out, int hour, int minute, int second) const {
    if (pickerOpen_) {
        gui::SlotPickerView view;
        view.slot = slots_.current();
        if (actions_.backgroundStateFiles) {
            view.exists = pickerPreview_.exists;
            view.newest = pickerPreview_.newest;
            view.loading = pickerRead_.running();
        } else {
            const int first = view.slot / 10 * 10;
            for (int i = 0; i < 10; ++i)
                view.exists[static_cast<std::size_t>(i)] = slots_.exists(first + i);
            const int newest = slots_.newestOnLevel(view.slot);
            view.newest = newest >= 0 ? newest - first : -1;
        }
        view.cursorWhite = pickerWhite_;
        view.thumbnail = &pickerPreview_.thumbnail;
        gui::renderSlotPicker(out, view);
        return true;
    }
    gui::Osd::Options o;
    o.smallText = settings_.options.smallMessages;
    o.transparent = settings_.options.transparentMessages;
    o.showFps = fpsOn_;
    o.fps = lastFps_;
    const double coreFps = session_.loaded() ? session_.avInfo().timing.fps : 60.0;
    o.fpsTarget = static_cast<unsigned>(std::lround(coreFps / plan_.drawsPerFrame));
    o.showClock = settings_.options.showClock;
    o.twelveHour = settings_.options.twelveHourClock;
    o.clockBox = settings_.options.clockBox;
    o.hour = hour;
    o.minute = minute;
    o.second = second;
    const bool drawn = osd_.render(out, o);
    if (showMovieCounter_ && session_.movieMode() != emu::MovieMode::Inactive) {
        gui::osd::text5(out, 32, 16, std::to_string(session_.movieFrame()));
        return true;
    }
    return drawn;
}

// showinfogui: ZSNES's four lines of SNES header details, with what retroZ knows instead.
std::array<std::string, 4> InGame::romInfo() const {
    const auto& content = session_.content();
    std::string name;
    if (system_ && system_->id == systems::SystemId::SNES) {
        name = content.data.empty() ? gui::snesHeaderName(content.sourcePath)
                                    : gui::snesHeaderName(content.data);
    }
    if (name.empty()) name = platform::pathToUtf8(systems::gameName(rom_));
    name = upper(name).substr(0, 21);

    std::uint32_t crc = MZ_CRC32_INIT;
    if (!content.data.empty()) {
        crc = static_cast<std::uint32_t>(mz_crc32(crc, content.data.data(), content.data.size()));
    } else {
        std::error_code ec;
        const auto size = fs::file_size(content.corePath, ec);
        if (!ec && size <= std::uintmax_t{64} * 1024 * 1024) {
            if (const auto bytes = file::readAll(content.corePath)) {
                crc = static_cast<std::uint32_t>(mz_crc32(crc, bytes->data(), bytes->size()));
            }
        }
    }
    const auto* core = session_.coreInfo();
    const bool pal = session_.avInfo().timing.fps < 55.0;
    const std::string type = system_ ? upper(std::string(system_->key)) : std::string{};
    return {std::format("{:<26}TYPE: {}", name, type),
            upper(std::format("CORE: {} {}", core ? core->name : "", core ? core->version : ""))
                .substr(0, 40),
            std::format("VIDEO: {:<19}CRC32: {:08X}", pal ? "PAL" : "NTSC", crc), std::string{}};
}

} // namespace retroz
