// Finds the games in the player's folders.
//
// A scan lists folders and reads names, sizes and dates. It opens a file only when nothing else
// says which console it is for, or to see which discs a .cue or .m3u stands for, and never one
// that is still in the cloud, since that would download it.
#pragma once

#include "library/Library.h"
#include "platform/Platform.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace retroz::library {

// What the contents of a file say about its console.
struct Contents {
    bool game = false;   // retroZ can play it
    std::string console; // empty if more than one console could be meant
};
Contents identifyContents(const std::filesystem::path& path);

struct ScanRequest {
    std::vector<std::filesystem::path> folders;
    // The last index. Its games aren't opened again unless they changed, and those of a folder
    // or subfolder that can't be read now (an unplugged drive) are kept.
    Index previous = {};
    // How to look at files. Tests replace these.
    std::function<std::optional<platform::FileInfo>(const std::filesystem::path&)> info =
        platform::fileInfo;
    std::function<Contents(const std::filesystem::path&)> identify = identifyContents;
};

struct ScanResult {
    Index index;
    std::vector<std::filesystem::path> unavailable; // folders from the request that can't be read
    std::vector<std::filesystem::path> unreadable;  // folders inside them that can't
    bool cancelled = false;                         // `index` is incomplete: don't use it
};

struct ScanProgress {
    std::atomic<bool> cancel = false;
    std::atomic<std::size_t> found = 0;
};

ScanResult scan(const ScanRequest& request, ScanProgress& progress);

// The console a folder is for, by its name: a system's key or name, or what Skyscraper and other
// front ends call it ("gc"), or a long one like "Nintendo - GameCube". Empty for any other folder.
std::string consoleForFolder(std::string_view name);

// Runs one scan at a time on its own thread.
class Scanner {
public:
    Scanner() = default;
    ~Scanner() { stop(); }
    Scanner(const Scanner&) = delete;
    Scanner& operator=(const Scanner&) = delete;

    void start(ScanRequest request); // stops a scan that is still going first
    void stop();                     // waits for the thread, and drops its result
    bool running() const { return thread_.joinable(); }
    std::size_t found() const { return progress_ ? progress_->found.load() : 0; }
    // The finished scan, once; nullopt while it is going or when there is none.
    std::optional<ScanResult> poll();

private:
    std::unique_ptr<ScanProgress> progress_;
    std::atomic<bool> done_ = false;
    ScanResult result_; // the thread's until done_
    std::thread thread_;
};

} // namespace retroz::library
