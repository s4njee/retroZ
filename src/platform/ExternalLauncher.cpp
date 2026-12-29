#include "platform/ExternalLauncher.h"

#include "util/File.h"
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <format>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::platform {
namespace {

using namespace std::string_view_literals;
constexpr std::array kSwitchFiles{"nro"sv, "nsp"sv, "xci"sv};
constexpr std::array kPS2Files{"iso"sv, "chd"sv, "cue"sv, "bin"sv, "img"sv, "m3u"sv, "zso"sv};
constexpr std::array k3DSFiles{"3ds"sv, "cci"sv, "cxi"sv, "3dsx"sv, "zcci"sv, "zcxi"sv, "z3dsx"sv};
constexpr std::array kEdenNames{"eden"sv};
constexpr std::array kPCSX2Names{"pcsx2-qt"sv, "pcsx2"sv, "PCSX2"sv};
constexpr std::array kAzaharNames{"azahar"sv, "Azahar"sv};
constexpr std::array kEdenArgs{"--game"sv};
constexpr std::array kPCSX2Args{"-batch"sv, "--"sv};

struct LaunchSpec {
    ExternalEmulator info;
    std::span<const std::string_view> binaries;
    std::span<const std::string_view> arguments;
    std::string_view bundle;
    std::string_view windowsDir;
    std::string_view flatpak;
    std::string_view install;
};

constexpr std::array kEmulators{
    LaunchSpec{{EmulatorId::Eden, "Eden", "Switch", "eden", kSwitchFiles},
               kEdenNames,
               kEdenArgs,
               "eden.app",
               "Eden",
               "",
               "From a retroZ checkout, run:\n  python3 tools/install-eden.py"},
    LaunchSpec{{EmulatorId::PCSX2, "PCSX2", "PlayStation 2", "pcsx2", kPS2Files},
               kPCSX2Names,
               kPCSX2Args,
               "PCSX2.app",
               "PCSX2",
               "net.pcsx2.PCSX2",
               "Install PCSX2 from pcsx2.net, or put a compatible PS2 core in your cores folder."},
    LaunchSpec{
        {EmulatorId::Azahar, "Azahar", "Nintendo 3DS", "azahar", k3DSFiles},
        kAzaharNames,
        {},
        "Azahar.app",
        "Azahar",
        "org.azahar_emu.Azahar",
        "Install Azahar from azahar-emu.org, or put its libretro core in your cores folder."}};

const LaunchSpec& launchSpec(EmulatorId id) { return kEmulators[static_cast<std::size_t>(id)]; }

bool canExecute(const fs::path& path) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) return false;
#if defined(_WIN32)
    return file::extensionLower(path) == "exe";
#else
    return access(path.c_str(), X_OK) == 0;
#endif
}

fs::path environmentPath(const char* name) {
    const char* value = SDL_getenv(name);
    return value ? pathFromUtf8(value) : fs::path{};
}

fs::path pathBinary(std::string_view searchPath, std::span<const std::string_view> names) {
    constexpr auto separator = currentOs() == Os::Windows ? ';' : ':';
    while (!searchPath.empty()) {
        const auto next = searchPath.find(separator);
        auto dir = searchPath.substr(0, next);
        if (dir.size() > 1 && dir.starts_with('"') && dir.ends_with('"')) {
            dir.remove_prefix(1);
            dir.remove_suffix(1);
        }
        for (const auto name : names) {
            std::error_code ec;
            if (dir.empty()) continue;
            auto binary = pathFromUtf8(name);
            if (currentOs() == Os::Windows) binary += ".exe";
            const auto candidate = fs::absolute(pathFromUtf8(dir) / binary, ec);
            if (!ec && canExecute(candidate)) return candidate;
        }
        if (next == std::string_view::npos) break;
        searchPath.remove_prefix(next + 1);
    }
    return {};
}

} // namespace

const ExternalEmulator& emulator(EmulatorId id) { return launchSpec(id).info; }

EmulatorExecutable findEmulator(EmulatorId id, const fs::path& configured, const fs::path& home,
                                std::string_view searchPath, const fs::path& applications,
                                const fs::path& localPrograms, const fs::path& flatpakSystem) {
    const auto& spec = launchSpec(id);
    const auto bundleBinary = [&](const fs::path& bundle) -> fs::path {
        for (const auto name : spec.binaries) {
            const auto binary = bundle / "Contents/MacOS" / pathFromUtf8(name);
            if (canExecute(binary)) return binary;
        }
        return {};
    };
    if (!configured.empty()) {
        if (configured.is_absolute()) {
            if (canExecute(configured)) return {configured, {}, {}};
            if (currentOs() == Os::MacOS && configured.extension() == ".app") {
                if (const auto binary = bundleBinary(configured); !binary.empty()) {
                    return {binary, {}, {}};
                }
            }
        }
        return {{},
                {},
                std::format("[paths] {} must be an absolute path to {}: {}", spec.info.key,
                            currentOs() == Os::MacOS ? "the executable or app bundle"
                                                     : "an executable file",
                            pathToUtf8(configured))};
    }

    std::string searched;
    if (currentOs() == Os::MacOS) {
        for (const auto& dir : {home.empty() ? fs::path{} : home / "Applications", applications}) {
            if (dir.empty()) continue;
            const auto bundle = dir / pathFromUtf8(spec.bundle);
            if (const auto binary = bundleBinary(bundle); !binary.empty()) return {binary, {}, {}};
            searched += pathToUtf8(bundle) + ", ";
        }
    } else if (currentOs() == Os::Windows) {
        if (id == EmulatorId::Eden && !localPrograms.empty()) {
            const auto managed = localPrograms / "retroZ/Eden/eden.exe";
            if (canExecute(managed)) return {managed, {}, {}};
            searched += pathToUtf8(managed) + ", ";
        }
        for (const auto& dir : {localPrograms, applications}) {
            if (dir.empty()) continue;
            for (const auto name : spec.binaries) {
                auto binary = dir / pathFromUtf8(spec.windowsDir) / pathFromUtf8(name);
                binary += ".exe";
                if (canExecute(binary)) return {binary, {}, {}};
                searched += pathToUtf8(binary) + ", ";
            }
        }
    } else if (!home.empty()) {
        for (const auto name : spec.binaries) {
            const auto binary = home / ".local/bin" / pathFromUtf8(name);
            if (canExecute(binary)) return {binary, {}, {}};
            searched += pathToUtf8(binary) + ", ";
            auto image = home / "Applications" / pathFromUtf8(name);
            image += ".AppImage";
            if (canExecute(image)) return {image, {}, {}};
        }
    }
    if (const auto binary = pathBinary(searchPath, spec.binaries); !binary.empty()) {
        return {binary, {}, {}};
    }
    if (currentOs() == Os::Linux && !spec.flatpak.empty()) {
        constexpr std::array kFlatpak{"flatpak"sv};
        const auto flatpak = pathBinary(searchPath, kFlatpak);
        for (const auto& root :
             {home.empty() ? fs::path{} : home / ".local/share/flatpak", flatpakSystem}) {
            if (root.empty() || flatpak.empty()) continue;
            std::error_code ec;
            if (fs::is_directory(root / "app" / pathFromUtf8(spec.flatpak) / "current/active",
                                 ec)) {
                return {flatpak, {"run", std::string(spec.flatpak)}, {}};
            }
        }
    }
    return {{},
            {},
            std::format("{} not found in {}PATH. {}\n"
                        "For a custom install, set [paths] {} in retroz.cfg.",
                        spec.info.name, searched, spec.install, spec.info.key)};
}

ExternalLauncher::~ExternalLauncher() {
    if (process_) SDL_DestroyProcess(process_);
}

std::string ExternalLauncher::start(EmulatorId id, const fs::path& configured,
                                    const fs::path& game) {
    const auto& spec = launchSpec(id);
    if (process_) return "An external emulator is already running.";
    std::error_code ec;
    const auto absolute = fs::absolute(game, ec);
    if (ec || !fs::is_regular_file(absolute, ec)) {
        return std::format("{} file not found: {}", spec.info.system, pathToUtf8(game));
    }
    if (std::ranges::find(spec.info.extensions, file::extensionLower(absolute)) ==
        spec.info.extensions.end()) {
        return std::format("{} cannot open this file type.", spec.info.name);
    }
    const char* searchPath = SDL_getenv("PATH");
    fs::path applications = "/Applications";
    fs::path localPrograms;
    if (currentOs() == Os::Windows) {
        applications = environmentPath("ProgramFiles");
        if (auto local = environmentPath("LOCALAPPDATA"); !local.empty()) {
            localPrograms = local / "Programs";
        }
    }
    auto executable = findEmulator(id, configured, homeDir(), searchPath ? searchPath : "",
                                   applications, localPrograms);
    if (!executable.error.empty()) return executable.error;

    const auto binary = pathToUtf8(executable.path);
    std::vector<std::string> arguments{binary};
    if (!executable.prefix.empty()) {
        // Flatpak needs access to the disc's siblings as well as the selected file.
        arguments.push_back(executable.prefix.front());
        arguments.push_back(std::format("--filesystem={}:ro", pathToUtf8(absolute.parent_path())));
        arguments.push_back(executable.prefix.back());
    }
    for (const auto arg : spec.arguments) arguments.emplace_back(arg);
    arguments.push_back(pathToUtf8(absolute));
    std::vector<const char*> argv;
    argv.reserve(arguments.size() + 1);
    for (const auto& argument : arguments) argv.push_back(argument.c_str());
    argv.push_back(nullptr);
    process_ = SDL_CreateProcess(argv.data(), false);
    if (!process_) {
        return std::format("Could not start {} at {}: {}", spec.info.name, binary, SDL_GetError());
    }
    return {};
}

std::optional<int> ExternalLauncher::pollExit() {
    int code = 0;
    if (!process_ || !SDL_WaitProcess(process_, false, &code)) return std::nullopt;
    SDL_DestroyProcess(process_);
    process_ = nullptr;
    return code;
}

} // namespace retroz::platform
