#include "platform/Eden.h"

#include "platform/Platform.h"
#include "util/File.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>

#if defined(__linux__) || defined(__APPLE__)
#include <unistd.h>
#endif

#include <format>
#include <vector>

namespace fs = std::filesystem;

namespace retroz::platform {

namespace {

bool canExecute(const fs::path& path) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) return false;
#if defined(_WIN32)
    return file::extensionLower(path) == "exe";
#elif defined(__linux__) || defined(__APPLE__)
    return access(path.c_str(), X_OK) == 0;
#else
    return false;
#endif
}

fs::path edenUserRoot() {
    if constexpr (currentOs() == Os::Windows) {
        if (const char* local = SDL_getenv("LOCALAPPDATA"); local && *local) {
            return pathFromUtf8(local);
        }
        const auto home = homeDir();
        if (home.empty()) return {};
        return home / "AppData/Local";
    } else {
        return homeDir();
    }
}

} // namespace

EdenExecutable findEden(const fs::path& configured, const fs::path& userRoot,
                        std::string_view searchPath, const fs::path& systemApplications) {
    constexpr bool macos = currentOs() == Os::MacOS;
    constexpr bool windows = currentOs() == Os::Windows;
    constexpr auto name = windows ? "eden.exe" : "eden";
    const fs::path bundleExecutable = "Contents/MacOS/eden";
    if (!configured.empty()) {
        if (configured.is_absolute()) {
            if (canExecute(configured)) return {configured, {}};
            if constexpr (macos) {
                if (configured.extension() == ".app") {
                    const auto executable = configured / bundleExecutable;
                    if (canExecute(executable)) return {executable, {}};
                }
            }
        }
        return {{},
                std::format("[paths] eden is not an absolute path to {}: {}",
                            macos     ? "eden.app or the Eden executable"
                            : windows ? "an .exe file"
                                      : "an executable file",
                            pathToUtf8(configured))};
    }
    std::vector<fs::path> defaults;
    if constexpr (macos) {
        if (!userRoot.empty())
            defaults.push_back(userRoot / "Applications/eden.app" / bundleExecutable);
        if (!systemApplications.empty()) {
            defaults.push_back(systemApplications / "eden.app" / bundleExecutable);
        }
    } else if (!userRoot.empty()) {
        defaults.push_back(userRoot / (windows ? "Programs/Eden/eden.exe" : ".local/bin/eden"));
    }
    for (const auto& executable : defaults) {
        if (canExecute(executable)) return {executable, {}};
    }
    while (!searchPath.empty()) {
        const auto next = searchPath.find(windows ? ';' : ':');
        auto dir = searchPath.substr(0, next);
        if constexpr (windows) {
            if (dir.size() >= 2 && dir.front() == '"' && dir.back() == '"')
                dir = dir.substr(1, dir.size() - 2);
        }
        std::error_code ec;
        if (!dir.empty()) {
            const auto candidate = fs::absolute(pathFromUtf8(dir) / name, ec);
            if (!ec && canExecute(candidate)) return {candidate, {}};
        }
        if (next == std::string_view::npos) break;
        searchPath.remove_prefix(next + 1);
    }
    std::string searched;
    for (const auto& path : defaults) searched += pathToUtf8(path) + ", ";
    return {{},
            std::format("Eden not found in {}PATH. From a retroZ checkout, run:\n"
                        "  {} tools/install-eden.py\n"
                        "For a custom install, set [paths] eden in retroz.cfg.",
                        searched, windows ? "python" : "python3")};
}

EdenProcess::~EdenProcess() {
    if (process_) SDL_DestroyProcess(process_);
}

std::string EdenProcess::start(const fs::path& configured, const fs::path& game) {
    if (process_) return "Eden is already running.";

    std::error_code ec;
    const auto absolute = fs::absolute(game, ec);
    if (ec || !fs::is_regular_file(absolute, ec)) {
        return std::format("Switch file not found: {}", pathToUtf8(game));
    }
    const char* pathEnv = SDL_getenv("PATH");
    const auto executable = findEden(configured, edenUserRoot(), pathEnv ? pathEnv : "");
    if (!executable.error.empty()) return executable.error;

    const auto binary = pathToUtf8(executable.path);
    const auto title = pathToUtf8(absolute);
    const char* args[] = {binary.c_str(), "--game", title.c_str(), nullptr};
    process_ = SDL_CreateProcess(args, false);
    if (!process_) return std::format("Could not start Eden at {}: {}", binary, SDL_GetError());
    return {};
}

std::optional<int> EdenProcess::pollExit() {
    int code = 0;
    if (!process_ || !SDL_WaitProcess(process_, false, &code)) return std::nullopt;
    SDL_DestroyProcess(process_);
    process_ = nullptr;
    return code;
}

} // namespace retroz::platform
