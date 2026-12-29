#pragma once

#include "platform/Platform.h"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct SDL_Process;

namespace retroz::platform {

enum class EmulatorId { Eden, PCSX2, Azahar };

struct ExternalEmulator {
    EmulatorId id;
    std::string_view name;
    std::string_view system;
    std::string_view key;
    std::span<const std::string_view> extensions;
};

const ExternalEmulator& emulator(EmulatorId id);

struct EmulatorExecutable {
    std::filesystem::path path;
    std::vector<std::string> prefix;
    std::string error;
};

// Search the explicit override, user installs, PATH and installed Flatpaks in that order.
// The location arguments also allow callers to test the search without touching user installs.
EmulatorExecutable findEmulator(EmulatorId id, const std::filesystem::path& configured,
                                const std::filesystem::path& home, std::string_view searchPath,
                                const std::filesystem::path& applications = "/Applications",
                                const std::filesystem::path& localPrograms = {},
                                const std::filesystem::path& flatpakSystem = "/var/lib/flatpak");

class ExternalLauncher {
public:
    ExternalLauncher() = default;
    ExternalLauncher(const ExternalLauncher&) = delete;
    ExternalLauncher& operator=(const ExternalLauncher&) = delete;
    ~ExternalLauncher(); // Releases tracking without terminating the emulator.

    std::string start(EmulatorId id, const std::filesystem::path& configured,
                      const std::filesystem::path& game);
    bool active() const { return process_ != nullptr; }
    std::optional<int> pollExit();

private:
    SDL_Process* process_ = nullptr;
};

} // namespace retroz::platform
