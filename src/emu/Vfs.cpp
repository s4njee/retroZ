#include "emu/Vfs.h"

#include "platform/Platform.h"
#include "util/File.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <limits>
#include <memory>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

// libretro leaves these two types to the frontend.
struct retro_vfs_file_handle {
    std::string path;
    retroz::file::Handle file;
    bool reading = false, writing = false; // what it was opened for
    std::int64_t size = -1;                // once asked for, if it can't change here
    // C streams need a seek between a read and a write.
    enum class Last { None, Read, Write } last = Last::None;
};

struct retro_vfs_dir_handle {
    fs::directory_iterator next;
    bool includeHidden = false;
    std::string name; // the current entry's
    bool isDirectory = false;
};

namespace retroz::emu {
namespace {

using File = retro_vfs_file_handle;
using Dir = retro_vfs_dir_handle;

// No C++ exception (a path that isn't UTF-8, no memory) may reach the core.
template <typename T, typename F>
T guarded(T failure, F&& f) {
    try {
        return f();
    } catch (const std::exception&) {
        return failure;
    }
}

fs::path toPath(const char* utf8) { return platform::pathFromUtf8(utf8); }

bool given(const char* path) { return path && *path; }

// Moves to where the stream already is when reading and writing alternate.
bool turnTo(File& f, File::Last to) {
    const bool turn = f.last != File::Last::None && f.last != to;
    f.last = to;
    return !turn || file::seek(f.file.get(), 0, SEEK_CUR);
}

const char* RETRO_CALLCONV getPath(File* f) { return f ? f->path.c_str() : nullptr; }

File* RETRO_CALLCONV open(const char* path, unsigned mode, unsigned /*hints*/) {
    return guarded<File*>(nullptr, [&]() -> File* {
        const bool read = (mode & RETRO_VFS_FILE_ACCESS_READ) != 0;
        const bool write = (mode & RETRO_VFS_FILE_ACCESS_WRITE) != 0;
        if (!given(path) || (!read && !write)) return nullptr;
        const fs::path p = toPath(path);
        std::error_code ec;
        if (fs::is_directory(p, ec)) return nullptr; // fopen opens one on Linux and macOS
        const bool keep = (mode & RETRO_VFS_FILE_ACCESS_UPDATE_EXISTING) != 0;
        const auto how = !write ? file::Mode::Read : keep ? file::Mode::Update : file::Mode::Create;
        auto handle = file::open(p, how);
        if (!handle) return nullptr;
        auto f = std::make_unique<File>();
        f->path = path;
        f->file = std::move(handle);
        f->reading = read;
        f->writing = write;
        return f.release();
    });
}

int RETRO_CALLCONV close(File* f) {
    if (!f) return -1;
    const bool ok = std::fclose(f->file.release()) == 0;
    delete f;
    return ok ? 0 : -1;
}

std::int64_t RETRO_CALLCONV tell(File* f) { return f ? file::tell(f->file.get()) : -1; }

std::int64_t RETRO_CALLCONV seek(File* f, std::int64_t offset, int position) {
    const int origin = position == RETRO_VFS_SEEK_POSITION_START     ? SEEK_SET
                       : position == RETRO_VFS_SEEK_POSITION_CURRENT ? SEEK_CUR
                       : position == RETRO_VFS_SEEK_POSITION_END     ? SEEK_END
                                                                     : -1;
    if (!f || origin == -1 || !file::seek(f->file.get(), offset, origin)) return -1;
    f->last = File::Last::None;
    return 0;
}

std::int64_t RETRO_CALLCONV size(File* f) {
    if (f && f->size >= 0) return f->size;
    const std::int64_t at = tell(f);
    if (at < 0 || seek(f, 0, RETRO_VFS_SEEK_POSITION_END) != 0) return -1;
    const std::int64_t end = tell(f);
    if (seek(f, at, RETRO_VFS_SEEK_POSITION_START) != 0) return -1;
    if (!f->writing) f->size = end; // seeking to the end and back drops what was read ahead
    return end;
}

std::int64_t RETRO_CALLCONV truncate(File* f, std::int64_t length) {
    if (!f || !f->writing || length < 0) return -1;
    return file::truncate(f->file.get(), length) ? 0 : -1;
}

std::int64_t RETRO_CALLCONV read(File* f, void* out, std::uint64_t length) {
    if (!f || !f->reading || (!out && length > 0)) return -1;
    if (!turnTo(*f, File::Last::Read)) return -1;
    std::FILE* stream = f->file.get();
    const std::size_t got = std::fread(out, 1, static_cast<std::size_t>(length), stream);
    if (got < length && std::ferror(stream)) {
        std::clearerr(stream);
        return -1;
    }
    return static_cast<std::int64_t>(got);
}

std::int64_t RETRO_CALLCONV write(File* f, const void* data, std::uint64_t length) {
    if (!f || !f->writing || (!data && length > 0)) return -1;
    if (!turnTo(*f, File::Last::Write)) return -1;
    std::FILE* stream = f->file.get();
    const std::size_t put = std::fwrite(data, 1, static_cast<std::size_t>(length), stream);
    if (put < length) {
        std::clearerr(stream);
        return -1;
    }
    return static_cast<std::int64_t>(put);
}

int RETRO_CALLCONV flush(File* f) { return f && std::fflush(f->file.get()) == 0 ? 0 : -1; }

int RETRO_CALLCONV remove(const char* path) {
    return guarded(-1, [&] {
        std::error_code ec;
        return given(path) && fs::remove(toPath(path), ec) && !ec ? 0 : -1;
    });
}

int RETRO_CALLCONV rename(const char* from, const char* to) {
    return guarded(-1, [&] {
        if (!given(from) || !given(to)) return -1;
        std::error_code ec;
        fs::rename(toPath(from), toPath(to), ec);
        return ec ? -1 : 0;
    });
}

int RETRO_CALLCONV stat(const char* path, std::int32_t* size) {
    return guarded(0, [&] {
        if (!given(path)) return 0;
        const fs::path p = toPath(path);
        std::error_code ec;
        const auto status = fs::status(p, ec);
        if (ec || !fs::exists(status)) return 0;
        int flags = RETRO_VFS_STAT_IS_VALID;
        if (fs::is_directory(status)) flags |= RETRO_VFS_STAT_IS_DIRECTORY;
        if (fs::is_character_file(status)) flags |= RETRO_VFS_STAT_IS_CHARACTER_SPECIAL;
        if (size) {
            // A file of 2 GB or more doesn't fit: say the most that does, not a negative size.
            constexpr auto kMost = std::uintmax_t{std::numeric_limits<std::int32_t>::max()};
            const auto bytes = fs::is_regular_file(status) ? fs::file_size(p, ec) : 0;
            *size = ec ? 0 : static_cast<std::int32_t>(std::min(bytes, kMost));
        }
        return flags;
    });
}

int RETRO_CALLCONV mkdir(const char* path) {
    return guarded(-1, [&] {
        if (!given(path)) return -1;
        const fs::path p = toPath(path);
        std::error_code ec;
        if (fs::create_directory(p, ec)) return 0;
        return fs::exists(p, ec) ? -2 : -1;
    });
}

Dir* RETRO_CALLCONV opendir(const char* path, bool includeHidden) {
    return guarded<Dir*>(nullptr, [&]() -> Dir* {
        if (!given(path)) return nullptr;
        std::error_code ec;
        fs::directory_iterator first(toPath(path), ec);
        if (ec) return nullptr;
        auto dir = std::make_unique<Dir>();
        dir->next = std::move(first);
        dir->includeHidden = includeHidden;
        return dir.release();
    });
}

bool RETRO_CALLCONV readdir(Dir* dir) {
    return guarded(false, [&] {
        while (dir && dir->next != fs::directory_iterator{}) {
            const fs::directory_entry entry = *dir->next;
            std::error_code ec;
            dir->next.increment(ec); // the end on an error
            std::string name = platform::pathToUtf8(entry.path().filename());
            if (!dir->includeHidden && name.starts_with('.')) continue;
            dir->name = std::move(name);
            dir->isDirectory = entry.is_directory(ec);
            return true;
        }
        if (dir) dir->name.clear();
        return false;
    });
}

const char* RETRO_CALLCONV direntName(Dir* dir) {
    return dir && !dir->name.empty() ? dir->name.c_str() : nullptr;
}

bool RETRO_CALLCONV direntIsDir(Dir* dir) { return dir && !dir->name.empty() && dir->isDirectory; }

int RETRO_CALLCONV closedir(Dir* dir) {
    if (!dir) return -1;
    delete dir;
    return 0;
}

} // namespace

retro_vfs_interface* vfsInterface() {
    static retro_vfs_interface vfs = [] {
        retro_vfs_interface v{};
        v.get_path = &getPath;
        v.open = &open;
        v.close = &close;
        v.size = &size;
        v.tell = &tell;
        v.seek = &seek;
        v.read = &read;
        v.write = &write;
        v.flush = &flush;
        v.remove = &remove;
        v.rename = &rename;
        v.truncate = &truncate;
        v.stat = &stat;
        v.mkdir = &mkdir;
        v.opendir = &opendir;
        v.readdir = &readdir;
        v.dirent_get_name = &direntName;
        v.dirent_is_dir = &direntIsDir;
        v.closedir = &closedir;
        return v;
    }();
    return &vfs;
}

bool provideVfs(retro_vfs_interface_info& info) {
    if (info.required_interface_version > kVfsVersion) return false;
    info.required_interface_version = kVfsVersion;
    info.iface = vfsInterface();
    return true;
}

} // namespace retroz::emu
