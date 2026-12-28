#include "platform/Platform.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <io.h>
#include <share.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#include <sys/resource.h>
#endif

#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

namespace retroz::platform {
namespace {

constexpr const char* kOrgName = "retroZ";
constexpr const char* kAppName = "retroZ";

// "/a/b/" -> "/a/b" so filename()/parent_path() behave.
fs::path withoutTrailingSeparator(const fs::path& p) {
    fs::path normal = p.lexically_normal();
    if (!normal.has_filename() && normal.has_parent_path() && normal != normal.root_path()) {
        normal = normal.parent_path();
    }
    return normal;
}

std::string lowercase(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void appendUnique(std::vector<fs::path>& out, const fs::path& p) {
    if (p.empty()) return;
    const fs::path normal = withoutTrailingSeparator(p);
    if (std::ranges::find(out, normal) == out.end()) out.push_back(normal);
}

} // namespace

std::string_view osName(Os os) {
    switch (os) {
    case Os::Linux: return "Linux";
    case Os::Windows: return "Windows";
    case Os::MacOS: return "macOS";
    }
    return "?";
}

std::string_view dynamicLibraryExtension(Os os) {
    switch (os) {
    case Os::Windows: return ".dll";
    case Os::MacOS: return ".dylib";
    case Os::Linux: return ".so";
    }
    return "";
}

bool isDynamicLibrary(const fs::path& path, Os os) {
    std::string ext = pathToUtf8(path.extension());
    const std::string_view expected = dynamicLibraryExtension(os);
    if (os == Os::Linux) return ext == expected;
    return lowercase(std::move(ext)) == expected;
}

fs::path pathFromUtf8(std::string_view utf8) {
    std::u8string u8(utf8.size(), u8'\0');
    std::ranges::transform(utf8, u8.begin(), [](char c) { return static_cast<char8_t>(c); });
    return fs::path(u8);
}

std::string pathToUtf8(const fs::path& path) {
    const std::u8string u8 = path.u8string();
    std::string out(u8.size(), '\0');
    std::ranges::transform(u8, out.begin(), [](char8_t c) { return static_cast<char>(c); });
    return out;
}

std::vector<fs::path> coreSearchPaths(Os os, const fs::path& exeDir, const fs::path& userDataDir) {
    std::vector<fs::path> out;

    if (!userDataDir.empty()) appendUnique(out, withoutTrailingSeparator(userDataDir) / "cores");

    if (!exeDir.empty()) {
        const fs::path exe = withoutTrailingSeparator(exeDir);
        if (os == Os::MacOS && exe.filename() == "Resources" &&
            exe.parent_path().filename() == "Contents") {
            // retroZ.app/Contents/Resources -> retroZ.app/Contents/PlugIns/cores
            appendUnique(out, exe.parent_path() / "PlugIns" / "cores");
        }
        appendUnique(out, exe / "cores");
        if (os == Os::Linux && exe.filename() == "bin") {
            // An installed tree or AppImage: <prefix>/bin/retroz -> <prefix>/lib/retroz/cores
            appendUnique(out, exe.parent_path() / "lib" / "retroz" / "cores");
        }
    }

    if (os == Os::Linux) {
        appendUnique(out, "/usr/lib/libretro");
        appendUnique(out, "/usr/lib64/libretro");
        appendUnique(out, "/usr/lib/x86_64-linux-gnu/libretro");
        appendUnique(out, "/usr/lib/aarch64-linux-gnu/libretro");
        appendUnique(out, "/usr/local/lib/libretro");
    }

    return out;
}

fs::path userDataDir() {
    if (currentOs() == Os::Windows) {
        const auto base = executableDir();
        std::error_code error;
        if (!base.empty() && fs::is_regular_file(base / "portable.txt", error)) {
            const auto data = base / "retroz-data";
            fs::create_directories(data, error);
            return data;
        }
    }
    char* raw = SDL_GetPrefPath(kOrgName, kAppName);
    if (!raw) return {};
    fs::path result = withoutTrailingSeparator(pathFromUtf8(raw));
    SDL_free(raw);
    return result;
}

fs::path executableDir() {
    const char* raw = SDL_GetBasePath(); // owned by SDL, do not free
    if (!raw) return {};
    return withoutTrailingSeparator(pathFromUtf8(raw));
}

std::vector<fs::path> coreSearchPaths() {
    return coreSearchPaths(currentOs(), executableDir(), userDataDir());
}

fs::path homeDir() {
    const char* raw = SDL_GetUserFolder(SDL_FOLDER_HOME); // owned by SDL
    if (!raw) return {};
    return pathFromUtf8(raw);
}

std::vector<VolumeRoot> volumeRoots() {
    std::vector<VolumeRoot> out;
#if defined(_WIN32)
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (drives & (1u << i)) {
            const char letter = static_cast<char>('A' + i);
            out.push_back({std::string{letter, ':'}, fs::path(std::string{letter, ':', '\\'})});
        }
    }
#elif defined(__APPLE__)
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/Volumes", ec)) {
        if (entry.is_directory(ec)) {
            out.push_back({pathToUtf8(entry.path().filename()), entry.path()});
        }
    }
    std::ranges::sort(out, {}, &VolumeRoot::label);
#endif
    return out;
}

bool reducedMotion() {
#if defined(__APPLE__)
    // [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion]
    const auto workspaces = reinterpret_cast<id>(objc_getClass("NSWorkspace"));
    if (!workspaces) return false; // without a window, AppKit isn't loaded
    const auto shared = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
        workspaces, sel_registerName("sharedWorkspace"));
    return shared && reinterpret_cast<BOOL (*)(id, SEL)>(objc_msgSend)(
                         shared, sel_registerName("accessibilityDisplayShouldReduceMotion"));
#elif defined(_WIN32)
    BOOL animations = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) && !animations;
#else
    return false;
#endif
}

std::tm localTime(std::time_t t) {
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    return local;
}

std::FILE* openStream(const fs::path& path, const char* mode) {
#if defined(_WIN32)
    const std::wstring wide(mode, mode + std::char_traits<char>::length(mode)); // ASCII
    return _wfsopen(path.c_str(), wide.c_str(), _SH_DENYNO);
#else
    return std::fopen(path.c_str(), mode);
#endif
}

bool seekStream(std::FILE* stream, std::int64_t offset, int origin) {
#if defined(_WIN32)
    return _fseeki64(stream, offset, origin) == 0;
#else
    return fseeko(stream, static_cast<off_t>(offset), origin) == 0;
#endif
}

std::int64_t tellStream(std::FILE* stream) {
#if defined(_WIN32)
    return _ftelli64(stream);
#else
    return static_cast<std::int64_t>(ftello(stream));
#endif
}

bool resizeStream(std::FILE* stream, std::int64_t length) {
#if defined(_WIN32)
    return _chsize_s(_fileno(stream), length) == 0;
#else
    return ftruncate(fileno(stream), static_cast<off_t>(length)) == 0;
#endif
}

std::optional<FileInfo> fileInfo(const fs::path& path) {
    FileInfo info;
#if defined(_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return std::nullopt;
    std::error_code ec;
    if (fs::is_symlink(path, ec)) {
        const fs::path target = fs::canonical(path, ec);
        if (ec || !GetFileAttributesExW(target.c_str(), GetFileExInfoStandard, &data)) {
            return std::nullopt;
        }
    }
    // Not in the headers of older SDKs.
    constexpr DWORD kRecallOnOpen = 0x00040000;
    constexpr DWORD kRecallOnDataAccess = 0x00400000;
    info.directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    info.size = static_cast<std::uint64_t>(data.nFileSizeHigh) << 32u | data.nFileSizeLow;
    // 100 ns steps since 1601.
    const auto ticks = static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32u |
                       data.ftLastWriteTime.dwLowDateTime;
    info.modified = static_cast<std::int64_t>(ticks / 10'000'000u) - 11'644'473'600;
    info.local = (data.dwFileAttributes &
                  (kRecallOnOpen | kRecallOnDataAccess | FILE_ATTRIBUTE_OFFLINE)) == 0;
#else
    struct stat data{};
    if (stat(path.c_str(), &data) != 0) return std::nullopt;
    info.directory = S_ISDIR(data.st_mode);
    info.size = static_cast<std::uint64_t>(data.st_size);
    info.modified = static_cast<std::int64_t>(data.st_mtime);
#if defined(__APPLE__)
    info.local = (data.st_flags & SF_DATALESS) == 0;
#endif
#endif
    return info;
}

NoDownloads::NoDownloads() {
#if defined(__APPLE__)
    previous_ = getiopolicy_np(IOPOL_TYPE_VFS_MATERIALIZE_DATALESS_FILES, IOPOL_SCOPE_THREAD);
    setiopolicy_np(IOPOL_TYPE_VFS_MATERIALIZE_DATALESS_FILES, IOPOL_SCOPE_THREAD,
                   IOPOL_MATERIALIZE_DATALESS_FILES_OFF);
#endif
}

NoDownloads::~NoDownloads() {
#if defined(__APPLE__)
    if (previous_ < 0) return;
    setiopolicy_np(IOPOL_TYPE_VFS_MATERIALIZE_DATALESS_FILES, IOPOL_SCOPE_THREAD, previous_);
#endif
}

std::string_view coreCatalogPlatform() {
#if defined(__APPLE__) && defined(__aarch64__)
    return "macos-arm64";
#elif defined(__APPLE__) && defined(__x86_64__)
    return "macos-x86_64";
#elif defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
    return "windows-x86_64";
#elif defined(__linux__) && defined(__x86_64__)
    return "linux-x86_64";
#elif defined(__linux__) && defined(__aarch64__)
    return "linux-arm64";
#else
    return {};
#endif
}

bool gamescopeSession() {
    if (currentOs() != Os::Linux) return false;
    const auto* desktop = SDL_getenv("XDG_CURRENT_DESKTOP");
    return desktop && std::string_view(desktop) == "gamescope";
}

} // namespace retroz::platform
