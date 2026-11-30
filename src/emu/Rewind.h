// ZSNES 1.51's rewind (zstate.c BackupCVFrame / RestoreCVFrame, cpu/execute.asm UpdateRewind):
// a ring of states taken every RewindFrames fifths of a second. Each rewind restores the newest
// one; rewinding again within that interval goes one further back.
#pragma once

#include <cstdint>
#include <vector>

namespace retroz::emu {

class Session;

class Rewind {
public:
    // SAVE OPTIONS > REWIND STATES (0 turns rewind off) and the interval in frames
    // (ActualRewindFrames: RewindFrames * 12, or * 10 for PAL games).
    void configure(int states, int intervalFrames);
    // Forgets every state (a new game, a loaded savestate, a reset).
    void clear();
    bool enabled() const { return !ring_.empty(); }
    int stored() const;

    // UpdateRewind, after each emulated frame: takes a state when the timer runs out.
    void frame(Session& session);
    // RestoreCVFrame. Returns whether a state was restored.
    bool rewind(Session& session);

private:
    void backup(Session& session);

    std::vector<std::vector<std::uint8_t>> ring_; // StateBackup, AllocatedRewindStates long
    int interval_ = 1;
    int latest_ = 0;   // LatestRewindPos
    int earliest_ = 0; // EarliestRewindPos
    bool passed_ = false;
    int timer_ = 1;       // RewindTimer
    int doubleTimer_ = 1; // DblRewTimer
};

} // namespace retroz::emu
