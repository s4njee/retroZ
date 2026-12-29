#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

struct SDL_Process;

namespace retroz::platform {

struct EdenExecutable {
    std::filesystem::path path;
    std::string error;
};

// A configured path is authoritative. On macOS it can also name Eden's app bundle.
// userRoot is the home folder on Unix and LocalAppData on Windows.
EdenExecutable findEden(const std::filesystem::path& configured, const std::filesystem::path& userRoot,
                        std::string_view searchPath,
                        const std::filesystem::path& systemApplications = "/Applications");

class EdenProcess {
public:
    EdenProcess() = default;
    EdenProcess(const EdenProcess&) = delete;
    EdenProcess& operator=(const EdenProcess&) = delete;
    ~EdenProcess(); // Releases tracking without terminating Eden.

    std::string start(const std::filesystem::path& configured, const std::filesystem::path& game);
    bool active() const { return process_ != nullptr; }
    std::optional<int> pollExit(); // Empty until the child exits.

private:
    SDL_Process* process_ = nullptr;
};

} // namespace retroz::platform
