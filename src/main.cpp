#include "app/App.h"
#include "app/CommandLine.h"
#include "app/Version.h"

#include <SDL3/SDL_main.h> // provides the platform entry point (WinMain on Windows)

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

int main(int argc, char* argv[]) {
    // SDL3 hands us UTF-8 arguments on every platform, including Windows.
    std::vector<std::string_view> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    const auto result = retroz::parseCommandLine(args);
    if (!result.ok()) {
        std::fprintf(stderr, "retroz: %s\n\n%s", result.error.c_str(),
                     retroz::usageText("retroz").c_str());
        return 2;
    }
    if (result.options.showHelp) {
        std::fputs(retroz::usageText("retroz").c_str(), stdout);
        return 0;
    }
    if (result.options.showVersion) {
        std::printf("%s %s\n", retroz::kAppName, retroz::kVersion);
        return 0;
    }

    retroz::App app(result.options);
    return app.run();
}
