#include "app/CommandLine.h"

#include "platform/Platform.h"

#include <charconv>
#include <format>

namespace retroz {
namespace {

std::optional<int> parsePositiveInt(std::string_view text) {
    int value = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || ptr != text.data() + text.size() || value <= 0) return std::nullopt;
    return value;
}

} // namespace

ParseResult parseCommandLine(std::span<const std::string_view> args) {
    ParseResult result;
    Options& opt = result.options;
    bool optionsEnded = false;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];

        const bool isOption = !optionsEnded && arg.size() > 1 && arg.front() == '-';
        if (!isOption) {
            if (opt.romPath) {
                result.error = std::format("unexpected extra file argument '{}'", arg);
                return result;
            }
            opt.romPath = platform::pathFromUtf8(arg);
            continue;
        }

        if (arg == "--") {
            optionsEnded = true;
        } else if (arg == "-h" || arg == "--help") {
            opt.showHelp = true;
        } else if (arg == "--version") {
            opt.showVersion = true;
        } else if (arg == "-v" || arg == "--verbose") {
            opt.verbose = true;
        } else if (arg == "--smoke-frames") {
            if (i + 1 >= args.size()) {
                result.error = "--smoke-frames needs a number";
                return result;
            }
            const auto frames = parsePositiveInt(args[++i]);
            if (!frames) {
                result.error =
                    std::format("--smoke-frames expects a positive number, got '{}'", args[i]);
                return result;
            }
            opt.smokeFrames = *frames;
        } else {
            result.error = std::format("unknown option '{}'", arg);
            return result;
        }
    }
    return result;
}

std::string usageText(std::string_view programName) {
    return std::format(
        "Usage: {} [options] [rom]\n"
        "\n"
        "Opens a ROM and starts it immediately. Without a ROM, opens the file loader.\n"
        "\n"
        "Options:\n"
        "  -h, --help            Show this help and exit\n"
        "      --version         Show the version and exit\n"
        "  -v, --verbose         Enable debug logging\n"
        "      --smoke-frames N  Render N frames, then exit (for testing)\n"
        "  --                    Treat every following argument as a file\n",
        programName);
}

} // namespace retroz
