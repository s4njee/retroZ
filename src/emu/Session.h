#pragma once

#include "emu/Content.h"
#include "emu/InputSource.h"
#include "emu/Sram.h"
#include "libretro/CoreHost.h"
#include "libretro/CoreOptions.h"
#include "util/Hash.h"
#include "video/Frame.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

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
                     const std::filesystem::path& contentPath);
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
    const CoreInfo* coreInfo() const { return core_ ? &core_->info() : nullptr; }
    const Content& content() const { return content_; }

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
    std::string systemDirUtf8_;
    std::string saveDirUtf8_;

    std::unique_ptr<CoreHost> core_;
    Content content_;
    std::string contentPathUtf8_;
    CoreOptions options_;
    std::map<std::string, std::string, std::less<>> optionOverrides_;
    Sram sram_;

    void applyOptionOverrides();

    retro_system_av_info avInfo_{};
    video::PixelFormat pixelFormat_ = video::PixelFormat::RGB1555;
    video::Frame frame_;
    bool frameUpdated_ = false;
    std::uint64_t frameCount_ = 0;
    Fnv1a64 audioHash_;

    InputSource* input_ = nullptr;
    std::chrono::steady_clock::time_point lastAutosave_{};
    std::set<unsigned> reportedUnhandled_;
};

} // namespace retroz::emu
