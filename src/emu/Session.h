#pragma once

#include "emu/Content.h"
#include "emu/InputSource.h"
#include "emu/Sram.h"
#include "libretro/CoreHost.h"
#include "libretro/CoreOptions.h"
#include "util/Hash.h"
#include "video/Frame.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace retroz::emu {

struct SessionDirs {
    std::filesystem::path saves;  // .srm files (and savestates, from M5)
    std::filesystem::path system; // BIOS files, handed to cores as the system directory
    std::filesystem::path temp;   // extracted archive members
};

// One running game: a core, its content, and everything the core talks to.
// Owns the libretro environment implementation.
class Session final : public CoreListener {
public:
    explicit Session(SessionDirs dirs);
    // Where saves and BIOS files go from the next load on (SETUP PATHS).
    void setDirs(SessionDirs dirs);
    // DO NOT SAVE SRAM: when false, battery saves are loaded but never written.
    void setSramWritable(bool writable) { sramWritable_ = writable; }
    ~Session() override;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Loads `corePath` and starts `contentPath` with it. Returns an error message, empty on
    // success. Any previously loaded game is unloaded first (saving its SRAM).
    std::string load(const std::filesystem::path& corePath,
                     const std::filesystem::path& contentPath,
                     const ContentSelection* selection = nullptr, bool coreOverride = false);
    void unload();
    bool loaded() const { return core_ && core_->gameLoaded(); }

    void runFrame();
    void reset();

    // --- Output ---------------------------------------------------------------------------
    const video::Frame& frame() const { return frame_; }
    bool takeFrameUpdated() { return std::exchange(frameUpdated_, false); }
    video::PixelFormat pixelFormat() const { return pixelFormat_; }
    const retro_system_av_info& avInfo() const { return avInfo_; }
    double aspectRatio() const; // display aspect of the current geometry
    std::uint64_t frameCount() const { return frameCount_; }

    // Hashes of everything the core produced, for headless determinism checks.
    const Fnv1a64& audioHash() const { return audioHash_; }
    std::string frameHash() const;

    // Called for every audio batch. May be empty (audio discarded).
    std::function<void(const std::int16_t*, std::size_t frames)> audioSink;
    // Called when the core changes its timing or sample rate (SET_SYSTEM_AV_INFO).
    std::function<void()> onAvInfoChanged;

    void setInput(InputSource* input) { input_ = input; }
    std::string_view inputLabel(unsigned port, unsigned button) const;

    // --- Saves ----------------------------------------------------------------------------
    // Writes SRAM if it changed and at least `interval` passed since the last check.
    void autosave(std::chrono::steady_clock::time_point now,
                  std::chrono::seconds interval = std::chrono::seconds(30));
    std::string saveSram(); // immediately, if changed
    const std::filesystem::path& sramFile() const { return sram_.file(); }

    CoreOptions& options() { return options_; }
    // A value applied whenever the core declares its options -- including during load, before
    // retro_load_game -- so it survives reloads. (M3 persists these per core.)
    void setOptionOverride(std::string key, std::string value);
    // Resolved against the newly opened core, before it registers options or reads them.
    std::function<std::map<std::string, std::string>(const CoreInfo&)> loadOptions;
    const CoreInfo* coreInfo() const { return core_ ? &core_->info() : nullptr; }

    // --- Savestates, cheats and speed (M5) --------------------------------------------------
    // Whether the loaded core can save states (retro_serialize_size() > 0).
    bool supportsStates() const;
    // The core's state (retro_serialize). Returns an error message, empty on success.
    std::string serializeState(std::vector<std::uint8_t>& out) const;
    // Restores a state (retro_unserialize). With `keepSram`, the battery save in memory is put
    // back afterwards (SAVE OPTIONS > LOAD SRAM WITH STATE off). Returns an error message.
    std::string unserializeState(std::span<const std::uint8_t> data, bool keepSram);
    // retro_cheat_reset, then retro_cheat_set for each enabled code in order.
    void applyCheats(std::span<const std::string> enabledCodes);
    // A core memory region (RETRO_MEMORY_*), empty if the core has none.
    std::span<std::uint8_t> memory(unsigned id) const;
    // What GET_FASTFORWARDING reports.
    void setFastForwarding(bool on) { fastForwarding_ = on; }
    // A message the core wants shown (SET_MESSAGE), with how many frames to show it.
    std::function<void(std::string_view text, unsigned frames)> onMessage;
    const Content& content() const { return content_; }
    const systems::System* system() const { return system_; }

    // --- CoreListener ---------------------------------------------------------------------
    bool onEnvironment(unsigned cmd, void* data) override;
    void onVideoRefresh(const void* data, unsigned width, unsigned height,
                        std::size_t pitch) override;
    std::size_t onAudioBatch(const std::int16_t* data, std::size_t frames) override;
    void onInputPoll() override;
    std::int16_t onInputState(unsigned port, unsigned device, unsigned index, unsigned id) override;

private:
    SessionDirs dirs_;
    bool sramWritable_ = true;
    bool fastForwarding_ = false;
    std::string systemDirUtf8_;
    std::string saveDirUtf8_;

    std::unique_ptr<CoreHost> core_;
    Content content_;
    const systems::System* system_ = nullptr;
    std::string contentPathUtf8_;
    CoreOptions options_;
    std::map<std::string, std::string> optionOverrides_;
    Sram sram_;

    void applyOptionOverrides();

    retro_system_av_info avInfo_{};
    video::PixelFormat pixelFormat_ = video::PixelFormat::RGB1555;
    video::Frame frame_;
    bool frameUpdated_ = false;
    std::uint64_t frameCount_ = 0;
    Fnv1a64 audioHash_;

    InputSource* input_ = nullptr;
    std::map<unsigned, std::array<std::string, 16>> inputLabels_;
    std::chrono::steady_clock::time_point lastAutosave_{};
    std::set<unsigned> reportedUnhandled_;
};

} // namespace retroz::emu
