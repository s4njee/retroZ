#pragma once

#include "app/CommandLine.h"

#include <filesystem>
#include <string>

namespace retroz {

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

    // Chooses the core for `rom`: --core if given, otherwise by the ROM's system.
    // Returns an error message, empty on success.
    // `extraCoreDir` (SETUP PATHS > CORES) is searched first.
    std::string resolveCore(const std::filesystem::path& rom, std::filesystem::path& core,
                            emu::ContentSelection& selection,
                            const std::filesystem::path& extraCoreDir) const;

    Options options_;
    std::filesystem::path dataDir_;
};

} // namespace retroz
