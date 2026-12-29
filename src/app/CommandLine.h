#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace retroz {

struct Options {
    std::optional<std::filesystem::path> romPath;
    std::optional<std::filesystem::path> corePath; // overrides automatic core selection
    std::optional<std::filesystem::path> saveDir;  // overrides <user data>/saves
    std::optional<bool> vulkanPresenter;           // overrides the display backend in retroz.cfg
    std::optional<std::filesystem::path> dataDir;  // overrides the active user profile
    bool verbose = false;
    bool showHelp = false;
    bool showVersion = false;
    bool gameMode = false;
    // Run this many frames, then exit. 0 = run until the window is closed.
    int frames = 0;
    // Run the core without a window or audio device (requires a ROM and --frames).
    bool headless = false;
    // Print hashes of the last frame and all audio on exit.
    bool printHash = false;
};

struct ParseResult {
    Options options;
    std::string error; // empty on success

    bool ok() const { return error.empty(); }
};

// Parses arguments, excluding argv[0]. Arguments are UTF-8.
ParseResult parseCommandLine(std::span<const std::string_view> args);

std::string usageText(std::string_view programName);

} // namespace retroz
