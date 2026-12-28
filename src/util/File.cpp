#include "util/File.h"

#include "platform/Platform.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::file {

std::optional<std::vector<std::uint8_t>> readAll(const fs::path& path) {
    // Linux opens a folder as well, and gives it an enormous size.
    std::error_code ec;
    if (fs::is_directory(path, ec)) return std::nullopt;
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return std::nullopt;
    const std::streamoff size = in.tellg();
    if (size < 0) return std::nullopt;
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    in.seekg(0);
    if (size > 0 && !in.read(reinterpret_cast<char*>(data.data()), size)) return std::nullopt;
    return data;
}

std::string writeAtomic(const fs::path& path, std::span<const std::uint8_t> data) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) return "cannot create directory: " + ec.message();
    }

    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return "cannot open " + platform::pathToUtf8(tmp) + " for writing";
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) return "write failed for " + platform::pathToUtf8(tmp);
    }

    fs::rename(tmp, path, ec); // replaces an existing file on all platforms
    if (ec) {
        fs::remove(tmp, ec);
        return "cannot replace " + platform::pathToUtf8(path);
    }
    return {};
}

std::string extensionLower(const fs::path& path) {
    std::string ext = platform::pathToUtf8(path.extension());
    if (!ext.empty() && ext.front() == '.') ext.erase(0, 1);
    std::ranges::transform(ext, ext.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

Handle open(const fs::path& path, Mode mode) {
    const char* how = mode == Mode::Read ? "rb" : mode == Mode::Create ? "w+b" : "r+b";
    return Handle(platform::openStream(path, how));
}

bool seek(std::FILE* file, std::int64_t offset, int origin) {
    return platform::seekStream(file, offset, origin);
}

std::int64_t tell(std::FILE* file) { return platform::tellStream(file); }

bool truncate(std::FILE* file, std::int64_t length) {
    return std::fflush(file) == 0 && platform::resizeStream(file, length);
}

} // namespace retroz::file
