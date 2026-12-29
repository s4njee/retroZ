#include "emu/Session.h"

#include "emu/CheatCodes.h"
#include "emu/CoreAssets.h"
#include "emu/DolphinCheats.h"
#include "emu/Vfs.h"

#include "platform/Platform.h"
#include "util/Log.h"

#include <algorithm>
#include <bit>
#include <cstdarg>
#include <cstdio>
#include <format>
#include <random>
#include <set>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

// The session whose core renders with OpenGL or Vulkan; libretro's callbacks carry no user pointer.
const Session* gHwSession = nullptr;
// Where rumble goes; libretro's rumble callback carries no user pointer either.
InputSource* gRumbleInput = nullptr;
HwRenderHost* gHwHost = nullptr;

struct ArcadeLoadLog {
    std::set<std::string> searched;
    std::set<std::string> found;
    bool incomplete = false;

    void record(std::string_view line) {
        constexpr std::string_view missing = "[FBNeo] No romset found at ";
        constexpr std::string_view present = "[FBNeo] Romset found at ";
        if (line.starts_with(missing) || line.starts_with(present)) {
            const bool available = line.starts_with(present);
            const auto path =
                platform::pathFromUtf8(line.substr(available ? present.size() : missing.size()));
            auto name = platform::pathToUtf8(path.filename());
            if (name.ends_with(".zip") || name.ends_with(".7z")) name.resize(name.rfind('.'));
            if (!name.empty()) (available ? found : searched).insert(std::move(name));
        }
        if (line.starts_with("[FBNeo] ROM at index ") ||
            line == "[FBNeo] None of those archives was found in your paths") {
            incomplete = true;
        }
    }

    std::string error() const {
        if (!incomplete) return {};
        std::string names;
        for (const auto& name : searched) {
            if (found.contains(name)) continue;
            if (!names.empty()) names += ", ";
            names += name + ".zip";
        }
        return names.empty() ? "The FBNeo ROM set is missing required files"
                             : "FBNeo could not find " + names;
    }
};

thread_local ArcadeLoadLog* gArcadeLoadLog = nullptr;

// Compares environment commands without the EXPERIMENTAL flag, which cores set inconsistently.
constexpr unsigned envId(unsigned cmd) {
    return cmd & ~static_cast<unsigned>(RETRO_ENVIRONMENT_EXPERIMENTAL);
}

std::string unreadableSave(const fs::path& file) {
    return std::format("The save file {} could not be read. The game was not started, so that "
                       "the save isn't replaced by a blank one",
                       platform::pathToUtf8(file));
}

constexpr std::string_view kVulkan = "vulkan";
constexpr char kWonderSwanRotation[] = "wswan_rotate_display";
constexpr char kLynxRotation[] = "handy_rot";
constexpr std::array<std::string_view, 5> kLynxTurns{"Auto", "None", "90", "180", "270"};

// retroZ's own option, listed with those of a core that can draw with OpenGL or Vulkan.
CoreOptions::Option rendererOption() {
    CoreOptions::Option option;
    option.key = systems::kRendererOption;
    option.description = "Renderer";
    option.info = "Which of the computer's graphics systems draws the game. Requires core RESTART.";
    option.values = {"opengl", std::string(kVulkan)};
    option.labels = {"OpenGL", "Vulkan"};
    // Keep existing Windows profiles on OpenGL unless the player selects Vulkan.
    option.defaultValue = platform::currentOs() == platform::Os::Windows ? "opengl" : kVulkan;
    return option;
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
        if (gArcadeLoadLog) gArcadeLoadLog->record(line);

        switch (level) {
        case RETRO_LOG_DEBUG: log::debug("[core] {}", line); break;
        case RETRO_LOG_INFO: log::info("[core] {}", line); break;
        case RETRO_LOG_WARN: log::warn("[core] {}", line); break;
        default: log::error("[core] {}", line); break;
        }
    }
}

// The most a core may raise the sound latency to, as libretro.h suggests.
constexpr unsigned kMaxRequestedLatencyMs = 512;

// Sets a value for as long as the object lives.
template <typename T>
class Scoped {
public:
    Scoped(T& target, T value) : target_(target), previous_(std::exchange(target, value)) {}
    ~Scoped() { target_ = previous_; }
    Scoped(const Scoped&) = delete;
    Scoped& operator=(const Scoped&) = delete;

private:
    T& target_;
    T previous_;
};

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

Session::~Session() {
    unload();
    CoreHost::closeKept();
}

std::string Session::load(const fs::path& corePath, const fs::path& contentPath,
                          const ContentSelection* selection, bool coreOverride,
                          const SidecarPatches* sidecars) {
    return start(corePath, std::span(&contentPath, 1), {}, selection, coreOverride, sidecars);
}

std::string Session::loadSubsystem(const fs::path& corePath, std::string_view ident,
                                   std::span<const fs::path> contentPaths,
                                   const ContentSelection* selection) {
    return start(corePath, contentPaths, ident, selection, false);
}

std::string Session::openSubsystemContent(const Subsystem& subsystem,
                                          std::span<const fs::path> paths,
                                          const ContentSelection* selection) {
    if (paths.size() > subsystem.roms.size()) {
        return std::format("{} takes {} files, not {}", subsystem.description,
                           subsystem.roms.size(), paths.size());
    }
    if (!subsystem.roms.empty()) extraContents_.resize(subsystem.roms.size() - 1);
    for (std::size_t i = 0; i < subsystem.roms.size(); ++i) {
        const auto& rom = subsystem.roms[i];
        if (i >= paths.size() || paths[i].empty()) {
            if (!rom.required) continue;
            return std::format("{} needs a file for: {}", subsystem.description, rom.description);
        }
        const auto accepts = [&](std::string_view ext) {
            return std::ranges::find(rom.extensions, ext) != rom.extensions.end();
        };
        const std::function<bool(std::string_view)> needFullpath = [&](std::string_view ext) {
            return overriddenFullpath(contentOverrides_, ext).value_or(rom.needFullpath);
        };
        auto& content = i == 0 ? content_ : extraContents_[i - 1];
        if (auto error = openContent(paths[i], accepts, needFullpath, dirs_.temp, content,
                                     i == 0 ? selection : nullptr, rom.blockExtract, autoPatch_);
            !error.empty()) {
            return error;
        }
    }
    return {};
}

std::string Session::attachSubsystemSaves(const Subsystem& subsystem) {
    for (std::size_t i = 0; i < subsystem.roms.size(); ++i) {
        const auto& content = contentAt(i);
        if (content.sourcePath.empty()) continue;
        const auto* system = systems::forExtension(content.extension);
        const auto dir = system ? dirs_.saves / system->dataSubdirectory() : dirs_.saves;
        for (const auto& memory : subsystem.roms[i].memory) {
            const auto file = dir / content.sourcePath.stem().concat("." + memory.extension);
            if (std::ranges::any_of(subsystemSram_,
                                    [&](const Sram& s) { return s.file() == file; })) {
                log::warn("Two cartridges would save to {}; only the first does",
                          platform::pathToUtf8(file));
                continue;
            }
            auto& sram = subsystemSram_.emplace_back();
            sram.attach(core_->api().get_memory_data(memory.type),
                        core_->api().get_memory_size(memory.type), file);
            if (!sram.load()) return unreadableSave(file);
        }
    }
    return {};
}

std::string Session::useTemporarySaves(const fs::path& saveDir) {
    std::error_code ec;
    const auto parent = dirs_.temp.empty() ? fs::temp_directory_path(ec) : dirs_.temp;
    if (ec) return "Could not find a temporary save folder";
    fs::create_directories(parent, ec);
    if (ec) return "Could not create a temporary save folder";

    std::random_device random;
    for (int attempt = 0; attempt < 10 && temporarySaves_.empty(); ++attempt) {
        const auto path = parent / std::format("retroz-sgb-{:08x}", random());
        if (fs::create_directory(path, ec)) temporarySaves_ = path;
        if (ec) return "Could not create a temporary save folder: " + ec.message();
    }
    if (temporarySaves_.empty()) return "Could not reserve a temporary save folder";

    for (const auto extension : {".srm", ".rtc"}) {
        const auto name = content_.sourcePath.stem().concat(extension);
        const auto source = saveDir / name;
        if (fs::exists(source, ec)) {
            fs::copy_file(source, temporarySaves_ / name, ec);
        }
        if (ec) return "Could not copy a save into the temporary folder: " + ec.message();
    }
    saveDirUtf8_ = platform::pathToUtf8(temporarySaves_);
    return {};
}

std::string Session::saveAllSram() {
    if (sramSavePending()) finishSramSave();
    std::string error = sram_.save();
    for (auto& sram : subsystemSram_) {
        if (auto err = sram.save(); error.empty()) error = std::move(err);
    }
    return error;
}

std::string Session::requestSramSave() {
    if (!sramWritable_ || sramSavePending() || movieMode() == MovieMode::Playing) return {};
    std::vector<SramWrite> writes;
    if (auto snapshot = sram_.snapshot()) writes.push_back({0, std::move(*snapshot), {}});
    for (std::size_t i = 0; i < subsystemSram_.size(); ++i) {
        if (auto snapshot = subsystemSram_[i].snapshot())
            writes.push_back({i + 1, std::move(*snapshot), {}});
    }
    if (writes.empty()) return {};
    try {
        sramWrite_ = std::async(std::launch::async, [writes = std::move(writes)]() mutable {
            for (auto& write : writes) write.error = write.snapshot.write();
            return std::move(writes);
        });
    } catch (const std::system_error& error) {
        return std::format("Cannot start the battery save: {}", error.what());
    }
    return {};
}

std::string Session::finishSramSave() {
    try {
        std::string error;
        for (auto& write : sramWrite_.get()) {
            if (write.error.empty()) {
                auto& bank = write.bank == 0 ? sram_ : subsystemSram_[write.bank - 1];
                bank.recordSaved(std::move(write.snapshot));
            } else if (error.empty()) {
                error = std::move(write.error);
            }
        }
        return error;
    } catch (const std::exception& error) {
        return std::format("Battery save failed: {}", error.what());
    }
}

std::optional<std::string> Session::pollSramSave() {
    if (!sramSavePending() ||
        sramWrite_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return std::nullopt;
    return finishSramSave();
}

std::string Session::start(const fs::path& corePath, std::span<const fs::path> contentPaths,
                           std::string_view ident, const ContentSelection* selection,
                           bool coreOverride, const SidecarPatches* sidecars) {
    unload();

    std::string error;
    core_ = CoreHost::open(corePath, error);
    if (!core_) return error;

    const CoreInfo& info = core_->info();
    const auto extensions = splitExtensions(info.validExtensions);
    const auto accepts = [&](std::string_view ext) {
        return std::ranges::find(extensions, ext) != extensions.end();
    };
    if (selection && selection->archive && coreOverride &&
        (accepts(selection->archive->extension()) ||
         (!accepts(selection->extension) &&
          !accepts(systems::alternateExtension(selection->extension))))) {
        selection = nullptr;
    }
    // Choosing PPSSPP for a disc image that no check recognizes (a damaged .chd, say) also
    // selects the PSP's save and input profile.
    const auto* system = coreOverride && info.name == "PPSSPP"
                             ? systems::forId(systems::SystemId::PSP)
                         : selection ? selection->system
                                     : nullptr;
    const auto saveDir = system ? dirs_.saves / system->dataSubdirectory() : dirs_.saves;
    std::error_code ec;
    if (!saveDir.empty()) fs::create_directories(saveDir, ec);
    saveDirUtf8_ = platform::pathToUtf8(saveDir);

    if (info.name == "dolphin-emu") clearDolphinCheats(saveDir / "User" / "GameSettings");

    coreAssetsDirUtf8_ = platform::pathToUtf8(coreAssetsDir(corePath));
    if (auto warning = staleDolphinWarning(corePath, pinnedDolphinCommit()); !warning.empty()) {
        log::warn("{}", warning);
    }
    if (auto err = mirrorCoreAssets(corePath, dirs_.system); !err.empty()) log::warn("{}", err);

    pixelFormat_ = video::PixelFormat::RGB1555; // libretro's default until the core says otherwise
    options_ = CoreOptions{};
    if (loadOptions) optionOverrides_ = loadOptions(info);
    log::debug("Initializing core {}", info.name);
    if (!core_->init(*this, error)) {
        unload();
        return error;
    }
    const bool special = !ident.empty();
    Subsystem subsystem; // a copy: the core may set its list again while loading
    if (special) {
        const auto found = std::ranges::find(subsystems_, ident, &Subsystem::ident);
        if (found == subsystems_.end()) {
            error = std::format("{} has no \"{}\" subsystem", info.name, ident);
            unload();
            return error;
        }
        subsystem = *found;
    }
    const std::function<bool(std::string_view)> needFullpath = [&](std::string_view ext) {
        // Beetle PCE's pinned build ignores the extension with a data buffer and then
        // treats SuperGrafx cartridges as ordinary HuCards.
        if (ext == "sgx" && info.name == "Beetle PCE") return true;
        return overriddenFullpath(contentOverrides_, ext).value_or(info.needFullpath);
    };
    error = special ? openSubsystemContent(subsystem, contentPaths, selection)
                    : openContent(contentPaths.front(), accepts, needFullpath, dirs_.temp, content_,
                                  selection, info.blockExtract, autoPatch_, sidecars);
    if (!error.empty()) {
        unload();
        return error;
    }

    // bsnes writes its own SGB saves. Give it copies to use when battery writes are disabled.
    if (ident == "sgb" && !sramWritable_) {
        if (auto err = useTemporarySaves(saveDir); !err.empty()) {
            unload();
            return err;
        }
    }

    // One entry for the game, or one for each of a subsystem's ROMs, zeroed for those left out.
    std::vector<retro_game_info> games(1 + extraContents_.size());
    contentPathsUtf8_.assign(games.size(), {});
    std::vector<const Content*> contents;
    for (std::size_t i = 0; i < games.size(); ++i) {
        const auto& content = contentAt(i);
        contents.push_back(&content);
        if (content.sourcePath.empty()) continue;
        contentPathsUtf8_[i] = platform::pathToUtf8(content.corePath);
        games[i].path = contentPathsUtf8_[i].c_str();
        games[i].data = content.data.empty() ? nullptr : content.data.data();
        games[i].size = content.data.size();
    }

    // Snes9x 1.63 probes both SNES header locations even for a single-bank LoROM.
    // Back those reads with storage and keep the size the cartridge reports to the core.
    constexpr std::size_t snesHeaderProbeSize = 64 * 1024;
    if (!special && info.name == "Snes9x" && games.front().data &&
        games.front().size < snesHeaderProbeSize) {
        snesHeaderBuffer_.resize(snesHeaderProbeSize);
        std::ranges::copy(content_.data, snesHeaderBuffer_.begin());
        games.front().data = snesHeaderBuffer_.data();
    }

    // Beetle Cygne doesn't use the cartridge's orientation flag. Use it as the initial
    // display option, leaving the core's automatic directional mapping enabled by default.
    const auto& bytes = content_.data;
    if (info.name == "Beetle WonderSwan" && bytes.size() >= 65536 &&
        (bytes[bytes.size() - 4] & 1u) != 0 && !optionOverrides_.contains(kWonderSwanRotation)) {
        options_.set(kWonderSwanRotation, "portrait");
    }

    hwRequested_ = false;
    loadMessage_.clear();
    gameInfoExt_.assign(contents);
    ArcadeLoadLog arcadeLog;
    bool started = false;
    log::debug("Sending content to core {}", info.name);
    {
        Scoped capture(gArcadeLoadLog, info.name == "FinalBurn Neo" ? &arcadeLog : nullptr);
        started = special ? core_->loadGameSpecial(subsystem.id, games.data(), games.size())
                          : core_->loadGame(games.data());
    }
    gameInfoExt_.clear();
    log::debug("Core {} finished loading content", info.name);
    if (auto issue = arcadeLog.error(); !issue.empty()) {
        unload();
        return issue;
    }
    if (!started) {
        error = std::format("{} could not load {}", info.name,
                            platform::pathToUtf8(content_.sourcePath));
        if (!loadMessage_.empty()) error += ": " + loadMessage_;
        if (info.name == "Snes9x" && content_.extension == "bs") {
            std::error_code biosEc;
            if (!fs::is_regular_file(dirs_.system / "BS-X.bin", biosEc)) {
                error += std::format(". Put BS-X.bin in {} if this game needs Satellaview firmware",
                                     platform::pathToUtf8(dirs_.system));
            }
        }
        unload();
        return error;
    }

    system_ = system;
    core_->api().get_system_av_info(&avInfo_);
    if (hwRequested_) {
        // The context is made once the core knows its largest frame; then context_reset.
        const auto& g = avInfo_.geometry;
        if (!hwHost_->create(hwRequest_, std::max(g.max_width, g.base_width),
                             std::max(g.max_height, g.base_height))) {
            error =
                vulkan()
                    ? std::format("{} could not start Vulkan. Set retroz_renderer = opengl "
                                  "in retroz.cfg to do without",
                                  info.name)
                    : std::format("{} needs an OpenGL {}.{} context, which couldn't be made",
                                  info.name, hwRequest_.version_major, hwRequest_.version_minor);
            unload();
            return error;
        }
        hwActive_ = true;
        gHwSession = this;
        gHwHost = hwHost_;
        if (hwRequest_.context_reset) inCoreContext([&] { hwRequest_.context_reset(); });
        if (vulkan()) {
            log::info("Hardware rendering: Vulkan");
        } else {
            log::info("Hardware rendering: OpenGL {}{}.{}",
                      hwRequest_.context_type == RETRO_HW_CONTEXT_OPENGL ? "" : "core ",
                      hwRequest_.version_major, hwRequest_.version_minor);
        }
    }
    // The frontend's settings choose other devices once loaded (App, CONFIG > DEVICES).
    for (unsigned port = 0; port < devicePorts(); ++port) setPortDevice(port, RETRO_DEVICE_JOYPAD);

    // Name saves after what the user opened, so "game.zip" and "game.sfc" share a save.
    const fs::path sramFile = saveDir / content_.sourcePath.stem().concat(".srm");
    if (special) error = attachSubsystemSaves(subsystem);
    if (subsystemSram_.empty()) {
        sram_.attach(core_->api().get_memory_data(RETRO_MEMORY_SAVE_RAM),
                     core_->api().get_memory_size(RETRO_MEMORY_SAVE_RAM), sramFile);
        if (!sram_.load()) error = unreadableSave(sramFile);
    } else {
        sram_.attach(nullptr, 0, sramFile); // saved with the ROMs; the name is still the game's
    }
    if (!error.empty()) {
        // Playing on would start from a blank save, whose progress could never be kept.
        sram_.detach();
        subsystemSram_.clear();
        unload();
        return error;
    }
    lastAutosave_ = std::chrono::steady_clock::now();

    options_.markLoaded();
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

std::string Session::unload() {
    if (!core_) return {};
    if (auto error = stopMovie(); !error.empty()) {
        log::error("Could not save movie: {}", error);
        movie_.clear();
    }
    std::string saveError;
    if (core_->gameLoaded() && sramWritable_) {
        saveError = saveAllSram();
    } else if (sramSavePending()) {
        saveError = finishSramSave();
    }
    if (!saveError.empty()) log::error("Could not save SRAM: {}", saveError);
    sram_.detach();
    subsystemSram_.clear();
    if (core_->gameLoaded()) {
        releaseKeys();
        setAudioActive(false);
    }
    if (hwActive_) {
        // context_destroy, then the rest of the unload, with the core's context current.
        inCoreContext([&] {
            if (hwRequest_.context_destroy) hwRequest_.context_destroy();
            core_.reset();
        });
        hwHost_->destroy();
        hwActive_ = false;
        gHwSession = nullptr;
        gHwHost = nullptr;
    }
    core_.reset(); // unload game, deinit, close library
    // The codes are the player's to load again; Dolphin would start the next game with them.
    if (!dolphinIni_.empty()) {
        if (auto err = writeDolphinCheats(dolphinIni_, {}); !err.empty()) {
            log::warn("Could not take the cheat codes out of {}: {}",
                      platform::pathToUtf8(dolphinIni_), err);
        }
    }
    dolphinIni_.clear();
    dolphinCodes_.clear();
    dolphinCheatsPending_ = false;
    if (!temporarySaves_.empty()) {
        std::error_code ec;
        fs::remove_all(temporarySaves_, ec);
        temporarySaves_.clear();
    }
    closeMicrophones();
    if (gHwHost == hwHost_ && !gHwSession) gHwHost = nullptr;
    hwRequested_ = false;
    hwFrame_ = false;
    hwStale_ = false;
    refreshDolphinTiming_ = false;
    rotation_ = 0;
    frameTime_ = {};
    movieOptionsUpdated_ = false;
    bufferStatus_ = {};
    keyboard_ = {};
    keysDown_.clear();
    audioCallback_ = {};
    audioActive_ = true;
    audioStateSent_ = false;
    audioDue_ = 0;
    minimumAudioLatency_ = 0;
    contentOverrides_.clear();
    releaseContent(content_);
    content_ = Content{};
    snesHeaderBuffer_.clear();
    for (auto& content : extraContents_) releaseContent(content);
    extraContents_.clear();
    contentPathsUtf8_.clear();
    subsystems_.clear();
    system_ = nullptr;
    inputLabels_.clear();
    analogLabels_.clear();
    controllerInfo_.clear();
    portDevices_ = filledPorts();
    memoryMaps_.clear();
    lastStatus_.clear();
    quirks_ = 0;
    disc_ = {};
    if (gRumbleInput == input_ && input_) {
        for (unsigned port = 0; port < 5; ++port) {
            input_->setRumble(port, true, 0);
            input_->setRumble(port, false, 0);
        }
        gRumbleInput = nullptr;
    }
    return saveError;
}

void Session::runFrame(std::optional<std::int64_t> elapsedUsec) {
    if (!loaded()) return;
    const bool fixedTiming = movie_.mode() != MovieMode::Inactive || captureActive_ || netplayPads_;
    movie_.beginFrame();
    inCoreContext([&] {
        syncAudioState();
        if (frameTime_.callback) {
            frameTime_.callback(fixedTiming ? frameTime_.reference
                                            : elapsedUsec.value_or(frameTime_.reference));
        }
        if (bufferStatus_.callback) {
            const auto s = !fixedTiming && audioStatus ? audioStatus() : AudioBufferStatus{};
            bufferStatus_.callback(s.active, s.occupancy, s.underrunLikely);
        }
        core_->api().run();
        pullAudio();
        if (std::exchange(refreshDolphinTiming_, false)) {
            retro_system_av_info info{};
            core_->api().get_system_av_info(&info);
            updateTiming({info.timing.fps, avInfo_.timing.sample_rate});
        }
    });
    if (netplayReplay_) return;
    ++frameCount_;
    applyDolphinCheats();
    if (onFrame) onFrame();
    if (movie_.endFrame()) {
        const bool playback = movie_.mode() == MovieMode::Playing;
        const auto error = stopMovie();
        if (!error.empty()) log::error("Could not save movie: {}", error);
        if (onMovieFinished) {
            onMovieFinished(error.empty()
                                ? (playback ? "MOVIE FINISHED." : "MOVIE FILE LIMIT REACHED.")
                                : "MOVIE COULD NOT BE SAVED.");
        }
    }
}

void Session::runNetplayFrame(const std::array<std::uint16_t, 2>& pads, bool replay) {
    const Scoped inputs(netplayPads_, &pads);
    const Scoped muted(netplayReplay_, replay);
    runFrame();
}

std::optional<std::uint64_t> Session::contentChecksum() const {
    return loaded() ? movieChecksum(content_, extraContents_) : std::nullopt;
}

// Asks a core that makes its sound when asked for one frame's worth. RetroArch asks from its
// audio thread; here it follows the frames, so a run's sound is the same every time.
void Session::pullAudio() {
    if (!audioCallback_.callback || !audioActive_) return;
    const auto& timing = avInfo_.timing;
    if (timing.fps > 0) audioDue_ += timing.sample_rate / timing.fps;
    constexpr int kMostCalls = 1000; // in case each call gives next to nothing
    for (int i = 0; i < kMostCalls && audioDue_ >= 1.0 && audioCallback_.callback; ++i) {
        const double before = audioDue_;
        audioCallback_.callback(); // onAudioBatch counts what it gives
        if (audioDue_ == before) break;
    }
    if (audioDue_ >= 1.0) audioDue_ = 0; // it has no more: don't ask for it later on top
}

void Session::syncAudioState() {
    if (!audioCallback_.set_state || audioStateSent_ == audioActive_) return;
    audioStateSent_ = audioActive_;
    audioCallback_.set_state(audioActive_);
}

void Session::setAudioActive(bool active) {
    if (!loaded()) return; // a game starts with its sound on
    audioActive_ = active;
    pauseMicrophones(!active);
    inCoreContext([&] { syncAudioState(); });
}

void Session::keyEvent(bool down, unsigned key, std::uint32_t character, std::uint16_t modifiers) {
    if (!loaded() || !keyboard_.callback || netplayActive_) return;
    if (down) {
        if (key != RETROK_UNKNOWN) keysDown_.insert(key);
    } else if (keysDown_.erase(key) == 0) {
        return;
    }
    inCoreContext([&] { keyboard_.callback(down, key, character, modifiers); });
}

void Session::releaseKeys() {
    for (const unsigned key : std::set<unsigned>(keysDown_)) keyEvent(false, key, 0, 0);
}

void Session::updateTiming(retro_system_timing timing) {
    const auto previous = std::exchange(avInfo_.timing, timing);
    const bool sampleRateChanged = previous.sample_rate != timing.sample_rate;
    if (previous.fps == timing.fps && !sampleRateChanged) return;
    log::info("Core changed timing: {:.4f} fps, {:.1f} Hz audio", timing.fps, timing.sample_rate);
    if (sampleRateChanged && onSampleRateChanged) onSampleRateChanged();
}

void Session::reset() {
    if (loaded() && !netplayActive_ && movieMode() == MovieMode::Inactive) {
        inCoreContext([&] { core_->api().reset(); });
    }
}

const video::Frame& Session::frame() const {
    if (hwFrame_ && hwStale_) {
        hwStale_ = false;
        if (!hwHost_->read(frame_)) frame_ = video::Frame{};
    }
    return frame_;
}

unsigned Session::discCount() const {
    return loaded() && disc_.get_num_images ? disc_.get_num_images() : 0;
}

unsigned Session::discIndex() const {
    return discCount() && disc_.get_image_index ? disc_.get_image_index() : 0;
}

bool Session::trayOpen() const {
    return discCount() && disc_.get_eject_state && disc_.get_eject_state();
}

bool Session::setTrayOpen(bool open) const {
    if (!discCount() || !disc_.set_eject_state) return false;
    return disc_.set_eject_state(open);
}

bool Session::insertDisc(unsigned index) const {
    // Discs change with the tray open, as on the console; close it again if it was closed.
    if (index >= discCount() || !disc_.set_image_index) return false;
    const bool wasOpen = trayOpen();
    if (!wasOpen && !setTrayOpen(true)) return false;
    const bool ok = disc_.set_image_index(index);
    if (!wasOpen) setTrayOpen(false);
    return ok;
}

std::string Session::discLabel(unsigned index) const {
    std::array<char, 256> text{};
    if (disc_.get_image_label && disc_.get_image_label(index, text.data(), text.size()) &&
        text[0] != 0) {
        return text.data();
    }
    if (disc_.get_image_path && disc_.get_image_path(index, text.data(), text.size()) &&
        text[0] != 0) {
        return platform::pathToUtf8(platform::pathFromUtf8(text.data()).stem());
    }
    return std::format("DISC {}", index + 1);
}

std::uintptr_t Session::hwFramebuffer() { return gHwHost ? gHwHost->framebuffer() : 0; }

retro_proc_address_t Session::hwProcAddress(const char* symbol) {
    return gHwHost ? gHwHost->procAddress(symbol) : nullptr;
}

std::size_t Session::stateSize() const {
    if (!loaded() || !core_->api().serialize_size) return 0;
    // Some cores work the size out by saving a state (Dolphin does), which can touch their GL
    // objects, so this runs in the core's context like serialize() does.
    return inCoreContext([&] { return core_->api().serialize_size(); });
}

bool Session::supportsStates() const { return stateSize() > 0; }

std::string Session::serializeState(std::vector<std::uint8_t>& out, StateUse use) const {
    const Scoped context(stateUse_, use);
    const std::size_t size = stateSize();
    if (size == 0) return "The core doesn't support savestates";
    out.assign(size, 0);
    if (!inCoreContext([&] { return core_->api().serialize(out.data(), out.size()); })) {
        return "The core couldn't save its state";
    }
    return {};
}

std::string Session::unserializeState(std::span<const std::uint8_t> data, bool keepSram,
                                      StateUse use) {
    if (netplayActive_ && use != StateUse::Rollback) return "DISCONNECT NETPLAY FIRST.";
    const Scoped context(stateUse_, use);
    const Scoped throttle(throttle_, use == StateUse::Rewind ? Throttle{RETRO_THROTTLE_REWINDING, 0}
                                                             : throttle_);
    if (!supportsStates()) return "The core doesn't support savestates";
    const auto sram = memory(RETRO_MEMORY_SAVE_RAM);
    std::vector<std::uint8_t> kept;
    if (keepSram) kept.assign(sram.begin(), sram.end());
    if (!inCoreContext([&] { return core_->api().unserialize(data.data(), data.size()); })) {
        return "The core couldn't load the state";
    }
    if (keepSram && memory(RETRO_MEMORY_SAVE_RAM).size() == kept.size()) {
        std::ranges::copy(kept, memory(RETRO_MEMORY_SAVE_RAM).begin());
    }
    return {};
}

std::string Session::recordMovie(const fs::path& path) {
    if (!loaded()) return "NO GAME LOADED.";
    if (movieMode() != MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    const auto checksum = movieChecksum(content_, extraContents_);
    if (!checksum) return "COULD NOT CHECKSUM THE GAME FOR A MOVIE.";
    std::vector<std::uint8_t> state;
    if (auto error = serializeState(state); !error.empty()) {
        log::warn("Could not start movie recording: {}", error);
        return "MOVIE COULD NOT BE STARTED.";
    }
    // These cores use Select as a display shortcut. Their savestates omit the toggle and
    // its input edge, which can otherwise change the game controls after a movie seek.
    std::uint8_t displayMode = 0;
    if (options_.find(kWonderSwanRotation)) displayMode = (rotation_ & 1u) == 0 ? 1 : 2;
    if (const auto* option = options_.find(kLynxRotation)) {
        const auto turn = std::ranges::find(kLynxTurns, option->value);
        displayMode =
            turn == kLynxTurns.end() ? 1 : static_cast<std::uint8_t>(turn - kLynxTurns.begin() + 1);
    }
    auto error =
        movie_.record(path, *checksum, coreInfo()->name, coreInfo()->version, state, displayMode);
    if (error.empty() && displayMode != 0) movieOptionsUpdated_ = true;
    return error;
}

std::string Session::playMovie(const fs::path& path, std::string& warning) {
    warning.clear();
    if (!loaded()) return "NO GAME LOADED.";
    if (movieMode() != MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    const auto checksum = movieChecksum(content_, extraContents_);
    if (!checksum) return "COULD NOT CHECKSUM THE GAME FOR A MOVIE.";
    if (auto error = movie_.play(path, *checksum, coreInfo()->name, coreInfo()->version, warning);
        !error.empty()) {
        return error;
    }
    movieOptionsUpdated_ = movie_.displayMode() != 0;
    const auto sram = memory(RETRO_MEMORY_SAVE_RAM);
    movieSram_.assign(sram.begin(), sram.end());
    if (auto error = unserializeState(movie_.state(), false); !error.empty()) {
        log::warn("Could not restore the movie's starting state: {}", error);
        stopMovie();
        return "MOVIE COULD NOT BE STARTED.";
    }
    return {};
}

std::string Session::stopMovie() {
    const bool overrideOptions = movie_.displayMode() != 0;
    if (movieMode() == MovieMode::Playing) {
        auto error = movie_.stop();
        if (!error.empty()) movie_.clear();
        const auto sram = memory(RETRO_MEMORY_SAVE_RAM);
        if (sram.size() == movieSram_.size()) std::ranges::copy(movieSram_, sram.begin());
        movieSram_.clear();
        movieOptionsUpdated_ |= overrideOptions;
        return error;
    }
    auto error = movie_.stop();
    if (error.empty()) movieOptionsUpdated_ |= overrideOptions;
    return error;
}

std::string Session::movieChapter(MovieChapter action) {
    if (movieMode() == MovieMode::Inactive) return "NO MOVIE PROCESSING.";
    if (captureActive_) return "STOP THE VIDEO DUMP FIRST.";
    if (action == MovieChapter::Insert) {
        std::vector<std::uint8_t> state;
        if (auto error = serializeState(state); !error.empty()) {
            log::warn("Could not save movie chapter: {}", error);
            return "COULD NOT INSERT CHAPTER.";
        }
        if (!movie_.insertChapter(std::move(state))) return "COULD NOT INSERT CHAPTER.";
        return movieMode() == MovieMode::Playing ? "EXTERNAL CHAPTER ADDED."
                                                 : "INTERNAL CHAPTER ADDED.";
    }
    if (movieMode() == MovieMode::Recording) return "NO SEEKING DURING RECORD.";
    const bool next = action == MovieChapter::Next;
    const auto* chapter = movie_.chapter(next);
    if (!chapter) return next ? "NO CHAPTERS AHEAD." : "NO CHAPTERS BEHIND.";
    if (auto error = unserializeState(chapter->state, false); !error.empty()) {
        log::warn("Could not load movie chapter: {}", error);
        return "COULD NOT LOAD CHAPTER.";
    }
    movie_.seek(*chapter);
    return next ? "NEXT CHAPTER LOADED." : "PREVIOUS CHAPTER LOADED.";
}

void Session::applyCheats(std::span<const std::string> enabledCodes) {
    if (!loaded() || !core_->api().cheat_reset || !core_->api().cheat_set) return;
    // PPSSPP's cheat_reset truncates the game's CWCheat file, even when the frontend has
    // no codes to apply. Leave native PSP cheats entirely under the core's control.
    if (core_->info().name == "PPSSPP") return;
    if (core_->info().name == "dolphin-emu") {
        dolphinCodes_.assign(enabledCodes.begin(), enabledCodes.end());
        dolphinCheatsPending_ = !dolphinCodes_.empty() || !dolphinIni_.empty();
        applyDolphinCheats();
        return;
    }
    core_->api().cheat_reset();
    unsigned index = 0;
    for (const auto& code : enabledCodes) core_->api().cheat_set(index++, true, code.c_str());
}

// Waits for the first frame: Dolphin starts its console there, and only then can it take codes and
// tell which game it is.
void Session::applyDolphinCheats() {
    if (!dolphinCheatsPending_ || frameCount_ == 0) return;
    if (dolphinIni_.empty()) {
        const auto id = dolphinGameId(content_.sourcePath, memory(RETRO_MEMORY_SYSTEM_RAM));
        if (id.empty()) {
            constexpr std::uint64_t kLongEnough = 300;
            if (frameCount_ == kLongEnough) {
                log::warn("Cheat codes are waiting: Dolphin hasn't said which game this is");
            }
            return;
        }
        dolphinIni_ = platform::pathFromUtf8(saveDirUtf8_) / "User" / "GameSettings" /
                      platform::pathFromUtf8(id + ".ini");
    }
    dolphinCheatsPending_ = false;
    if (auto err = writeDolphinCheats(dolphinIni_, dolphinCodes_); !err.empty()) {
        log::error("Could not give Dolphin the cheat codes in {}: {}",
                   platform::pathToUtf8(dolphinIni_), err);
        return;
    }
    // cheat_reset switches the codes off and reads the file. The file says they are enabled, so
    // one cheat_set, for any of them, starts them all.
    inCoreContext([&] {
        core_->api().cheat_reset();
        if (dolphinCodes_.empty()) return;
        std::string_view code = dolphinCodes_.front();
        if (code.starts_with(kActionReplayPrefix)) code.remove_prefix(kActionReplayPrefix.size());
        core_->api().cheat_set(0, true, std::string(code).c_str());
    });
    log::info("Gave Dolphin {} cheat codes", dolphinCodes_.size());
}

CheatMemory Session::cheatMemory() const {
    if (!loaded()) return {};
    const auto system = system_ ? std::optional(system_->id) : std::nullopt;
    return buildCheatMemory(system, memoryMaps_, memory(RETRO_MEMORY_SYSTEM_RAM));
}

std::span<std::uint8_t> Session::memory(unsigned id) const {
    if (!loaded() || !core_->api().get_memory_data || !core_->api().get_memory_size) return {};
    auto* data = static_cast<std::uint8_t*>(core_->api().get_memory_data(id));
    const std::size_t size = core_->api().get_memory_size(id);
    return data && size ? std::span(data, size) : std::span<std::uint8_t>{};
}

double Session::aspectRatio() const {
    const auto& g = avInfo_.geometry;
    // The core's own ratio is already the turned picture's; only the fallback needs turning.
    if (g.aspect_ratio > 0.0f) return g.aspect_ratio;
    const auto [width, height] = baseSize();
    return width && height ? static_cast<double>(width) / height : 4.0 / 3.0;
}

std::pair<unsigned, unsigned> Session::baseSize() const {
    const auto& g = avInfo_.geometry;
    return (rotation_ & 1u) != 0 ? std::pair{g.base_height, g.base_width}
                                 : std::pair{g.base_width, g.base_height};
}

std::string Session::frameHash() const {
    const video::Frame& f = frame();
    Fnv1a64 h;
    h.updateValue(f.width);
    h.updateValue(f.height);
    h.update(f.pixels.data(), f.pixels.size() * sizeof(std::uint32_t));
    return h.hex();
}

void Session::autosave(std::chrono::steady_clock::time_point now, std::chrono::seconds interval,
                       bool background) {
    if (netplayActive_ || now - lastAutosave_ < interval || !sramWritable_ ||
        movieMode() == MovieMode::Playing)
        return;
    lastAutosave_ = now;
    if (auto err = background ? requestSramSave() : saveAllSram(); !err.empty()) {
        log::error("Could not save SRAM: {}", err);
        if (onMessage) onMessage("COULD NOT WRITE BATTERY SAVE. SEE RETROZ.LOG.", 240);
    }
}

std::string Session::saveSram() {
    return sramWritable_ && movieMode() != MovieMode::Playing ? saveAllSram() : std::string{};
}

void Session::setOptionOverride(std::string key, std::string value) {
    options_.set(key, value); // takes effect now if the core already declared it
    optionOverrides_[std::move(key)] = std::move(value);
}

void Session::applyOptionOverrides() {
    // The choice of renderer is retroZ's, but it goes with the core's own video options.
    if (core_ && systems::canUseVulkan(core_->info().name) && hwHost_ &&
        hwHost_->supports(RETRO_HW_CONTEXT_VULKAN, 1, 0)) {
        options_.add(rendererOption());
    }
    for (const auto& [key, value] : optionOverrides_) {
        if (options_.find(key) && !options_.set(key, value)) {
            log::warn("Core option {} has no value \"{}\"; using the default", key, value);
        }
    }
}

std::string_view Session::analogLabel(unsigned port, unsigned index, unsigned id) const {
    const auto labels = analogLabels_.find(port);
    if (labels == analogLabels_.end() || index > 1 || id > 1) return {};
    return labels->second[index * 2 + id];
}

std::vector<ControllerType> Session::deviceChoices(unsigned port) const {
    if (port < 2 && system_ && system_->id == systems::SystemId::Sega32X && core_ &&
        core_->info().name == "PicoDrive") {
        const char* option = port == 0 ? "picodrive_input1" : "picodrive_input2";
        if (options_.find(option))
            return {{"Core Default", RETRO_DEVICE_JOYPAD},
                    {"3 Button Pad", kSegaPad3},
                    {"6 Button Pad", kSegaPad6},
                    {"None", RETRO_DEVICE_NONE}};
    }
    if (port >= controllerInfo_.size()) return {};
    return emu::deviceChoices(controllerInfo_[port]);
}

unsigned Session::devicePorts() const {
    const auto listed = static_cast<unsigned>(controllerInfo_.size());
    return std::min(std::max(listed, 2U), static_cast<unsigned>(portDevices_.size()));
}

void Session::setPortDevice(unsigned port, unsigned device) {
    if (!core_ || port >= devicePorts()) return;
    const unsigned resolved = resolvePortDevice(deviceChoices(port), device);
    if (portDevices_[port] == resolved) return;
    portDevices_[port] = resolved;
    log::debug("Port {} device: {:#x}", port + 1, resolved);
    if (port < 2 && system_ && system_->id == systems::SystemId::Sega32X &&
        core_->info().name == "PicoDrive") {
        const char* option = port == 0 ? "picodrive_input1" : "picodrive_input2";
        if (const auto* setting = options_.find(option)) {
            const auto base = optionOverrides_.find(option);
            const auto& fallback =
                base == optionOverrides_.end() ? setting->defaultValue : base->second;
            options_.set(option, resolved == kSegaPad6           ? "6 button pad"
                                 : resolved == kSegaPad3         ? "3 button pad"
                                 : resolved == RETRO_DEVICE_NONE ? "None"
                                                                 : fallback);
            return;
        }
    }
    core_->api().set_controller_port_device(port, resolved);
}

unsigned Session::portDevice(unsigned port) const {
    if (port >= portDevices_.size() || portDevices_[port] == kNoDevice) return RETRO_DEVICE_JOYPAD;
    return portDevices_[port];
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

    case envId(RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY):
        *static_cast<const char**>(data) = coreAssetsDirUtf8_.c_str();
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
        const std::string_view key(var->key);
        if (const auto mode = movie_.displayMode(); mode != 0) {
            if (key == kWonderSwanRotation) var->value = mode == 2 ? "portrait" : "landscape";
            if (key == kLynxRotation && mode <= kLynxTurns.size()) {
                var->value = kLynxTurns[mode - 1].data();
            }
        }
        return var->value != nullptr;
    }
    case envId(RETRO_ENVIRONMENT_SET_VARIABLE): {
        const auto* var = static_cast<const retro_variable*>(data);
        if (!var) return true; // query: "is SET_VARIABLE supported?"
        return var->key && var->value && options_.set(var->key, var->value);
    }
    case envId(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE): {
        const bool changed = std::exchange(movieOptionsUpdated_, false);
        *static_cast<bool*>(data) = options_.consumeUpdated() || changed;
        return true;
    }

    // --- Video / timing ---
    case envId(RETRO_ENVIRONMENT_SET_ROTATION): {
        // Applies from the next frame the core presents.
        const unsigned turns = *static_cast<const unsigned*>(data);
        if (turns > 3) return false;
        if (rotation_ != turns) log::debug("Core rotation: {} degrees", turns * 90);
        rotation_ = turns;
        return true;
    }
    case envId(RETRO_ENVIRONMENT_GET_CAN_DUPE): *static_cast<bool*>(data) = true; return true;
    case envId(RETRO_ENVIRONMENT_SET_GEOMETRY): {
        const auto* g = static_cast<const retro_game_geometry*>(data);
        if (hwActive_) hwHost_->resize(g->base_width, g->base_height);
        avInfo_.geometry.base_width = g->base_width;
        avInfo_.geometry.base_height = g->base_height;
        avInfo_.geometry.aspect_ratio = g->aspect_ratio;
        // Dolphin announces some refresh-rate changes (including the one at boot) with
        // SET_GEOMETRY alone. Read its FPS once retro_run has returned.
        if (core_ && core_->info().name == "dolphin-emu") refreshDolphinTiming_ = true;
        log::debug("Core geometry: {}x{}, aspect {:.3f}", g->base_width, g->base_height,
                   aspectRatio());
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO): {
        const auto& info = *static_cast<const retro_system_av_info*>(data);
        avInfo_.geometry = info.geometry;
        if (hwActive_) {
            hwHost_->resize(std::max(avInfo_.geometry.max_width, avInfo_.geometry.base_width),
                            std::max(avInfo_.geometry.max_height, avInfo_.geometry.base_height));
        }
        updateTiming(info.timing);
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_HW_RENDER): {
        auto* request = static_cast<retro_hw_render_callback*>(data);
        const bool known = request->context_type == RETRO_HW_CONTEXT_OPENGL ||
                           request->context_type == RETRO_HW_CONTEXT_OPENGL_CORE ||
                           request->context_type == RETRO_HW_CONTEXT_VULKAN;
        if (!known || !hwHost_ ||
            !hwHost_->supports(request->context_type, request->version_major,
                               request->version_minor)) {
            log::warn("Core asked for hardware rendering (context type {}, {}.{}), which isn't "
                      "available here",
                      static_cast<int>(request->context_type), request->version_major,
                      request->version_minor);
            if (!hwHost_) {
                loadMessage_ = "it draws with the graphics card, which needs a window";
            } else if (request->context_type == RETRO_HW_CONTEXT_VULKAN) {
                loadMessage_ = "it needs Vulkan, which isn't available";
                if (platform::currentOs() == platform::Os::MacOS)
                    loadMessage_ += ". To install it, run: brew install molten-vk";
            }
            return false;
        }
        request->get_current_framebuffer = &Session::hwFramebuffer;
        request->get_proc_address = &Session::hwProcAddress;
        hwRequest_ = *request;
        hwRequested_ = true;
        gHwHost = hwHost_; // cores may ask for GL functions before the context exists
        return true;
    }
    case envId(RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER):
        if (!hwHost_) return false;
        *static_cast<unsigned*>(data) = RETRO_HW_CONTEXT_OPENGL_CORE;
        if (const char* choice = options_.get(systems::kRendererOption);
            choice && choice == kVulkan) {
            *static_cast<unsigned*>(data) = RETRO_HW_CONTEXT_VULKAN;
        }
        return true;
    case envId(RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE):
        return hwHost_ &&
               hwHost_->setNegotiation(
                   static_cast<const retro_hw_render_context_negotiation_interface*>(data));
    case envId(RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT): {
        auto* asked = static_cast<retro_hw_render_context_negotiation_interface*>(data);
        const bool vk =
            asked->interface_type == RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN;
        asked->interface_version = vk ? 2 : 0;
        return true;
    }
    case envId(RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE): {
        const auto* interface = hwActive_ ? hwHost_->renderInterface() : nullptr;
        *static_cast<const retro_hw_render_interface**>(data) = interface;
        return interface != nullptr;
    }
    case envId(RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE): {
        auto* rumble = static_cast<retro_rumble_interface*>(data);
        rumble->set_rumble_state = [](unsigned port, retro_rumble_effect effect,
                                      std::uint16_t strength) {
            return gRumbleInput &&
                   gRumbleInput->setRumble(port, effect == RETRO_RUMBLE_STRONG, strength);
        };
        gRumbleInput = input_;
        return true;
    }

    case envId(RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE): {
        auto* sensor = static_cast<retro_sensor_interface*>(data);
        sensor->set_sensor_state = [](unsigned port, retro_sensor_action action, unsigned rate) {
            return gRumbleInput &&
                   gRumbleInput->setSensorState(port, static_cast<unsigned>(action), rate);
        };
        sensor->get_sensor_input = [](unsigned port, unsigned id) {
            return gRumbleInput ? gRumbleInput->sensorInput(port, id) : 0.0f;
        };
        gRumbleInput = input_;
        return true;
    }

    case envId(RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES):
        // Gamepads (with analog sticks and triggers), the mouse as a mouse, pointer and light
        // gun, and the keyboard.
        *static_cast<std::uint64_t*>(data) =
            (1u << RETRO_DEVICE_JOYPAD) | (1u << RETRO_DEVICE_ANALOG) | (1u << RETRO_DEVICE_MOUSE) |
            (1u << RETRO_DEVICE_POINTER) | (1u << RETRO_DEVICE_LIGHTGUN) |
            (1u << RETRO_DEVICE_KEYBOARD);
        return true;

    case envId(RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE):
        if (targetRefreshRate <= 0) return false;
        *static_cast<float*>(data) = static_cast<float>(targetRefreshRate);
        return true;

    case envId(RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE):
        if (targetSampleRate == 0) return false;
        *static_cast<unsigned*>(data) = targetSampleRate;
        return true;

    // --- Discs ---
    case envId(RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION):
        *static_cast<unsigned*>(data) = 1;
        return true;
    case envId(RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE): {
        const auto* cb = static_cast<const retro_disk_control_callback*>(data);
        disc_ = {};
        if (!cb) return true;
        disc_.set_eject_state = cb->set_eject_state;
        disc_.get_eject_state = cb->get_eject_state;
        disc_.get_image_index = cb->get_image_index;
        disc_.set_image_index = cb->set_image_index;
        disc_.get_num_images = cb->get_num_images;
        disc_.replace_image_index = cb->replace_image_index;
        disc_.add_image_index = cb->add_image_index;
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE): {
        const auto* cb = static_cast<const retro_disk_control_ext_callback*>(data);
        disc_ = cb ? *cb : retro_disk_control_ext_callback{};
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS): {
        // 44 is two calls: with the EXPERIMENTAL flag (and no data) it's SET_HW_SHARED_CONTEXT.
        if ((cmd & RETRO_ENVIRONMENT_EXPERIMENTAL) != 0 || data == nullptr) {
            return hwHost_ != nullptr; // the core always gets its own, shared context
        }
        // retroZ asks for a state's size each time it saves one, so sizes may vary.
        auto* quirks = static_cast<std::uint64_t*>(data);
        quirks_ = *quirks;
        *quirks |= RETRO_SERIALIZATION_QUIRK_FRONT_VARIABLE_SIZE;
        return true;
    }

    // --- Input ---
    case envId(RETRO_ENVIRONMENT_GET_INPUT_BITMASKS): return true;
    case envId(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO):
        controllerInfo_ = copyControllerInfo(static_cast<const retro_controller_info*>(data));
        return true;
    case envId(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS): {
        inputLabels_.clear();
        analogLabels_.clear();
        const auto* descriptor = static_cast<const retro_input_descriptor*>(data);
        for (; descriptor && descriptor->description; ++descriptor) {
            if (descriptor->device == RETRO_DEVICE_JOYPAD && descriptor->index == 0 &&
                descriptor->id < 16) {
                inputLabels_[descriptor->port][descriptor->id] = descriptor->description;
            } else if (descriptor->device == RETRO_DEVICE_ANALOG &&
                       descriptor->index <= RETRO_DEVICE_INDEX_ANALOG_RIGHT &&
                       descriptor->id <= RETRO_DEVICE_ID_ANALOG_Y) {
                analogLabels_[descriptor->port][descriptor->index * 2 + descriptor->id] =
                    descriptor->description;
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
            loadMessage_ = msg->msg;
            if (onMessage) onMessage(msg->msg, msg->frames);
        }
        return true;
    }
    case envId(RETRO_ENVIRONMENT_SET_MESSAGE_EXT): {
        const auto* msg = static_cast<const retro_message_ext*>(data);
        if (msg && msg->msg && msg->type == RETRO_MESSAGE_TYPE_STATUS) {
            // Status lines (melonDS DS's "Layout 1/2") come every frame and are meant for a
            // corner of their own, which ZSNES's message line isn't: log them when they change.
            if (lastStatus_ != msg->msg) {
                lastStatus_ = msg->msg;
                log::debug("[core status] {}", lastStatus_);
            }
            return true;
        }
        if (msg && msg->msg) {
            log::info("[core message] {}", msg->msg);
            if (msg->type != RETRO_MESSAGE_TYPE_PROGRESS) loadMessage_ = msg->msg;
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
    case envId(RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO):
        subsystems_ = copySubsystems(static_cast<const retro_subsystem_info*>(data));
        return true;
    case envId(RETRO_ENVIRONMENT_SET_MEMORY_MAPS): {
        // Kept for CHEAT SEARCH and RAM cheats (CheatMemory).
        const auto* map = static_cast<const retro_memory_map*>(data);
        memoryMaps_.clear();
        for (unsigned i = 0; map && i < map->num_descriptors; ++i) {
            const auto& d = map->descriptors[i];
            memoryMaps_.push_back({d.flags, d.ptr, d.offset, d.start, d.len});
        }
        return true;
    }
    case envId(RETRO_ENVIRONMENT_GET_LANGUAGE):
        *static_cast<unsigned*>(data) = RETRO_LANGUAGE_ENGLISH;
        return true;
    case envId(RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE):
        *static_cast<int*>(data) = 3; // bit 0: video wanted, bit 1: audio wanted
        return true;
    case envId(RETRO_ENVIRONMENT_GET_FASTFORWARDING):
        *static_cast<bool*>(data) = throttle_.mode == RETRO_THROTTLE_FAST_FORWARD;
        return true;
    case envId(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME):
    case envId(RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL): return true;

    default:
        if (const auto answer = onServiceCall(cmd, data)) return *answer;
        if (reportedUnhandled_.insert(cmd).second) {
            log::debug("Unhandled environment call {} (0x{:x})", cmd & 0xFFFFu, cmd);
        }
        return false;
    }
}

std::optional<bool> Session::onServiceCall(unsigned cmd, void* data) {
    switch (envId(cmd)) {
    // --- Files ---
    case envId(RETRO_ENVIRONMENT_GET_VFS_INTERFACE):
        return provideVfs(*static_cast<retro_vfs_interface_info*>(data));
    case envId(RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE):
        // Null only asks whether this and GET_GAME_INFO_EXT are supported.
        if (data) {
            contentOverrides_ =
                copyContentOverrides(static_cast<const retro_system_content_info_override*>(data));
        }
        return true;
    case envId(RETRO_ENVIRONMENT_GET_GAME_INFO_EXT): {
        const auto* infos = gameInfoExt_.data();
        if (!infos || !data) return false; // only while loading
        *static_cast<const retro_game_info_ext**>(data) = infos;
        return true;
    }

    // --- Timing ---
    case envId(RETRO_ENVIRONMENT_SET_FRAME_TIME_CALLBACK):
        frameTime_ = *static_cast<const retro_frame_time_callback*>(data);
        return true;
    case envId(RETRO_ENVIRONMENT_GET_THROTTLE_STATE): {
        auto& state = *static_cast<retro_throttle_state*>(data);
        state.mode = throttle_.mode;
        state.rate = static_cast<float>(avInfo_.timing.fps * throttle_.speed);
        return true;
    }
    case envId(RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT):
        if (data) {
            *static_cast<retro_savestate_context*>(data) =
                stateUse_ != StateUse::Disk ? RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE
                                            : RETRO_SAVESTATE_CONTEXT_NORMAL;
        }
        return true;

    // --- Sound ---
    case envId(RETRO_ENVIRONMENT_SET_AUDIO_CALLBACK):
        if (data) {
            audioCallback_ = *static_cast<const retro_audio_callback*>(data);
            audioStateSent_ = false; // cores start out inactive; the next frame says otherwise
            audioDue_ = 0;
        }
        return true;
    case envId(RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK):
        bufferStatus_ = data ? *static_cast<const retro_audio_buffer_status_callback*>(data)
                             : retro_audio_buffer_status_callback{};
        return true;
    case envId(RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY): {
        const unsigned wanted =
            data ? std::min(*static_cast<const unsigned*>(data), kMaxRequestedLatencyMs) : 0;
        if (std::exchange(minimumAudioLatency_, wanted) != wanted && onAudioLatencyChanged) {
            onAudioLatencyChanged();
        }
        return true;
    }

    case envId(RETRO_ENVIRONMENT_GET_MICROPHONE_INTERFACE):
        return data &&
               provideMicrophone(*static_cast<retro_microphone_interface*>(data), openMicrophone);

    // --- Keyboard, name and lights ---
    case envId(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK):
        keyboard_ = *static_cast<const retro_keyboard_callback*>(data);
        keysDown_.clear();
        return true;
    case envId(RETRO_ENVIRONMENT_GET_USERNAME):
        // No name, so cores use their default: the account's name isn't theirs to put online.
        *static_cast<const char**>(data) = nullptr;
        return true;
    case envId(RETRO_ENVIRONMENT_GET_LED_INTERFACE):
        if (data) static_cast<retro_led_interface*>(data)->set_led_state = [](int, int) {};
        return true;

    default: return std::nullopt;
    }
}

void Session::onVideoRefresh(const void* data, unsigned width, unsigned height, std::size_t pitch) {
    if (data == RETRO_HW_FRAME_BUFFER_VALID && hwActive_) {
        hwHost_->frameReady(width, height, rotation_);
        const bool swap = (rotation_ & 1u) != 0;
        hwWidth_ = swap ? height : width;
        hwHeight_ = swap ? width : height;
        hwFrame_ = true;
        hwStale_ = true;
        frameUpdated_ = true;
        return;
    }
    if (!data || data == RETRO_HW_FRAME_BUFFER_VALID) return; // dupe: keep the previous frame
    if (rotation_ == 0) {
        video::convertFrame(data, width, height, pitch, pixelFormat_, frame_);
    } else {
        video::convertFrame(data, width, height, pitch, pixelFormat_, unrotated_);
        video::rotateFrame(unrotated_, rotation_, frame_);
    }
    hwFrame_ = false;
    frameUpdated_ = true;
}

std::size_t Session::onAudioBatch(const std::int16_t* data, std::size_t frames) {
    if (audioCallback_.callback) audioDue_ -= static_cast<double>(frames);
    if (netplayReplay_) return frames;
    audioHash_.update(data, frames * 2 * sizeof(std::int16_t));
    if (audioSink) audioSink(data, frames);
    return frames;
}

void Session::onInputPoll() {
    if (input_ && !netplayPads_ && movieMode() != MovieMode::Playing) input_->poll();
}

std::int16_t Session::onInputState(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (netplayPads_) {
        if (port >= netplayPads_->size() || device != RETRO_DEVICE_JOYPAD || index != 0) return 0;
        const auto bits = (*netplayPads_)[port];
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return std::bit_cast<std::int16_t>(bits);
        return id < 16 ? static_cast<std::int16_t>((bits >> id) & 1u) : 0;
    }
    const Movie::Input key{port, device, index, id};
    if (const auto value = movie_.input(key)) return *value;
    if (movieMode() == MovieMode::Playing) return 0;
    auto value = input_ ? input_->state(port, device, index, id) : std::int16_t{0};
    if (movie_.displayMode() != 0 && port == 0 && device == RETRO_DEVICE_JOYPAD) {
        if (id == RETRO_DEVICE_ID_JOYPAD_SELECT) value = 0;
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
            constexpr auto selects = 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
            value = std::bit_cast<std::int16_t>(
                static_cast<std::uint16_t>(std::bit_cast<std::uint16_t>(value) & ~selects));
        }
    }
    movie_.recordInput(key, value);
    return value;
}

} // namespace retroz::emu
