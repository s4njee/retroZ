// Runs another command-line program in the background and reads what it prints. Skyscraper is one
// (library/Scraper.h).
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct SDL_Process;

namespace retroz::platform {

class Program {
public:
    Program() = default;
    // Leaves the program running.
    ~Program();
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // `command` is the program's path and its arguments, as UTF-8. It gets nothing to read, and
    // where the system allows it, it thinks it writes to a terminal: otherwise it would keep its
    // output back until there is a lot. Returns an error message, or empty.
    std::string start(const std::vector<std::string>& command);
    bool running() const { return running_; }

    // What it has printed since the last call, both its output and its errors. Waits for
    // something until `wait` is over.
    std::string read(std::chrono::milliseconds wait);
    // Its exit code, once, when it has ended; -1 if it was stopped by force or crashed. There may
    // still be something to read.
    std::optional<int> pollExit();

    // Asks it to stop, as Ctrl+C does in a terminal. On Windows this is kill().
    void interrupt();
    void kill();

private:
    bool running_ = false;
#if defined(_WIN32)
    SDL_Process* process_ = nullptr;
#else
    std::int64_t pid_ = 0;
    int ours_ = -1; // our end of its terminal
#endif
};

// Finds Skyscraper: `configured` if it is set (then nothing else is looked at), or in the folders
// it is usually installed in and those of `searchPath`, which is the PATH variable's value. An app
// started from a Mac's Finder has hardly any PATH, which is why the folders are known here.
// Empty if there is none.
std::filesystem::path findSkyscraper(const std::filesystem::path& configured,
                                     const std::filesystem::path& home, std::string_view searchPath,
                                     const std::vector<std::filesystem::path>& usual);
std::filesystem::path findSkyscraper(const std::filesystem::path& configured);

} // namespace retroz::platform
