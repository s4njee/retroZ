#pragma once

#include "emu/CheatMemory.h"
#include "emu/Content.h"
#include "emu/ContentInfo.h"
#include "emu/Controllers.h"
#include "emu/HwRender.h"
#include "emu/InputSource.h"
#include "emu/Microphone.h"
#include "emu/Movie.h"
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
#include <future>
#include <map>
#include <memory>
#include <optional>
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

// How full the frontend's sound queue is (SET_AUDIO_BUFFER_STATUS_CALLBACK). A core may skip
// drawing frames when `underrunLikely`.
struct AudioBufferStatus {
    bool active = false;    // sound is playing
    unsigned occupancy = 0; // percent; 50 is the usual level
    bool underrunLikely = false;
};

// What a savestate is for (GET_SAVESTATE_CONTEXT).
enum class StateUse {
    Disk,     // may be loaded by another run, or on another computer
    Rewind,   // stays in memory, for this run of the core only
    Rollback, // same instance, with netplay frame timing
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
                     const ContentSelection* selection = nullptr, bool coreOverride = false,
                     const SidecarPatches* sidecars = nullptr);
    // Starts the core's subsystem named `ident` (SET_SUBSYSTEM_INFO) with a file for each of its
    // ROMs, in its order. An empty or missing path leaves an optional ROM out. Each ROM's own
    // save memory goes where that game's saves go when it is played alone.
    std::string loadSubsystem(const std::filesystem::path& corePath, std::string_view ident,
                              std::span<const std::filesystem::path> contentPaths,
                              const ContentSelection* selection = nullptr);
    // The loaded core's subsystems, empty if it has none.
    const std::vector<Subsystem>& subsystems() const { return subsystems_; }
    // Unloads the core and returns any error saving its battery data.
    std::string unload();
    bool loaded() const { return core_ && core_->gameLoaded(); }

    // `elapsedUsec` is the time since the last frame, for cores that pace themselves by it
    // (SET_FRAME_TIME_CALLBACK). Without it they get one frame's nominal time: at any speed but
    // normal, and wherever runs must be repeatable.
    void runFrame(std::optional<std::int64_t> elapsedUsec = std::nullopt);
    void reset();
    void runNetplayFrame(const std::array<std::uint16_t, 2>& pads, bool replay);
    std::optional<std::uint64_t> contentChecksum() const;
    bool netplayActive() const { return netplayActive_; }
    void setNetplayActive(bool active) { netplayActive_ = active; }

    // --- Output ---------------------------------------------------------------------------
    // The last frame, turned upright (SET_ROTATION). For a hardware-rendered core it is read back
    // from the GPU on demand.
    const video::Frame& frame() const;
    // Software frames as supplied by the core, before any display rotation.
    const video::Frame& unrotatedFrame() const { return rotation_ == 0 ? frame_ : unrotated_; }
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
    // The sound queue's state, asked for before each frame if the core wants it.
    std::function<AudioBufferStatus()> audioStatus;
    // The least latency the core asked for in milliseconds (SET_MINIMUM_AUDIO_LATENCY), 0 for
    // none, and a call when that changes.
    unsigned minimumAudioLatency() const { return minimumAudioLatency_; }
    std::function<void()> onAudioLatencyChanged;
    // Sound output stopped or started again, for a core that makes its sound when asked
    // (SET_AUDIO_CALLBACK). The core's microphones stop and start with it.
    void setAudioActive(bool active);
    // Makes the microphones a core opens (GET_MICROPHONE_INTERFACE). Without it the core is told
    // there is no microphone support.
    MicrophoneFactory openMicrophone;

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

    // Whether the core wants key events (SET_KEYBOARD_CALLBACK).
    bool wantsKeys() const { return keyboard_.callback != nullptr; }
    // A key went down or up: a RETROK_* key, the character it types (UTF-32, 0 for none) and
    // RETROKMOD_* flags. The release of a key the core never saw pressed is dropped.
    void keyEvent(bool down, unsigned key, std::uint32_t character, std::uint16_t modifiers);
    // Releases every key the core saw go down (the GUI opens, GAME FOCUS ends).
    void releaseKeys();

    // --- Saves ----------------------------------------------------------------------------
    // Writes SRAM if it changed and at least `interval` passed since the last check.
    void autosave(std::chrono::steady_clock::time_point now,
                  std::chrono::seconds interval = std::chrono::seconds(30),
                  bool background = false);
    std::string saveSram();        // immediately, if changed
    std::string requestSramSave(); // snapshots changed banks if a write is not already pending
    bool sramSavePending() const { return sramWrite_.valid(); }
    std::optional<std::string> pollSramSave();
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
    std::string serializeState(std::vector<std::uint8_t>& out, StateUse use = StateUse::Disk) const;
    // Restores a state (retro_unserialize). With `keepSram`, the battery save in memory is put
    // back afterwards (SAVE OPTIONS > LOAD SRAM WITH STATE off). Returns an error message.
    std::string unserializeState(std::span<const std::uint8_t> data, bool keepSram,
                                 StateUse use = StateUse::Disk);
    // Movies use a full starting state and the inputs handed to the core on each frame.
    MovieMode movieMode() const { return movie_.mode(); }
    std::uint32_t movieFrame() const { return movie_.frame(); }
    std::string recordMovie(const std::filesystem::path& path);
    std::string playMovie(const std::filesystem::path& path, std::string& warning);
    std::string stopMovie();
    std::string movieChapter(MovieChapter action);
    std::function<void(std::string_view)> onMovieFinished;
    std::function<void()> onFrame;
    void setCaptureActive(bool active) { captureActive_ = active; }
    // retro_cheat_reset, then retro_cheat_set for each enabled code in order. Dolphin gets them
    // another way, once its game has started (emu/DolphinCheats.h).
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
    // How frames are being run, for GET_THROTTLE_STATE and GET_FASTFORWARDING: a
    // RETRO_THROTTLE_* mode and the speed aimed for, as a multiple of the core's own (0 when
    // there is none).
    void setThrottle(unsigned mode, double speed) { throttle_ = {mode, speed}; }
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
    Movie movie_;
    std::vector<std::uint8_t> movieSram_;
    bool captureActive_ = false;
    bool movieOptionsUpdated_ = false;
    SessionDirs dirs_;
    bool netplayActive_ = false;
    bool netplayReplay_ = false;
    const std::array<std::uint16_t, 2>* netplayPads_ = nullptr;
    bool sramWritable_ = true;
    bool autoPatch_ = false;
    struct Throttle {
        unsigned mode = RETRO_THROTTLE_NONE;
        double speed = 1.0;
    } throttle_;
    std::string systemDirUtf8_;
    std::filesystem::path temporarySaves_;
    std::string saveDirUtf8_;
    std::string coreAssetsDirUtf8_; // the loaded core's directory

    std::unique_ptr<CoreHost> core_;
    Content content_;
    std::vector<std::uint8_t> snesHeaderBuffer_; // temporary cartridge storage kept until unload
    std::vector<Content> extraContents_;         // a subsystem's other ROMs
    std::vector<Subsystem> subsystems_;
    std::vector<ContentOverride> contentOverrides_;
    GameInfoExt gameInfoExt_; // while the core loads its game
    const systems::System* system_ = nullptr;
    std::vector<std::string> contentPathsUtf8_;
    CoreOptions options_;
    std::map<std::string, std::string> optionOverrides_;
    Sram sram_;
    std::vector<Sram> subsystemSram_; // the save memory a subsystem's ROMs list
    struct SramWrite {
        std::size_t bank;
        Sram::Snapshot snapshot;
        std::string error;
    };
    std::future<std::vector<SramWrite>> sramWrite_;

    std::string start(const std::filesystem::path& corePath,
                      std::span<const std::filesystem::path> contentPaths, std::string_view ident,
                      const ContentSelection* selection, bool coreOverride,
                      const SidecarPatches* sidecars = nullptr);
    std::string openSubsystemContent(const Subsystem& subsystem,
                                     std::span<const std::filesystem::path> paths,
                                     const ContentSelection* selection);
    std::string attachSubsystemSaves(const Subsystem& subsystem);
    std::string saveAllSram();
    std::string useTemporarySaves(const std::filesystem::path& saveDir);
    std::string finishSramSave();

    // Answers the calls about files, timing, sound and keys that cores can do without.
    // Returns nullopt for any other command.
    std::optional<bool> onServiceCall(unsigned cmd, void* data);
    void pullAudio();
    void syncAudioState();
    const Content& contentAt(std::size_t i) const {
        return i == 0 ? content_ : extraContents_[i - 1];
    }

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
    bool vulkan() const { return hwRequest_.context_type == RETRO_HW_CONTEXT_VULKAN; }
    static std::uintptr_t hwFramebuffer();
    static retro_proc_address_t hwProcAddress(const char* symbol);
    std::uint64_t frameCount_ = 0;
    Fnv1a64 audioHash_;

    // Callbacks the core registered; null when it didn't.
    retro_frame_time_callback frameTime_{};
    retro_audio_buffer_status_callback bufferStatus_{};
    retro_keyboard_callback keyboard_{};
    std::set<unsigned> keysDown_;
    retro_audio_callback audioCallback_{};
    bool audioActive_ = true;
    bool audioStateSent_ = false; // what the core was last told
    double audioDue_ = 0;         // frames of sound still to ask the core for
    unsigned minimumAudioLatency_ = 0;
    // Set while a state is saved or loaded for something other than the disk.
    mutable StateUse stateUse_ = StateUse::Disk;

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
    std::vector<std::string> dolphinCodes_; // the enabled codes, for Dolphin
    std::filesystem::path dolphinIni_;      // where they were written; empty until then
    bool dolphinCheatsPending_ = false;
    void applyDolphinCheats();
    std::uint64_t quirks_ = 0;
    std::string loadMessage_;                // the last message a core sent while loading
    std::string lastStatus_;                 // the core's last SET_MESSAGE_EXT status line
    retro_disk_control_ext_callback disc_{}; // the plain interface fills the common fields
    std::chrono::steady_clock::time_point lastAutosave_{};
    std::set<unsigned> reportedUnhandled_;
};

} // namespace retroz::emu
