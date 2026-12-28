#include "libretro/CoreHost.h"

#include "platform/Platform.h"
#include "util/Log.h"

#include <SDL3/SDL_loadso.h>

#include <algorithm>
#include <format>
#include <utility>

namespace retroz {

namespace {
CoreHost* g_active = nullptr; // the initialized host receiving callbacks

bool startsOnlyOnce(const CoreInfo& info) { return info.name == "Cemu"; }
} // namespace

// Static C callbacks handed to the core; they forward to the active host's listener.
struct CoreTrampolines {
    static CoreListener* listener() { return g_active ? g_active->listener_ : nullptr; }

    static bool environment(unsigned cmd, void* data) {
        auto* l = listener();
        return l ? l->onEnvironment(cmd, data) : false;
    }
    static void videoRefresh(const void* data, unsigned width, unsigned height, std::size_t pitch) {
        if (auto* l = listener()) l->onVideoRefresh(data, width, height, pitch);
    }
    static void audioSample(std::int16_t left, std::int16_t right) {
        const std::int16_t frame[2] = {left, right};
        if (auto* l = listener()) l->onAudioBatch(frame, 1);
    }
    static std::size_t audioBatch(const std::int16_t* data, std::size_t frames) {
        auto* l = listener();
        return l ? l->onAudioBatch(data, frames) : frames;
    }
    static void inputPoll() {
        if (auto* l = listener()) l->onInputPoll();
    }
    static std::int16_t inputState(unsigned port, unsigned device, unsigned index, unsigned id) {
        auto* l = listener();
        return l ? l->onInputState(port, device, index, id) : 0;
    }
};

std::vector<std::unique_ptr<CoreHost>>& CoreHost::kept() {
    // Never destroyed: a host destroyed at exit would put itself back in here.
    static auto& hosts = *new std::vector<std::unique_ptr<CoreHost>>;
    return hosts;
}

void CoreHost::closeKept() {
    for (auto& host : std::exchange(kept(), {})) {
        host->api_.deinit();
        host->started_ = false;
    }
}

std::unique_ptr<CoreHost> CoreHost::open(const std::filesystem::path& path, std::string& error) {
    const auto same = std::ranges::find_if(kept(), [&](const auto& h) { return h->path_ == path; });
    if (same != kept().end()) {
        auto host = std::move(*same);
        kept().erase(same);
        log::info("Core: {} {}, still loaded", host->info_.name, host->info_.version);
        return host;
    }
    const std::string pathUtf8 = platform::pathToUtf8(path);
    std::unique_ptr<CoreHost> host(new CoreHost());
    host->path_ = path;
    host->library_ = SDL_LoadObject(pathUtf8.c_str());
    if (!host->library_) {
        error = std::format("Cannot load core {}: {}", pathUtf8, SDL_GetError());
        return nullptr;
    }

    std::string missing;
    auto bind = [&](auto& fn, const char* name) {
        SDL_FunctionPointer p =
            SDL_LoadFunction(static_cast<SDL_SharedObject*>(host->library_), name);
        if (!p) {
            if (!missing.empty()) missing += ", ";
            missing += name;
            return;
        }
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(p);
    };

    CoreApi& a = host->api_;
    bind(a.init, "retro_init");
    bind(a.deinit, "retro_deinit");
    bind(a.api_version, "retro_api_version");
    bind(a.get_system_info, "retro_get_system_info");
    bind(a.get_system_av_info, "retro_get_system_av_info");
    bind(a.set_environment, "retro_set_environment");
    bind(a.set_video_refresh, "retro_set_video_refresh");
    bind(a.set_audio_sample, "retro_set_audio_sample");
    bind(a.set_audio_sample_batch, "retro_set_audio_sample_batch");
    bind(a.set_input_poll, "retro_set_input_poll");
    bind(a.set_input_state, "retro_set_input_state");
    bind(a.set_controller_port_device, "retro_set_controller_port_device");
    bind(a.reset, "retro_reset");
    bind(a.run, "retro_run");
    bind(a.serialize_size, "retro_serialize_size");
    bind(a.serialize, "retro_serialize");
    bind(a.unserialize, "retro_unserialize");
    bind(a.cheat_reset, "retro_cheat_reset");
    bind(a.cheat_set, "retro_cheat_set");
    bind(a.load_game, "retro_load_game");
    bind(a.load_game_special, "retro_load_game_special");
    bind(a.unload_game, "retro_unload_game");
    bind(a.get_region, "retro_get_region");
    bind(a.get_memory_data, "retro_get_memory_data");
    bind(a.get_memory_size, "retro_get_memory_size");

    if (!missing.empty()) {
        error = std::format("{} is not a valid libretro core (missing: {})", pathUtf8, missing);
        return nullptr; // destructor unloads the library
    }

    const unsigned version = a.api_version();
    if (version != RETRO_API_VERSION) {
        error = std::format("Core {} uses libretro API version {}, retroZ supports {}", pathUtf8,
                            version, RETRO_API_VERSION);
        return nullptr;
    }

    retro_system_info sys{};
    a.get_system_info(&sys);
    host->info_.name = sys.library_name ? sys.library_name : "unknown";
    host->info_.version = sys.library_version ? sys.library_version : "";
    host->info_.validExtensions = sys.valid_extensions ? sys.valid_extensions : "";
    host->info_.needFullpath = sys.need_fullpath;
    host->info_.blockExtract = sys.block_extract;

    log::info("Core: {} {} ({})", host->info_.name, host->info_.version, pathUtf8);
    log::debug("Core extensions: {}, need_fullpath={}", host->info_.validExtensions,
               host->info_.needFullpath);
    return host;
}

CoreHost::~CoreHost() {
    if (started_ && startsOnlyOnce(info_)) {
        unloadGame();
        detach();
        std::unique_ptr<CoreHost> host(new CoreHost());
        host->path_ = std::move(path_);
        host->library_ = std::exchange(library_, nullptr);
        host->api_ = api_;
        host->info_ = std::move(info_);
        host->started_ = std::exchange(started_, false);
        kept().push_back(std::move(host));
        return;
    }
    deinit();
    if (library_) SDL_UnloadObject(static_cast<SDL_SharedObject*>(library_));
}

bool CoreHost::init(CoreListener& listener, std::string& error) {
    if (initialized_) return true;
    if (g_active && g_active != this) {
        error = "another core is already running";
        return false;
    }
    g_active = this;
    listener_ = &listener;

    // retro_set_environment must come first: cores query the frontend from inside it.
    api_.set_environment(&CoreTrampolines::environment);
    // Mesen creates its renderer, audio sink and input manager in retro_init().
    if (!started_) api_.init();
    started_ = true;
    api_.set_video_refresh(&CoreTrampolines::videoRefresh);
    api_.set_audio_sample(&CoreTrampolines::audioSample);
    api_.set_audio_sample_batch(&CoreTrampolines::audioBatch);
    api_.set_input_poll(&CoreTrampolines::inputPoll);
    api_.set_input_state(&CoreTrampolines::inputState);
    initialized_ = true;
    return true;
}

void CoreHost::deinit() {
    if (!initialized_) return;
    unloadGame();
    api_.deinit();
    started_ = false;
    detach();
}

void CoreHost::detach() {
    initialized_ = false;
    listener_ = nullptr;
    if (g_active == this) g_active = nullptr;
}

bool CoreHost::loadGame(const retro_game_info* game) {
    if (!initialized_ || gameLoaded_) return false;
    gameLoaded_ = api_.load_game(game);
    return gameLoaded_;
}

bool CoreHost::loadGameSpecial(unsigned type, const retro_game_info* games, std::size_t count) {
    if (!initialized_ || gameLoaded_) return false;
    gameLoaded_ = api_.load_game_special(type, games, count);
    return gameLoaded_;
}

void CoreHost::unloadGame() {
    if (!gameLoaded_) return;
    api_.unload_game();
    gameLoaded_ = false;
}

} // namespace retroz
