#pragma once

#include <filesystem>
#include <format>
#include <functional>
#include <string_view>
#include <utility>

// Process-wide logging.
//
// Messages go to every registered sink. Built-in sinks: stderr and an optional log file.
// All functions are thread-safe (the audio thread will log too).
namespace retroz::log {

enum class Level { Debug, Info, Warn, Error };

std::string_view levelName(Level level);

void setLevel(Level level);
Level level();
bool enabled(Level level);

// A sink receives the level and the unformatted message (no timestamp, no newline).
using Sink = std::function<void(Level, std::string_view message)>;
using SinkId = int;

SinkId addSink(Sink sink);
void removeSink(SinkId id);

void setStderrEnabled(bool enabled);

// Opens (truncates) a log file and writes every subsequent message to it.
// Returns false if the file could not be opened. Calling again replaces the previous file.
bool openFile(const std::filesystem::path& path);
void closeFile();

// Routes SDL's own log output (SDL_Log, SDL_LogError, ...) through this logger.
void installSdlBridge();

void write(Level level, std::string_view message);

// Formats one line the way the built-in sinks print it, e.g. "[   1.234] [info ] hello".
std::string formatLine(double secondsSinceStart, Level level, std::string_view message);

template <typename... Args>
void debug(std::format_string<Args...> fmt, Args&&... args) {
    if (enabled(Level::Debug)) write(Level::Debug, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args) {
    if (enabled(Level::Info)) write(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
    if (enabled(Level::Warn)) write(Level::Warn, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
    if (enabled(Level::Error)) write(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}

} // namespace retroz::log
