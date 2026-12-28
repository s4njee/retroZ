#pragma once

#include <libretro.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace retroz {

// Receives the core's callbacks. Implemented by emu::Session.
class CoreListener {
public:
    virtual ~CoreListener() = default;
    virtual bool onEnvironment(unsigned cmd, void* data) = 0;
    virtual void onVideoRefresh(const void* data, unsigned width, unsigned height,
                                std::size_t pitch) = 0;
    virtual std::size_t onAudioBatch(const std::int16_t* data, std::size_t frames) = 0;
    virtual void onInputPoll() = 0;
    virtual std::int16_t onInputState(unsigned port, unsigned device, unsigned index,
                                      unsigned id) = 0;
};

// The full libretro core API, bound from a shared library.
struct CoreApi {
    void (*init)(void) = nullptr;
    void (*deinit)(void) = nullptr;
    unsigned (*api_version)(void) = nullptr;
    void (*get_system_info)(retro_system_info*) = nullptr;
    void (*get_system_av_info)(retro_system_av_info*) = nullptr;
    void (*set_environment)(retro_environment_t) = nullptr;
    void (*set_video_refresh)(retro_video_refresh_t) = nullptr;
    void (*set_audio_sample)(retro_audio_sample_t) = nullptr;
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
    void (*set_input_poll)(retro_input_poll_t) = nullptr;
    void (*set_input_state)(retro_input_state_t) = nullptr;
    void (*set_controller_port_device)(unsigned, unsigned) = nullptr;
    void (*reset)(void) = nullptr;
    void (*run)(void) = nullptr;
    std::size_t (*serialize_size)(void) = nullptr;
    bool (*serialize)(void*, std::size_t) = nullptr;
    bool (*unserialize)(const void*, std::size_t) = nullptr;
    void (*cheat_reset)(void) = nullptr;
    void (*cheat_set)(unsigned, bool, const char*) = nullptr;
    bool (*load_game)(const retro_game_info*) = nullptr;
    bool (*load_game_special)(unsigned, const retro_game_info*, std::size_t) = nullptr;
    void (*unload_game)(void) = nullptr;
    unsigned (*get_region)(void) = nullptr;
    void* (*get_memory_data)(unsigned) = nullptr;
    std::size_t (*get_memory_size)(unsigned) = nullptr;
};

// Copied out of retro_system_info so it stays valid regardless of what the core does.
struct CoreInfo {
    std::string name;
    std::string version;
    std::string validExtensions; // "sfc|smc|..."
    bool needFullpath = false;
    bool blockExtract = false;
};

// Owns one loaded libretro core: the shared library, its bound symbols and its lifecycle
// (retro_init ... retro_deinit). Only one CoreHost may be active per process, because libretro
// callbacks are plain C function pointers without a user-data argument.
//
// Cemu can't be started again in the same process after retro_deinit, which gives up its memory
// for good, unless the library leaves the process as well, and macOS never lets go of one with
// thread-local variables. It is therefore kept initialized when its host goes, and the next
// CoreHost opened for it takes it over.
class CoreHost {
public:
    CoreHost(const CoreHost&) = delete;
    CoreHost& operator=(const CoreHost&) = delete;
    ~CoreHost();

    // Loads the library, binds every symbol and checks the API version. Does not call
    // retro_init. On failure returns nullptr and sets `error`.
    static std::unique_ptr<CoreHost> open(const std::filesystem::path& path, std::string& error);

    // Shuts down the cores that were kept initialized. Call before the process ends.
    static void closeKept();

    const CoreInfo& info() const { return info_; }
    const CoreApi& api() const { return api_; }
    const std::filesystem::path& path() const { return path_; }

    // Installs callbacks forwarding to `listener`, then calls retro_init.
    // Fails if another CoreHost is already initialized.
    bool init(CoreListener& listener, std::string& error);
    bool initialized() const { return initialized_; }

    // Unloads the game if loaded, then calls retro_deinit. Safe to call repeatedly.
    void deinit();

    bool loadGame(const retro_game_info* game);
    // retro_load_game_special: a subsystem's files, one entry each.
    bool loadGameSpecial(unsigned type, const retro_game_info* games, std::size_t count);
    void unloadGame();
    bool gameLoaded() const { return gameLoaded_; }

private:
    CoreHost() = default;
    static std::vector<std::unique_ptr<CoreHost>>& kept();
    // Stops receiving callbacks from a core that stays initialized.
    void detach();

    std::filesystem::path path_;
    void* library_ = nullptr;
    CoreApi api_;
    CoreInfo info_;
    CoreListener* listener_ = nullptr;
    bool initialized_ = false;
    bool started_ = false; // retro_init was called, and retro_deinit wasn't
    bool gameLoaded_ = false;

    friend struct CoreTrampolines;
};

} // namespace retroz
