#include "emu/Content.h"

#include "platform/Platform.h"
#include "util/File.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <memory>
#include <random>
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

    std::optional<std::string> name(mz_uint index) {
        if (mz_zip_reader_is_file_a_directory(&zip, index)) return std::nullopt;
        const mz_uint length = mz_zip_reader_get_filename(&zip, index, nullptr, 0);
        if (length <= 1) return std::nullopt;
        std::string name(length, '\0');
        mz_zip_reader_get_filename(&zip, index, name.data(), length);
        name.pop_back();
        if (name.find('\0') != std::string::npos) return std::nullopt;
        return name;
    }

    std::optional<std::vector<std::uint8_t>> extract(mz_uint index) {
        std::size_t size = 0;
        const std::unique_ptr<void, decltype(&mz_free)> data(
            mz_zip_reader_extract_to_heap(&zip, index, &size, 0), &mz_free);
        if (!data) return std::nullopt;
        const auto* begin = static_cast<const std::uint8_t*>(data.get());
        return std::vector<std::uint8_t>(begin, begin + size);
    }

    std::string_view sniff(mz_uint index) {
        const std::unique_ptr<mz_zip_reader_extract_iter_state,
                              decltype(&mz_zip_reader_extract_iter_free)>
            entry(mz_zip_reader_extract_iter_new(&zip, index, 0), &mz_zip_reader_extract_iter_free);
        if (!entry) return {};
        std::array<std::uint8_t, systems::kHeaderBytes> header;
        const auto size =
            mz_zip_reader_extract_iter_read(entry.get(), header.data(), header.size());
        return systems::sniffExtension(std::span(header).first(size));
    }
};

std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string acceptedExtension(std::string_view ext,
                              const std::function<bool(std::string_view)>& accepts) {
    if (accepts(ext)) return std::string(ext);
    const auto other = systems::alternateExtension(ext);
    return !other.empty() && accepts(other) ? std::string(other) : std::string{};
}

// Different sessions (including other processes) can extract same-named ROMs concurrently.
std::string stageContent(const fs::path& tempDir, const fs::path& filename,
                         std::span<const std::uint8_t> bytes, Content& out) {
    std::error_code ec;
    fs::create_directories(tempDir, ec);
    if (ec) return std::format("Could not create temporary directory: {}", ec.message());
    std::random_device random;
    for (int attempt = 0; attempt < 10; ++attempt) {
        const auto dir = tempDir / std::format("rom-{:08x}", random());
        if (!fs::create_directory(dir, ec)) {
            if (ec) return std::format("Could not create temporary directory: {}", ec.message());
            continue;
        }
        out.tempDirectory = dir;
        out.corePath = dir / filename;
        auto error = file::writeAtomic(out.corePath, bytes);
        if (!error.empty()) releaseContent(out);
        return error;
    }
    return "Could not create a temporary ROM directory";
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
        if (auto name = reader.name(i)) names.push_back(std::move(*name));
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
    return reader.extract(static_cast<mz_uint>(index));
}

fs::path preferCueSheet(const fs::path& path) {
    const auto ext = file::extensionLower(path);
    if (ext != "bin" && ext != "img") return path;
    std::error_code ec;
    for (const char* cue : {".cue", ".CUE", ".Cue"}) {
        auto candidate = path;
        candidate.replace_extension(cue);
        if (fs::is_regular_file(candidate, ec)) return candidate;
    }
    return path;
}

std::string detectContent(const fs::path& path, ContentSelection& out) {
    out = {};
    const auto extension = file::extensionLower(path);
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        return std::format("File not found: {}", platform::pathToUtf8(path));
    }
    if (extension != "zip") {
        out.extension = extension;
        out.system = systems::forExtension(extension);
        if (!out.system) {
            out.extension = systems::sniffFileExtension(path);
            out.system = systems::forExtension(out.extension);
        }
        return out.system ? std::string{} : std::string(kUnsupportedFile);
    }

    auto zip = file::readAll(path);
    if (!zip) return std::format("Could not read {}", platform::pathToUtf8(path));
    ZipReader reader(*zip);
    if (!reader.ok) return std::format("{} is not a valid zip file", platform::pathToUtf8(path));
    const mz_uint count = mz_zip_reader_get_num_files(&reader.zip);
    for (mz_uint i = 0; i < count; ++i) {
        const auto name = reader.name(i);
        if (!name || !mz_zip_reader_is_file_supported(&reader.zip, i)) continue;
        auto ext = file::extensionLower(platform::pathFromUtf8(*name));
        const auto* system = systems::forExtension(ext);
        if (!system) {
            ext = reader.sniff(i);
            system = systems::forExtension(ext);
        }
        if (system) {
            out = {system, std::move(ext), i, std::move(*zip)};
            return {};
        }
    }
    return std::string(kUnsupportedFile);
}

std::string openContent(const fs::path& path, const std::function<bool(std::string_view)>& accepts,
                        bool needFullpath, const fs::path& tempDir, Content& out,
                        const ContentSelection* selection, bool blockExtract) {
    releaseContent(out);
    out = Content{};
    out.sourcePath = path;
    out.corePath = path;
    out.extension = file::extensionLower(path);
    const std::string pathUtf8 = platform::pathToUtf8(path);

    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return std::format("File not found: {}", pathUtf8);

    const bool isZip = out.extension == "zip";
    const bool useMember = isZip && selection && selection->zipIndex && !blockExtract;
    const bool extract = isZip && (useMember || (!blockExtract && !accepts("zip")));
    if (!extract) {
        const std::string original = out.extension;
        if (selection && !selection->extension.empty() && !isZip) {
            out.extension = acceptedExtension(selection->extension, accepts);
        }
        if (out.extension.empty() || !accepts(out.extension)) {
            out.extension = acceptedExtension(original, accepts);
        }
        // A PSX disc image without its cue sheet, for a core that only takes cue sheets:
        // describe it with one (MODE2/2352, the usual raw PlayStation track).
        if (out.extension.empty() && (original == "bin" || original == "img") && accepts("cue")) {
            const std::string sheet =
                std::format("FILE \"{}\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n",
                            platform::pathToUtf8(fs::absolute(path)));
            auto name = path.filename();
            name.replace_extension("cue");
            out.extension = "cue";
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(sheet.data());
            return stageContent(tempDir, name, std::span(bytes, sheet.size()), out);
        }
        if (out.extension.empty()) {
            return std::format("This core can't open .{} files", original);
        }
        const bool renamed = out.extension != original;
        if (needFullpath && !renamed) return {};
        std::error_code sizeEc;
        if (needFullpath && fs::file_size(path, sizeEc) > std::uintmax_t{256} * 1024 * 1024) {
            return std::format("This core can't open .{} files", original); // no 700 MB copies
        }
        auto data = file::readAll(path);
        if (!data) return std::format("Could not read {}", pathUtf8);
        if (renamed) {
            auto name = path.filename();
            name.replace_extension(out.extension);
            if (needFullpath) return stageContent(tempDir, name, *data, out);
            out.corePath.replace_extension(out.extension);
        }
        out.data = std::move(*data);
        return {};
    }

    const auto zip = useMember ? std::nullopt : file::readAll(path);
    if (!useMember && !zip) return std::format("Could not read {}", pathUtf8);
    ZipReader reader(useMember ? selection->zip : *zip);
    if (!reader.ok) return std::format("{} is not a valid zip file", pathUtf8);
    auto index = useMember ? selection->zipIndex : std::nullopt;
    std::string ext = useMember ? acceptedExtension(selection->extension, accepts) : std::string{};
    if (useMember && ext.empty()) {
        return std::format("This core can't open .{} files", selection->extension);
    }
    if (!index) {
        const mz_uint count = mz_zip_reader_get_num_files(&reader.zip);
        for (mz_uint i = 0; i < count; ++i) {
            const auto name = reader.name(i);
            if (!name || !mz_zip_reader_is_file_supported(&reader.zip, i)) continue;
            ext = acceptedExtension(file::extensionLower(platform::pathFromUtf8(*name)), accepts);
            if (!ext.empty()) {
                index = i;
                break;
            }
        }
    }
    if (!index) return std::format("No playable file found in {}", pathUtf8);
    const auto entry = reader.name(*index);
    if (!entry) return std::format("Could not find selected entry in {}", pathUtf8);
    auto data = reader.extract(*index);
    if (!data) return std::format("Could not extract {} from {}", *entry, pathUtf8);

    out.entryName = *entry;
    out.extension = ext;
    if (needFullpath) {
        // Use a safe basename, with no directory or drive from the archive member.
        const auto base = std::string_view(*entry).substr(entry->find_last_of("/\\") + 1);
        auto filename =
            !base.empty() && base != "." && base != ".." && base.find(':') == std::string_view::npos
                ? platform::pathFromUtf8(base)
                : path.filename();
        if (file::extensionLower(filename) != ext) filename.replace_extension(ext);
        return stageContent(tempDir, filename, *data, out);
    }
    // RetroArch convention for archive members: "archive.zip#entry".
    out.corePath = platform::pathFromUtf8(pathUtf8 + "#" + *entry);
    if (file::extensionLower(out.corePath) != ext) out.corePath.replace_extension(ext);
    out.data = std::move(*data);
    return {};
}

void releaseContent(Content& content) {
    if (!content.tempDirectory.empty()) {
        std::error_code ec;
        fs::remove(content.corePath, ec);
        fs::remove(content.tempDirectory, ec);
        content.tempDirectory.clear();
    }
}

} // namespace retroz::emu
