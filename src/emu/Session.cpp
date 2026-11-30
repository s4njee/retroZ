#include "emu/Session.h"

#include "platform/Platform.h"
#include "util/Log.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <format>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

// Compares environment commands without the EXPERIMENTAL flag, which cores set inconsistently.
constexpr unsigned envId(unsigned cmd) {
    return cmd & ~static_cast<unsigned>(RETRO_ENVIRONMENT_EXPERIMENTAL);
}

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void RETRO_CALLCONV coreLog(enum retro_log_level level, const char* fmt, ...) {
    char buffer[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    // Cores often send several lines in one message; log each so every line gets a prefix.
    std::string_view rest(buffer);
    while (!rest.empty()) {
        const auto newline = rest.find('\n');
        std::string_view line = rest.substr(0, newline);
        rest = newline == std::string_view::npos ? std::string_view{} : rest.substr(newline + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) continue;

        switch (level) {
        case RETRO_LOG_DEBUG: log::debug("[core] {}", line); break;
        case RETRO_LOG_INFO: log::info("[core] {}", line); break;
        case RETRO_LOG_WARN: log::warn("[core] {}", line); break;
        default: log::error("[core] {}", line); break;
        }
    }
}

} // namespace

Session::Session(SessionDirs dirs) { setDirs(std::move(dirs)); }

void Session::setDirs(SessionDirs dirs) {
    dirs_ = std::move(dirs);
    std::error_code ec;
    for (const auto& dir : {dirs_.saves, dirs_.system, dirs_.temp}) {
        if (!dir.empty()) fs::create_directories(dir, ec);
    }
    systemDirUtf8_ = platform::pathToUtf8(dirs_.system);
    saveDirUtf8_ = platform::pathToUtf8(dirs_.saves);
}

Session::~Session() { unload(); }

std::string Session::load(const fs::path& corePath, const fs::path& contentPath,
                          const ContentSelection* selection, bool coreOverride) {
    unload();

    std::string error;
    core_ = CoreHost::open(corePath, error);
    if (!core_) return error;

    const CoreInfo& info = core_->info();
    const auto extensions = splitExtensions(info.validExtensions);
    const auto accepts = [&](std::string_view ext) {
        return std::ranges::find(extensions, ext) != extensions.end();
    };
    if (selection && selection->zipIndex && coreOverride &&
        (accepts("zip") || (!accepts(selection->extension) &&
                            !accepts(systems::alternateExtension(selection->extension))))) {
        selection = nullptr;
    }
    const auto* system = selection ? selection->system : nullptr;
    const auto saveDir = system ? dirs_.saves / system->dataSubdirectory() : dirs_.saves;
    std::error_code ec;
    if (!saveDir.empty()) fs::create_directories(saveDir, ec);
    saveDirUtf8_ = platform::pathToUtf8(saveDir);

    pixelFormat_ = video::PixelFormat::RGB1555; // libretro's default until the core says otherwise
    options_ = CoreOptions{};
    if (loadOptions) optionOverrides_ = loadOptions(info);
    if (!core_->init(*this, error)) {
        unload();
        return error;
    }
    error = openContent(contentPath, accepts, info.needFullpath, dirs_.temp, content_, selection,
                        info.blockExtract);
    if (!error.empty()) {
        unload();
        return error;
    }

    contentPathUtf8_ = platform::pathToUtf8(content_.corePath);
    retro_game_info game{};
    game.path = contentPathUtf8_.c_str();
    game.data = content_.data.empty() ? nullptr : content_.data.data();
    game.size = content_.data.size();

    if (!core_->loadGame(&game)) {
        error = std::format("{} could not load {}", info.name, platform::pathToUtf8(contentPath));
        unload();
        return error;
    }

    system_ = system;
    core_->api().get_system_av_info(&avInfo_);
    for (unsigned port = 0; port < 2; ++port) {
        core_->api().set_controller_port_device(port, RETRO_DEVICE_JOYPAD);
    }

    // Name saves after what the user opened, so "game.zip" and "game.sfc" share a save.
    const fs::path sramFile = saveDir / content_.sourcePath.stem().concat(".srm");
    sram_.attach(core_->api().get_memory_data(RETRO_MEMORY_SAVE_RAM),
                 core_->api().get_memory_size(RETRO_MEMORY_SAVE_RAM), sramFile);
    sram_.load();
    lastAutosave_ = std::chrono::steady_clock::now();

    frameCount_ = 0;
    frameUpdated_ = false;
    frame_ = video::Frame{};
    audioHash_ = Fnv1a64{};

    const auto& g = avInfo_.geometry;
    log::info("Loaded {}{}: {}x{} (max {}x{}), aspect {:.3f}, {:.4f} fps, {:.1f} Hz audio",
              platform::pathToUtf8(content_.sourcePath),
              content_.fromArchive() ? " (" + content_.entryName + ")" : std::string(),
              g.base_width, g.base_height, g.max_width, g.max_height, aspectRatio(),
              avInfo_.timing.fps, avInfo_.timing.sample_rate);
    return {};
}

void Session::unload() {
    if (!core_) return;
    if (core_->gameLoaded() && sramWritable_) {
        if (auto err = sram_.save(); !err.empty()) log::error("Could not save SRAM: {}", err);
    }
    sram_.detach();
    core_.reset(); // unload game, deinit, close library
    releaseContent(content_);
    content_ = Content{};
    system_ = nullptr;
    inputLabels_.clear();
}

void Session::runFrame() {
    if (!loaded()) return;
    core_->api().run();
    ++frameCount_;
}

void Session::reset() {
    if (loaded()) core_->api().reset();
}

bool Session::supportsStates() const {
    return loaded() && core_->api().serialize_size && core_->api().serialize_size() > 0;
}

std::string Session::serializeState(std::vector<std::uint8_t>& out) const {
    if (!supportsStates()) return "The core doesn't support savestates";
    out.assign(core_->api().serialize_size(), 0);
    if (!core_->api().serialize(out.data(), out.size())) return "The core couldn't save its state";
    return {};
}

std::string Session::unserializeState(std::span<const std::uint8_t> data, bool keepSram) {
    if (!supportsStates()) return "The core doesn't support savestates";
    const auto sram = memory(RETRO_MEMORY_SAVE_RAM);
    std::vector<std::uint8_t> kept;
    if (keepSram) kept.assign(sram.begin(), sram.end());
    if (!core_->api().unserialize(data.data(), data.size())) {
        return "The core couldn't load the state";
    }
    if (keepSram && memory(RETRO_MEMORY_SAVE_RAM).size() == kept.size()) {
        std::ranges::copy(kept, memory(RETRO_MEMORY_SAVE_RAM).begin());
    }
    return {};
}

void Session::applyCheats(std::span<const std::string> enabledCodes) {
    if (!loaded() || !core_->api().cheat_reset || !core_->api().cheat_set) return;
    core_->api().cheat_reset();
    unsigned index = 0;
    for (const auto& code : enabledCodes) core_->api().cheat_set(index++, true, code.c_str());
}

std::span<std::uint8_t> Session::memory(unsigned id) const {
    if (!loaded() || !core_->api().get_memory_data || !core_->api().get_memory_size) return {};
    auto* data = static_cast<std::uint8_t*>(core_->api().get_memory_data(id));
    const std::size_t size = core_->api().get_memory_size(id);
    return data && size ? std::span(data, size) : std::span<std::uint8_t>{};
}

double Session::aspectRatio() const {
    const auto& g = avInfo_.geometry;
    if (g.aspect_ratio > 0.0f) return g.aspect_ratio;
    return g.base_height ? static_cast<double>(g.base_width) / g.base_height : 4.0 / 3.0;
}

std::string Session::frameHash() const {
    Fnv1a64 h;
    h.updateValue(frame_.width);
    h.updateValue(frame_.height);
    h.update(frame_.pixels.data(), frame_.pixels.size() * sizeof(std::uint32_t));
    return h.hex();
}

void Session::autosave(std::chrono::steady_clock::time_point now, std::chrono::seconds interval) {
    if (now - lastAutosave_ < interval || !sramWritable_) return;
    lastAutosave_ = now;
    if (auto err = sram_.save(); !err.empty()) log::error("Could not save SRAM: {}", err);
}

std::string Session::saveSram() { return sramWritable_ ? sram_.save() : std::string{}; }

void Session::setOptionOverride(std::string key, std::string value) {
    options_.set(key, value); // takes effect now if the core already declared it
    optionOverrides_[std::move(key)] = std::move(value);
}

void Session::applyOptionOverrides() {
    for (const auto& [key, value] : optionOverrides_) {
        if (options_.find(key) && !options_.set(key, value)) {
            log::warn("Core option {} has no value \"{}\"; using the default", key, value);
        }
    }
}

std::string_view Session::inputLabel(unsigned port, unsigned button) const {
    const auto labels = inputLabels_.find(port);
    if (labels == inputLabels_.end() || button >= labels->second.size()) return {};
    return labels->second[button];
}

// --- libretro callbacks ------------------------------------------------------------------

bool Session::onEnvironment(unsigned cmd, void* data) {
    switch (envId(cmd)) {
    case envId(RETRO_ENVIRONMENT_GET_LOG_INTERFACE):
        static_cast<retro_log_callback*>(data)->log = &coreLog;
        return true;

    case envId(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY):
        *static_cast<const char**>(data) = systemDirUtf8_.c_str();
        return true;

    case envId(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY):
        *static_cast<const char**>(data) = saveDirUtf8_.c_str();
        return true;

    case envId(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT): {
        switch (*static_cast<const retro_pixel_format*>(data)) {
        case RETRO_PIXEL_FORMAT_0RGB1555: pixelFormat_ = video::PixelFormat::RGB1555; break;
        case RETRO_PIXEL_FORMAT_XRGB8888: pixelFormat_ = video::PixelFormat::XRGB8888; break;
        case RETRO_PIXEL_FORMAT_RGB565: pixelFormat_ = video::PixelFormat::RGB565; break;
        default: return false;
        }
        log::debug("Core pixel format: {}", video::pixelFormatName(pixelFormat_));
        return true;
    }

    // --- Core options ---
    case envId(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION):
        *static_cast<unsigned*>(data) = 2;
        return true;
    case envId(RETRO_ENVIRONMENT_SET_VARIABLES):
        options_.setFromVariables(static_cast<const retro_variable*>(data));
        applyOptionOverrides();
        return true;
    case envId(RETRO_ENVIRONMENT_SET_CORE_OPTIONS):
        options_.setFromDefinitions(static_cast<const retro_core_option_definition*>(data));
        applyOptionOverrides();
        return true;
    case envId(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL):
        options_.setFromDefinitions(static_cast<const retro_core_options_intl*>(data)->us);
        applyOptionOverrides();
        return true;
    case envId(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2):
        if (data) options_.setFromV2(*static_cast<const retro_core_options_v2*>(data));
        applyOptionOverrides();
        return true;
    case envId(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL): {
        const auto* intl = static_cast<const retro_core_options_v2_intl*>(data);
        if (intl && intl->us) options_.setFromV2(*intl->us);
        applyOptionOverrides();
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY): return true;
    case envId(RETRO_ENVIRONMENT_GET_VARIABLE): {
        auto* var = static_cast<retro_variable*>(data);
        if (!var || !var->key) return false;
        var->value = options_.get(var->key);
        return var->value != nullptr;
    }
    case envId(RETRO_ENVIRONMENT_SET_VARIABLE): {
        const auto* var = static_cast<const retro_variable*>(data);
        if (!var) return true; // query: "is SET_VARIABLE supported?"
        return var->key && var->value && options_.set(var->key, var->value);
    }
    case envId(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE):
        *static_cast<bool*>(data) = options_.consumeUpdated();
        return true;

    // --- Video / timing ---
    case envId(RETRO_ENVIRONMENT_GET_CAN_DUPE): *static_cast<bool*>(data) = true; return true;
    case envId(RETRO_ENVIRONMENT_SET_GEOMETRY): {
        const auto* g = static_cast<const retro_game_geometry*>(data);
        avInfo_.geometry.base_width = g->base_width;
        avInfo_.geometry.base_height = g->base_height;
        avInfo_.geometry.aspect_ratio = g->aspect_ratio;
        log::debug("Core geometry: {}x{}, aspect {:.3f}", g->base_width, g->base_height,
                   aspectRatio());
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO):
        avInfo_ = *static_cast<const retro_system_av_info*>(data);
        log::info("Core changed timing: {:.4f} fps, {:.1f} Hz audio", avInfo_.timing.fps,
                  avInfo_.timing.sample_rate);
        if (onAvInfoChanged) onAvInfoChanged();
        return true;
    case envId(RETRO_ENVIRONMENT_SET_HW_RENDER):
        log::warn("Core requested hardware rendering, which retroZ supports from M7");
        return false;

    // --- Input ---
    case envId(RETRO_ENVIRONMENT_GET_INPUT_BITMASKS):
    case envId(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO): return true;
    case envId(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS): {
        inputLabels_.clear();
        const auto* descriptor = static_cast<const retro_input_descriptor*>(data);
        for (; descriptor && descriptor->description; ++descriptor) {
            if (descriptor->device == RETRO_DEVICE_JOYPAD && descriptor->index == 0 &&
                descriptor->id < 16) {
                inputLabels_[descriptor->port][descriptor->id] = descriptor->description;
            }
        }
        return true;
    }

    // --- Messages ---
    case envId(RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION):
        *static_cast<unsigned*>(data) = 1;
        return true;
    case envId(RETRO_ENVIRONMENT_SET_MESSAGE): {
        const auto* msg = static_cast<const retro_message*>(data);
        if (msg && msg->msg) {
            log::info("[core message] {}", msg->msg);
            if (onMessage) onMessage(msg->msg, msg->frames);
        }
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_MESSAGE_EXT): {
        const auto* msg = static_cast<const retro_message_ext*>(data);
        if (msg && msg->msg) {
            log::info("[core message] {}", msg->msg);
            // Log-only messages (target LOG) and progress bars aren't for the screen.
            if (onMessage && msg->target != RETRO_MESSAGE_TARGET_LOG &&
                msg->type != RETRO_MESSAGE_TYPE_PROGRESS) {
                // duration is in milliseconds; ZSNES counts frames at 60 Hz.
                onMessage(msg->msg, std::max(1u, msg->duration * 60u / 1000u));
            }
        }
        return true;
    }

    // --- Misc ---
    case envId(RETRO_ENVIRONMENT_GET_LANGUAGE):
        *static_cast<unsigned*>(data) = RETRO_LANGUAGE_ENGLISH;
        return true;
    case envId(RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE):
        *static_cast<int*>(data) = 3; // bit 0: video wanted, bit 1: audio wanted
        return true;
    case envId(RETRO_ENVIRONMENT_GET_FASTFORWARDING):
        *static_cast<bool*>(data) = fastForwarding_;
        return true;
    case envId(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME):
    case envId(RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL): return true;

    default:
        if (reportedUnhandled_.insert(cmd).second) {
            log::debug("Unhandled environment call {} (0x{:x})", cmd & 0xFFFFu, cmd);
        }
        return false;
    }
}

void Session::onVideoRefresh(const void* data, unsigned width, unsigned height, std::size_t pitch) {
    if (!data || data == RETRO_HW_FRAME_BUFFER_VALID) return; // dupe: keep the previous frame
    video::convertFrame(data, width, height, pitch, pixelFormat_, frame_);
    frameUpdated_ = true;
}

std::size_t Session::onAudioBatch(const std::int16_t* data, std::size_t frames) {
    audioHash_.update(data, frames * 2 * sizeof(std::int16_t));
    if (audioSink) audioSink(data, frames);
    return frames;
}

void Session::onInputPoll() {
    if (input_) input_->poll();
}

std::int16_t Session::onInputState(unsigned port, unsigned device, unsigned index, unsigned id) {
    return input_ ? input_->state(port, device, index, id) : 0;
}

} // namespace retroz::emu
