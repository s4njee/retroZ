#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// The only place in retroZ allowed to contain OS-specific code (#ifdef _WIN32 / __APPLE__ ...).
//
// Pure functions take the target OS and input directories as parameters so every OS's rules
// can be unit-tested on any host. The no-argument overloads apply them to the running system.
namespace retroz::platform {

enum class Os { Linux, Windows, MacOS };
std::string_view coreCatalogPlatform();
bool gamescopeSession();

constexpr Os currentOs() {
#if defined(_WIN32)
    return Os::Windows;
#elif defined(__APPLE__)
    return Os::MacOS;
#else
    return Os::Linux;
#endif
}

constexpr bool arm64() {
#if defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    return true;
#else
    return false;
#endif
}

std::string_view osName(Os os);

// ".dll", ".dylib" or ".so".
std::string_view dynamicLibraryExtension(Os os);

// True if `path` has the OS's dynamic library extension. Case-insensitive on Windows and macOS.
bool isDynamicLibrary(const std::filesystem::path& path, Os os);

using LibrarySymbol = void (*)();
void* openCoreLibrary(const std::filesystem::path& path, std::string& error);
LibrarySymbol coreLibrarySymbol(void* library, const char* name);
void closeCoreLibrary(void* library);

// UTF-8 <-> path conversions. Always use these instead of constructing a path from a
// std::string: on Windows that would interpret the bytes in the ANSI code page.
std::filesystem::path pathFromUtf8(std::string_view utf8);
std::string pathToUtf8(const std::filesystem::path& path);

// Portable profiles store paths inside the install relative to its root.
std::filesystem::path portableStoredPath(const std::filesystem::path& path,
                                         const std::filesystem::path& root);
std::filesystem::path resolvePortablePath(const std::filesystem::path& path,
                                          const std::filesystem::path& root);

// Directories searched for libretro cores, highest priority first, without duplicates.
//   1. <userDataDir>/cores          cores the user installed
//   2. bundled cores                <exeDir>/cores, retroZ.app/Contents/PlugIns/cores, or
//                                   <prefix>/lib/retroz/cores when <exeDir> is <prefix>/bin
//                                   (an installed tree or the AppImage)
//   3. system locations (Linux)     /usr/lib/libretro and friends
// `exeDir` is what SDL_GetBasePath() returns (inside a macOS bundle that is
// Contents/Resources). Empty input directories are skipped.
std::vector<std::filesystem::path> coreSearchPaths(Os os, const std::filesystem::path& exeDir,
                                                   const std::filesystem::path& userDataDir);

// Per-user writable directory for config, saves and logs. Created if missing.
// Returns an empty path if it cannot be determined.
std::filesystem::path userDataDir();

// Directory containing the executable (macOS bundle: Contents/Resources).
std::filesystem::path executableDir();

// Selected by portable.txt beside the Windows executable.
std::optional<std::filesystem::path> portableDataDir();

bool openWindowsFolder(const std::filesystem::path& path);

std::vector<std::filesystem::path> coreSearchPaths();

// The user's home directory (empty if unknown).
std::filesystem::path homeDir();

// Roots the Load window offers besides the current directory's parents: drive letters on
// Windows ("C:\\"), mounted volumes on macOS (/Volumes/<name>), nothing on Linux.
struct VolumeRoot {
    std::string label; // shown as "[label]" ("C:", or the volume name)
    std::filesystem::path path;
};
std::vector<VolumeRoot> volumeRoots();

// The local calendar time of `t` (localtime_r / localtime_s).
std::tm localTime(std::time_t t);

// Whether the player asked the system for less motion on the screen. Linux's desktops have no
// common way to ask, so there it is always false.
bool reducedMotion();

// C streams with Unicode paths and 64-bit positions, which each OS spells differently.
// util/File.h wraps these. `mode` is fopen's.
std::FILE* openStream(const std::filesystem::path& path, const char* mode);
bool seekStream(std::FILE* stream, std::int64_t offset, int origin);
std::int64_t tellStream(std::FILE* stream); // -1 on an error
// Sets the open file's length. Flush the stream first.
bool resizeStream(std::FILE* stream, std::int64_t length);

// What a folder listing says about a file, without opening it. Follows links.
struct FileInfo {
    bool directory = false;
    std::uint64_t size = 0;
    std::int64_t modified = 0; // seconds since 1970
    // False for a file iCloud Drive, OneDrive and the like keep online: reading it downloads it.
    bool local = true;
};
std::optional<FileInfo> fileInfo(const std::filesystem::path& path);

// Queues a best-effort request to cancel a worker's pending Windows file I/O.
void cancelFileIo(std::thread& thread);

// While one exists, a read by this thread that would download a file from iCloud Drive (or
// another macOS file provider) fails instead. Does nothing on other systems.
class NoDownloads {
public:
    NoDownloads();
    ~NoDownloads();
    NoDownloads(const NoDownloads&) = delete;
    NoDownloads& operator=(const NoDownloads&) = delete;

private:
    [[maybe_unused]] int previous_ = -1;
};

} // namespace retroz::platform
