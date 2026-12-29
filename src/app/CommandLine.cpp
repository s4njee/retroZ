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

    // Fetches the value following an option, or records an error.
    auto takeValue = [&](std::size_t& i, std::string_view name) -> std::optional<std::string_view> {
        if (i + 1 >= args.size()) {
            result.error = std::format("{} needs a value", name);
            return std::nullopt;
        }
        return args[++i];
    };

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
        } else if (arg == "--headless") {
            opt.headless = true;
        } else if (arg == "--game-mode") {
            opt.gameMode = true;
        } else if (arg == "--renderer") {
            const auto value = takeValue(i, arg);
            if (!value) return result;
            if (*value != "vulkan" && *value != "opengl") {
                result.error = "--renderer expects vulkan or opengl";
                return result;
            }
            opt.vulkanPresenter = *value == "vulkan";
        } else if (arg == "--hash") {
            opt.printHash = true;
        } else if (arg == "--frames") {
            const auto value = takeValue(i, arg);
            if (!value) return result;
            const auto frames = parsePositiveInt(*value);
            if (!frames) {
                result.error = std::format("--frames expects a positive number, got '{}'", *value);
                return result;
            }
            opt.frames = *frames;
        } else if (arg == "--core") {
            const auto value = takeValue(i, arg);
            if (!value) return result;
            opt.corePath = platform::pathFromUtf8(*value);
        } else if (arg == "--data-dir") {
            const auto value = takeValue(i, arg);
            if (!value) return result;
            if (value->empty()) {
                result.error = "--data-dir needs a non-empty path";
                return result;
            }
            opt.dataDir = platform::pathFromUtf8(*value);
        } else if (arg == "--save-dir") {
            const auto value = takeValue(i, arg);
            if (!value) return result;
            opt.saveDir = platform::pathFromUtf8(*value);
        } else {
            result.error = std::format("unknown option '{}'", arg);
            return result;
        }
    }

    if (opt.headless && !opt.showHelp && !opt.showVersion) {
        if (!opt.romPath) {
            result.error = "--headless needs a ROM";
        } else if (opt.frames == 0) {
            result.error = "--headless needs --frames N";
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
        "      --core NAME|PATH  Use this libretro core instead of choosing one\n"
        "      --data-dir DIR    Store settings and user data in DIR\n"
        "      --save-dir DIR    Store battery saves in DIR\n"
        "      --frames N        Run N frames, then exit\n"
        "      --headless        Run without a window or sound (needs a ROM and --frames)\n"
        "      --game-mode       Start fullscreen with integer scaling (for Steam Game Mode)\n"
        "      --renderer NAME   Select the vulkan or opengl display backend\n"
        "      --hash            Print hashes of the last frame and the audio on exit\n"
        "  --                    Treat every following argument as a file\n",
        programName);
}

} // namespace retroz
