#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace retroz {

struct Options {
    std::optional<std::filesystem::path> romPath;
    bool verbose = false;
    bool showHelp = false;
    bool showVersion = false;
    // Developer/CI option: render this many frames, then exit. 0 = run until closed.
    int smokeFrames = 0;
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
