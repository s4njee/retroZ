#include "emu/Content.h"

#include "platform/Platform.h"
#include "util/File.h"

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

// RAII wrapper around a miniz reader over an in-memory archive.
struct ZipReader {
    mz_zip_archive zip{};
    bool ok = false;

    explicit ZipReader(const std::vector<std::uint8_t>& bytes) {
        mz_zip_zero_struct(&zip);
        ok = !bytes.empty() && mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0);
    }
    ~ZipReader() {
        if (ok) mz_zip_reader_end(&zip);
    }
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
};

std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

std::vector<std::string> splitExtensions(std::string_view list) {
    std::vector<std::string> out;
    while (!list.empty()) {
        const auto bar = list.find('|');
        std::string ext = lower(std::string(list.substr(0, bar)));
        if (!ext.empty()) out.push_back(std::move(ext));
        if (bar == std::string_view::npos) break;
        list.remove_prefix(bar + 1);
    }
    return out;
}

std::optional<std::vector<std::string>> listZip(const std::vector<std::uint8_t>& bytes) {
    ZipReader reader(bytes);
    if (!reader.ok) return std::nullopt;
    std::vector<std::string> names;
    const mz_uint count = mz_zip_reader_get_num_files(&reader.zip);
    for (mz_uint i = 0; i < count; ++i) {
        if (mz_zip_reader_is_file_a_directory(&reader.zip, i)) continue;
        mz_zip_archive_file_stat stat{};
        if (mz_zip_reader_file_stat(&reader.zip, i, &stat)) names.emplace_back(stat.m_filename);
    }
    return names;
}

std::optional<std::vector<std::uint8_t>> extractZip(const std::vector<std::uint8_t>& bytes,
                                                    std::string_view entryName) {
    ZipReader reader(bytes);
    if (!reader.ok) return std::nullopt;
    const std::string name(entryName);
    const int index = mz_zip_reader_locate_file(&reader.zip, name.c_str(), nullptr, 0);
    if (index < 0) return std::nullopt;
    std::size_t size = 0;
    void* data = mz_zip_reader_extract_to_heap(&reader.zip, static_cast<mz_uint>(index), &size, 0);
    if (!data) return std::nullopt;
    const auto* begin = static_cast<const std::uint8_t*>(data);
    std::vector<std::uint8_t> out(begin, begin + size);
    mz_free(data);
    return out;
}

std::string openContent(const fs::path& path, const std::function<bool(std::string_view)>& accepts,
                        bool needFullpath, const fs::path& tempDir, Content& out) {
    out = Content{};
    out.sourcePath = path;
    out.corePath = path;
    out.extension = file::extensionLower(path);
    const std::string pathUtf8 = platform::pathToUtf8(path);

    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return std::format("File not found: {}", pathUtf8);

    const bool isZip = out.extension == "zip" && !accepts("zip");
    if (!isZip) {
        if (!accepts(out.extension)) {
            return std::format("This core can't open .{} files", out.extension);
        }
        if (needFullpath) return {};
        auto data = file::readAll(path);
        if (!data) return std::format("Could not read {}", pathUtf8);
        out.data = std::move(*data);
        return {};
    }

    auto zip = file::readAll(path);
    if (!zip) return std::format("Could not read {}", pathUtf8);
    const auto entries = listZip(*zip);
    if (!entries) return std::format("{} is not a valid zip file", pathUtf8);

    const auto entry = std::ranges::find_if(*entries, [&](const std::string& name) {
        return accepts(file::extensionLower(platform::pathFromUtf8(name)));
    });
    if (entry == entries->end()) return std::format("No playable file found in {}", pathUtf8);

    auto data = extractZip(*zip, *entry);
    if (!data) return std::format("Could not extract {} from {}", *entry, pathUtf8);

    out.entryName = *entry;
    out.extension = file::extensionLower(platform::pathFromUtf8(*entry));

    if (needFullpath) {
        // Flatten any directories inside the archive.
        const fs::path extracted = tempDir / platform::pathFromUtf8(*entry).filename();
        if (auto err = file::writeAtomic(extracted, *data); !err.empty()) {
            return std::format("Could not extract {}: {}", *entry, err);
        }
        out.corePath = extracted;
        out.tempFile = true;
    } else {
        // RetroArch convention for archive members: "archive.zip#entry".
        out.corePath = platform::pathFromUtf8(pathUtf8 + "#" + *entry);
        out.data = std::move(*data);
    }
    return {};
}

void releaseContent(Content& content) {
    if (content.tempFile) {
        std::error_code ec;
        fs::remove(content.corePath, ec);
        content.tempFile = false;
    }
}

} // namespace retroz::emu
