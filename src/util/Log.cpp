#include "util/Log.h"

#include <SDL3/SDL_log.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>

namespace retroz::log {
namespace {

using Clock = std::chrono::steady_clock;

struct State {
    std::mutex mutex;
    std::map<SinkId, Sink> sinks;
    SinkId nextId = 1;
    bool stderrEnabled = true;
    std::ofstream file;
    Clock::time_point start = Clock::now();
};

State& state() {
    static State s;
    return s;
}

std::atomic<Level> g_level{Level::Info};

Level fromSdlPriority(SDL_LogPriority priority) {
    switch (priority) {
    case SDL_LOG_PRIORITY_TRACE:
    case SDL_LOG_PRIORITY_VERBOSE:
    case SDL_LOG_PRIORITY_DEBUG: return Level::Debug;
    case SDL_LOG_PRIORITY_INFO: return Level::Info;
    case SDL_LOG_PRIORITY_WARN: return Level::Warn;
    default: return Level::Error;
    }
}

void sdlLogCallback(void* /*userdata*/, int /*category*/, SDL_LogPriority priority,
                    const char* message) {
    const Level lvl = fromSdlPriority(priority);
    if (enabled(lvl)) write(lvl, std::format("[SDL] {}", message ? message : ""));
}

} // namespace

std::string_view levelName(Level level) {
    switch (level) {
    case Level::Debug: return "debug";
    case Level::Info: return "info";
    case Level::Warn: return "warn";
    case Level::Error: return "error";
    }
    return "?";
}

void setLevel(Level level) { g_level.store(level, std::memory_order_relaxed); }

Level level() { return g_level.load(std::memory_order_relaxed); }

bool enabled(Level lvl) { return static_cast<int>(lvl) >= static_cast<int>(level()); }

SinkId addSink(Sink sink) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    const SinkId id = s.nextId++;
    s.sinks.emplace(id, std::move(sink));
    return id;
}

void removeSink(SinkId id) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.sinks.erase(id);
}

void setStderrEnabled(bool enable) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.stderrEnabled = enable;
}

bool openFile(const std::filesystem::path& path) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.file.is_open()) s.file.close();
    s.file.open(path, std::ios::out | std::ios::trunc);
    return s.file.is_open();
}

void closeFile() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.file.is_open()) s.file.close();
}

void installSdlBridge() { SDL_SetLogOutputFunction(sdlLogCallback, nullptr); }

std::string formatLine(double secondsSinceStart, Level lvl, std::string_view message) {
    return std::format("[{:8.3f}] [{:<5}] {}", secondsSinceStart, levelName(lvl), message);
}

void write(Level lvl, std::string_view message) {
    if (!enabled(lvl)) return;

    auto& s = state();
    std::lock_guard lock(s.mutex);

    const double seconds = std::chrono::duration<double>(Clock::now() - s.start).count();
    const std::string line = formatLine(seconds, lvl, message);

    if (s.stderrEnabled) {
        std::fwrite(line.data(), 1, line.size(), stderr);
        std::fputc('\n', stderr);
    }
    if (s.file.is_open()) {
        s.file << line << '\n';
        s.file.flush(); // keep the log useful if we crash
    }
    for (auto& [id, sink] : s.sinks) sink(lvl, message);
}

} // namespace retroz::log
