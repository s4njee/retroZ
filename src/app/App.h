#pragma once

#include "app/CommandLine.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace retroz {

namespace config {
struct Settings;
}
namespace emu {
struct ContentSelection;
}

// Owns the application lifetime: logging, SDL, the window and the main loop.
class App {
public:
    explicit App(Options options);

    // Runs until the user quits. Returns the process exit code.
    int run();

private:
    int runHeadless();
    int runWindowed();

    // Finds the system `rom` is for, or the one the player chose for it before. With --core an
    // unrecognized file isn't an error. Returns an error message, empty on success.
    std::string detectGame(const std::filesystem::path& rom, const config::Settings& settings,
                           emu::ContentSelection& selection) const;
    std::string applyGameSettings(const std::filesystem::path& rom,
                                  const config::Settings& settings,
                                  emu::ContentSelection& selection,
                                  std::string detectionError) const;
    // Chooses the core for a detected game: --core if given, otherwise by its system.
    // Returns an error message, empty on success.
    // `extraCoreDir` (SETUP PATHS > CORES) is searched first.
    std::string resolveCore(const emu::ContentSelection& selection, std::filesystem::path& core,
                            const std::filesystem::path& extraCoreDir,
                            std::string_view preferredCore = {}) const;

    Options options_;
    std::filesystem::path dataDir_;
    std::filesystem::path portableRoot_;
};

} // namespace retroz
