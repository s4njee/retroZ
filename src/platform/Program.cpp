#include "platform/Program.h"

#include "platform/Platform.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <format>
#include <system_error>
#include <utility>

#if !defined(_WIN32)
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <crt_externs.h> // a library can't name `environ` there
#else
extern char** environ;
#endif
#endif

namespace fs = std::filesystem;

namespace retroz::platform {

#if defined(_WIN32)

Program::~Program() {
    if (process_) SDL_DestroyProcess(process_);
}

std::string Program::start(const std::vector<std::string>& command) {
    if (running_) return "It is running already.";
    if (process_) SDL_DestroyProcess(std::exchange(process_, nullptr));
    std::vector<const char*> args;
    for (const auto& arg : command) args.push_back(arg.c_str());
    args.push_back(nullptr);
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    process_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process_) return SDL_GetError();
    running_ = true;
    return {};
}

std::string Program::read(std::chrono::milliseconds wait) {
    std::string out;
    if (!process_) return out;
    SDL_IOStream* stream = SDL_GetProcessOutput(process_);
    const auto until = std::chrono::steady_clock::now() + wait;
    std::array<char, 4096> buffer;
    for (;;) {
        const std::size_t got = stream ? SDL_ReadIO(stream, buffer.data(), buffer.size()) : 0;
        out.append(buffer.data(), got);
        if (got == buffer.size()) continue;
        if (!out.empty() || std::chrono::steady_clock::now() >= until) return out;
        SDL_Delay(10);
    }
}

std::optional<int> Program::pollExit() {
    int code = 0;
    if (!running_ || !SDL_WaitProcess(process_, false, &code)) return std::nullopt;
    running_ = false;
    return code;
}

void Program::interrupt() { kill(); }

void Program::kill() {
    if (running_) SDL_KillProcess(process_, true);
}

#else

namespace {

// Both ends of a new terminal, or -1 for both.
void openTerminal(int& ours, int& theirs) {
    // O_NOCTTY: it must not become retroZ's own terminal, whose end would end retroZ.
    ours = posix_openpt(O_RDWR | O_NOCTTY);
    if (ours < 0) return;
    std::array<char, 128> name{};
    if (grantpt(ours) == 0 && unlockpt(ours) == 0 &&
        ptsname_r(ours, name.data(), name.size()) == 0) {
        theirs = open(name.data(), O_RDWR | O_NOCTTY | O_CLOEXEC);
    }
    if (theirs < 0) close(std::exchange(ours, -1));
}

} // namespace

Program::~Program() {
    if (ours_ >= 0) close(ours_);
}

std::string Program::start(const std::vector<std::string>& command) {
    if (running_) return "It is running already.";
    if (command.empty()) return "There is nothing to start.";
    if (ours_ >= 0) close(std::exchange(ours_, -1));

    int theirs = -1;
    openTerminal(ours_, theirs);
    if (theirs < 0) { // as in some containers
        std::array<int, 2> ends{-1, -1};
        if (pipe(ends.data()) != 0) return std::generic_category().message(errno);
        ours_ = ends[0];
        theirs = ends[1];
    }
    fcntl(theirs, F_SETFD, FD_CLOEXEC);
    fcntl(ours_, F_SETFD, FD_CLOEXEC);
    fcntl(ours_, F_SETFL, O_NONBLOCK);

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&files, theirs, STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&files, theirs, STDERR_FILENO);
    // A group of its own, as a shell gives it: Ctrl+C reaches what a wrapper script started too,
    // and one meant for retroZ doesn't reach it.
    posix_spawnattr_t how;
    posix_spawnattr_init(&how);
    posix_spawnattr_setpgroup(&how, 0);
    sigset_t signals;
    sigemptyset(&signals);
    posix_spawnattr_setsigmask(&how, &signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGPIPE);
    posix_spawnattr_setsigdefault(&how, &signals);
    posix_spawnattr_setflags(&how, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK |
                                       POSIX_SPAWN_SETSIGDEF);

    std::vector<std::string> copy = command;
    std::vector<char*> args;
    args.reserve(copy.size() + 1);
    for (auto& arg : copy) args.push_back(arg.data());
    args.push_back(nullptr);
#if defined(__APPLE__)
    char** environment = *_NSGetEnviron();
#else
    char** environment = environ;
#endif
    pid_t pid = 0;
    const int error = posix_spawn(&pid, args[0], &files, &how, args.data(), environment);
    posix_spawnattr_destroy(&how);
    posix_spawn_file_actions_destroy(&files);
    close(theirs);
    if (error != 0) {
        close(std::exchange(ours_, -1));
        return std::generic_category().message(error);
    }
    pid_ = pid;
    running_ = true;
    return {};
}

std::string Program::read(std::chrono::milliseconds wait) {
    std::string out;
    if (ours_ < 0) return out;
    pollfd ready{ours_, POLLIN, 0};
    if (poll(&ready, 1, static_cast<int>(wait.count())) <= 0) return out;
    std::array<char, 4096> buffer;
    for (;;) {
        const auto got = ::read(ours_, buffer.data(), buffer.size());
        if (got < 0 && errno == EINTR) continue;
        if (got > 0) {
            out.append(buffer.data(), static_cast<std::size_t>(got));
            continue;
        }
        // Closed at the other end: there is nothing more to wait for, so don't spin.
        if (out.empty() && (got == 0 || errno != EAGAIN)) {
            poll(nullptr, 0, static_cast<int>(std::min<std::int64_t>(wait.count(), 10)));
        }
        return out;
    }
}

std::optional<int> Program::pollExit() {
    int status = 0;
    if (!running_ || waitpid(static_cast<pid_t>(pid_), &status, WNOHANG) == 0) return std::nullopt;
    running_ = false;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

void Program::interrupt() { // NOLINT(readability-make-member-function-const)
    if (running_) ::kill(static_cast<pid_t>(-pid_), SIGINT);
}

void Program::kill() { // NOLINT(readability-make-member-function-const)
    if (running_) ::kill(static_cast<pid_t>(-pid_), SIGKILL);
}

#endif

namespace {

bool canRun(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return false;
#if defined(_WIN32)
    return true;
#else
    return access(path.c_str(), X_OK) == 0;
#endif
}

// The program in `folder`, or an AppImage as it was downloaded: Skyscraper-3.21.2-x86_64.AppImage.
fs::path skyscraperIn(const fs::path& folder) {
    if (!folder.is_absolute()) return {};
    constexpr bool windows = currentOs() == Os::Windows;
    if (const auto usual = folder / (windows ? "Skyscraper.exe" : "Skyscraper"); canRun(usual)) {
        return usual;
    }
    fs::path newest;
    if (currentOs() != Os::Linux) return newest;
    std::error_code ec;
    fs::directory_iterator entry(folder, ec);
    for (const fs::directory_iterator end; !ec && entry != end; entry.increment(ec)) {
        const auto name = pathToUtf8(entry->path().filename());
        if (name.starts_with("Skyscraper") && name.ends_with(".AppImage") &&
            entry->path() > newest && canRun(entry->path())) {
            newest = entry->path();
        }
    }
    return newest;
}

} // namespace

fs::path findSkyscraper(const fs::path& configured, const fs::path& home,
                        std::string_view searchPath, const std::vector<fs::path>& usual) {
    if (!configured.empty()) {
        return configured.is_absolute() && canRun(configured) ? configured : fs::path();
    }
    std::vector<fs::path> folders;
    if (!home.empty()) {
        folders = {home / ".local/bin", home / "bin", home / "Applications"};
    }
    folders.insert(folders.end(), usual.begin(), usual.end());
    constexpr char kBetween = currentOs() == Os::Windows ? ';' : ':';
    while (!searchPath.empty()) {
        const auto next = searchPath.find(kBetween);
        if (next != 0) folders.push_back(pathFromUtf8(searchPath.substr(0, next)));
        if (next == std::string_view::npos) break;
        searchPath.remove_prefix(next + 1);
    }
    for (const auto& folder : folders) {
        if (auto found = skyscraperIn(folder); !found.empty()) return found;
    }
    return {};
}

fs::path findSkyscraper(const fs::path& configured) {
    const char* path = SDL_getenv("PATH");
    return findSkyscraper(
        configured, homeDir(), path ? path : "",
        {"/usr/local/bin", "/opt/homebrew/bin", "/opt/retropie/supplementary/skyscraper"});
}

} // namespace retroz::platform
