#include "util/File.h"

#include "platform/Platform.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::file {

std::optional<std::vector<std::uint8_t>> readAll(const fs::path& path) {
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

} // namespace retroz::file
