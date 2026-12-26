#pragma once

#include "emu/CheatMemory.h"
#include "emu/Content.h"
#include "emu/Controllers.h"
#include "emu/HwRender.h"
#include "emu/InputSource.h"
#include "emu/Sram.h"
#include "emu/Subsystem.h"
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
    // ENABLE IPS AUTO-PATCHING: apply an IPS, UPS or BPS patch found for the game (from the next
    // load on).
    void setAutoPatch(bool on) { autoPatch_ = on; }
    ~Session() override;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Loads `corePath` and starts `contentPath` with it. Returns an error message, empty on
    // success. Any previously loaded game is unloaded first (saving its SRAM).
    std::string load(const std::filesystem::path& corePath,
                     const std::filesystem::path& contentPath,
                     const ContentSelection* selection = nullptr, bool coreOverride = false);
    // Starts the core's subsystem named `ident` (SET_SUBSYSTEM_INFO) with a file for each of its
    // ROMs, in its order. An empty or missing path leaves an optional ROM out. Each ROM's own
    // save memory goes where that game's saves go when it is played alone.
    std::string loadSubsystem(const std::filesystem::path& corePath, std::string_view ident,
                              std::span<const std::filesystem::path> contentPaths);
    // The loaded core's subsystems, empty if it has none.
    const std::vector<Subsystem>& subsystems() const { return subsystems_; }
    void unload();
    bool loaded() const { return core_ && core_->gameLoaded(); }

    void runFrame();
    void reset();

    // --- Output ---------------------------------------------------------------------------
    // The last frame, turned upright (SET_ROTATION). For a hardware-rendered core it is read back
    // from the GPU on demand.
    const video::Frame& frame() const;
    // Whether the last frame came from the core's GL framebuffer (it's then in the
    // HwRenderHost's texture, not frame()).
    bool hardwareFrame() const { return hwFrame_; }
    // The last frame's size, without reading a hardware frame back.
    std::pair<unsigned, unsigned> frameSize() const {
        return hwFrame_ ? std::pair{hwWidth_, hwHeight_} : std::pair{frame_.width, frame_.height};
    }
    bool hardwareRendered() const { return hwActive_; }
    // Where hardware-rendering cores get their context; null runs software cores only.
    void setHwRenderHost(HwRenderHost* host) { hwHost_ = host; }
    bool takeFrameUpdated() { return std::exchange(frameUpdated_, false); }
    video::PixelFormat pixelFormat() const { return pixelFormat_; }
    const retro_system_av_info& avInfo() const { return avInfo_; }
    double aspectRatio() const; // display aspect of the current geometry, upright
    // The core's nominal picture size (base_width x base_height), upright.
    std::pair<unsigned, unsigned> baseSize() const;
    // Counter-clockwise quarter turns the core asked for (SET_ROTATION), 0-3.
    unsigned rotation() const { return rotation_; }
    std::uint64_t frameCount() const { return frameCount_; }

    // Hashes of everything the core produced, for headless determinism checks.
    const Fnv1a64& audioHash() const { return audioHash_; }
    std::string frameHash() const;

    // Called for every audio batch. May be empty (audio discarded).
    std::function<void(const std::int16_t*, std::size_t frames)> audioSink;
    // Called when the core changes its sample rate (SET_SYSTEM_AV_INFO).
    std::function<void()> onSampleRateChanged;

    void setInput(InputSource* input) { input_ = input; }
    std::string_view inputLabel(unsigned port, unsigned button) const;
    // The core's name for a stick axis (RETRO_DEVICE_INDEX_ANALOG_LEFT/RIGHT, _X/_Y).
    std::string_view analogLabel(unsigned port, unsigned index, unsigned id) const;

    // The devices the core lets `port` use (deviceChoices of its SET_CONTROLLER_INFO list),
    // empty when it lists none.
    std::vector<ControllerType> deviceChoices(unsigned port) const;
    // How many ports get a device set: those the core lists, at least two.
    unsigned devicePorts() const;
    // Tells the core `port` has `device`, or what resolvePortDevice puts in its place, unless it
    // has that already.
    void setPortDevice(unsigned port, unsigned device);
    // The device `port` was last set to (RETRO_DEVICE_JOYPAD before any).
    unsigned portDevice(unsigned port) const;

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
    // retro_serialize_size(), called in the core's GL context; 0 without states.
    std::size_t stateSize() const;
    // The core's RETRO_SERIALIZATION_QUIRK_* flags (SET_SERIALIZATION_QUIRKS).
    std::uint64_t serializationQuirks() const { return quirks_; }

    // What GET_TARGET_REFRESH_RATE and GET_TARGET_SAMPLE_RATE answer: the display's refresh
    // rate and the audio device's sample rate. 0 means unknown, and the core is told so.
    double targetRefreshRate = 0;
    unsigned targetSampleRate = 0;
    // The core's state (retro_serialize). Returns an error message, empty on success.
    std::string serializeState(std::vector<std::uint8_t>& out) const;
    // Restores a state (retro_unserialize). With `keepSram`, the battery save in memory is put
    // back afterwards (SAVE OPTIONS > LOAD SRAM WITH STATE off). Returns an error message.
    std::string unserializeState(std::span<const std::uint8_t> data, bool keepSram);
    // retro_cheat_reset, then retro_cheat_set for each enabled code in order.
    void applyCheats(std::span<const std::string> enabledCodes);
    // A core memory region (RETRO_MEMORY_*), empty if the core has none.
    std::span<std::uint8_t> memory(unsigned id) const;
    // The core's memory map (SET_MEMORY_MAPS), empty if it gave none.
    const std::vector<MemoryDescriptor>& memoryMaps() const { return memoryMaps_; }
    // The RAM CHEAT SEARCH and RAM cheats use; empty without a game.
    CheatMemory cheatMemory() const;
    // Multi-disc games (SET_DISK_CONTROL_INTERFACE / _EXT). discCount() is 0 when the core
    // offers no disc control.
    unsigned discCount() const;
    unsigned discIndex() const;
    bool trayOpen() const;
    bool setTrayOpen(bool open) const;
    bool insertDisc(unsigned index) const;
    // The disc's label or file name (the _EXT interface), or "DISC n".
    std::string discLabel(unsigned index) const;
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
    bool autoPatch_ = false;
    bool fastForwarding_ = false;
    std::string systemDirUtf8_;
    std::string saveDirUtf8_;
    std::string coreAssetsDirUtf8_; // the loaded core's directory

    std::unique_ptr<CoreHost> core_;
    Content content_;
    std::vector<Content> extraContents_; // a subsystem's other ROMs
    std::vector<Subsystem> subsystems_;
    const systems::System* system_ = nullptr;
    std::vector<std::string> contentPathsUtf8_;
    CoreOptions options_;
    std::map<std::string, std::string> optionOverrides_;
    Sram sram_;
    std::vector<Sram> subsystemSram_; // the save memory a subsystem's ROMs list

    std::string start(const std::filesystem::path& corePath,
                      std::span<const std::filesystem::path> contentPaths, std::string_view ident,
                      const ContentSelection* selection, bool coreOverride);
    std::string openSubsystemContent(const Subsystem& subsystem,
                                     std::span<const std::filesystem::path> paths);
    void attachSubsystemSaves(const Subsystem& subsystem);
    std::string saveAllSram();

    void applyOptionOverrides();
    void updateTiming(retro_system_timing timing);

    retro_system_av_info avInfo_{};
    bool refreshDolphinTiming_ = false;
    video::PixelFormat pixelFormat_ = video::PixelFormat::RGB1555;
    unsigned rotation_ = 0;
    video::Frame unrotated_; // the core's frame before turning it, kept to reuse its memory
    mutable video::Frame frame_;
    bool frameUpdated_ = false;

    // SET_HW_RENDER.
    HwRenderHost* hwHost_ = nullptr;
    retro_hw_render_callback hwRequest_{};
    bool hwRequested_ = false; // asked for during load
    bool hwActive_ = false;    // context made and reset
    bool hwFrame_ = false;     // the last frame is in the GL framebuffer
    mutable bool hwStale_ = false;
    unsigned hwWidth_ = 0, hwHeight_ = 0;
    // Runs `f` with the core's GL context current, when it has one.
    template <typename F>
    decltype(auto) inCoreContext(F&& f) const {
        if (hwActive_) hwHost_->makeCoreCurrent();
        struct Restore {
            const Session* s;
            ~Restore() {
                if (s->hwActive_) s->hwHost_->makeFrontendCurrent();
            }
        } restore{this};
        return f();
    }
    static std::uintptr_t hwFramebuffer();
    static retro_proc_address_t hwProcAddress(const char* symbol);
    std::uint64_t frameCount_ = 0;
    Fnv1a64 audioHash_;

    InputSource* input_ = nullptr;
    std::map<unsigned, std::array<std::string, 16>> inputLabels_;
    std::map<unsigned, std::array<std::string, 4>> analogLabels_; // [index * 2 + id]
    std::vector<std::vector<ControllerType>> controllerInfo_;
    static constexpr unsigned kNoDevice = ~0U;
    std::array<unsigned, 8> portDevices_ = filledPorts();
    static constexpr std::array<unsigned, 8> filledPorts() {
        std::array<unsigned, 8> a{};
        a.fill(kNoDevice);
        return a;
    }
    std::vector<MemoryDescriptor> memoryMaps_;
    std::uint64_t quirks_ = 0;
    std::string lastStatus_;                 // the core's last SET_MESSAGE_EXT status line
    retro_disk_control_ext_callback disc_{}; // the plain interface fills the common fields
    std::chrono::steady_clock::time_point lastAutosave_{};
    std::set<unsigned> reportedUnhandled_;
};

} // namespace retroz::emu
