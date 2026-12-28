#include "emu/Movie.h"

#include "emu/Content.h"
#include "platform/Platform.h"
#include "systems/DiscImage.h"
#include "util/File.h"
#include "util/Hash.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic{'R', 'Z', 'M', 'O', 'V', 'I', 'E', 1};
constexpr std::size_t kMaxFileSize = 128 * 1024 * 1024;
constexpr std::size_t kFrameCountOffset = 24;
constexpr std::size_t kHeaderSize = 29;
constexpr std::size_t kInputSize = 18; // four 32-bit identifiers and a signed 16-bit value
constexpr std::size_t kChapterHeader = 8;

void append(std::vector<std::uint8_t>& bytes, std::uint64_t value, unsigned size) {
    for (unsigned i = 0; i < size; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
    }
}

std::uint64_t read(std::span<const std::uint8_t> bytes, std::size_t& offset, unsigned size) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < size; ++i) {
        value |= std::uint64_t{bytes[offset++]} << (i * 8);
    }
    return value;
}

bool hashFile(const fs::path& path, Fnv1a64& combined, unsigned depth) {
    if (depth == 4) return false;
    const auto ext = file::extensionLower(path);
    const bool descriptor = ext == "cue" || ext == "m3u";
    // GDI track references require their own parser before these movies can be identified.
    if (ext == "gdi") return false;
    const auto handle = file::open(path, file::Mode::Read);
    if (!handle) return false;
    Fnv1a64 hash;
    std::array<char, 64 * 1024> block{};
    std::string text;
    for (std::size_t n; (n = std::fread(block.data(), 1, block.size(), handle.get())) != 0;) {
        hash.update(block.data(), n);
        if (!descriptor) continue;
        if (n > 256 * 1024 - text.size()) return false;
        text.append(block.data(), n);
    }
    if (std::ferror(handle.get())) return false;
    const auto hex = hash.hex();
    combined.update(hex.data(), hex.size());
    if (!descriptor) return true;

    std::vector<std::string> tracks;
    if (ext == "cue") {
        tracks = systems::cueFiles(text);
    } else {
        std::string_view lines(text);
        if (lines.starts_with("\xEF\xBB\xBF")) lines.remove_prefix(3);
        while (!lines.empty()) {
            const auto end = std::min(lines.find('\n'), lines.size());
            auto line = lines.substr(0, end);
            lines.remove_prefix(std::min(end + 1, lines.size()));
            const auto begin = line.find_first_not_of(" \t\r");
            if (begin == std::string_view::npos || line[begin] == '#') continue;
            line = line.substr(begin, line.find_last_not_of(" \t\r") - begin + 1);
            tracks.emplace_back(line);
        }
    }
    if (tracks.empty()) return false;
    return std::ranges::all_of(tracks, [&](const std::string& name) {
        return hashFile(path.parent_path() / platform::pathFromUtf8(name), combined, depth + 1);
    });
}

bool hashContent(const Content& content, Fnv1a64& combined) {
    if (!content.data.empty() || content.sourcePath.empty()) {
        Fnv1a64 hash;
        hash.update(content.data.data(), content.data.size());
        const auto hex = hash.hex();
        combined.update(hex.data(), hex.size());
        return true;
    }
    return hashFile(content.corePath, combined, 0);
}

} // namespace

std::optional<std::uint64_t> movieChecksum(const Content& primary,
                                          std::span<const Content> other) {
    Fnv1a64 hash;
    if (!hashContent(primary, hash) ||
        !std::ranges::all_of(other, [&](const Content& content) { return hashContent(content, hash); })) {
        return std::nullopt;
    }
    return hash.value();
}

std::span<const std::uint8_t> Movie::state() const {
    return std::span<const std::uint8_t>(bytes_).subspan(stateOffset_, stateSize_);
}

std::string Movie::record(const fs::path& path, std::uint64_t checksum, std::string_view core,
                          std::string_view version, std::span<const std::uint8_t> state,
                          std::uint8_t displayMode) {
    if (mode_ != MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    constexpr auto kMaxText = std::numeric_limits<std::uint16_t>::max();
    if (core.empty() || core.size() > kMaxText || version.size() > kMaxText || state.empty() ||
        state.size() > kMaxFileSize - kHeaderSize - core.size() - version.size() - 2) {
        return "THE CORE STATE IS TOO LARGE FOR A MOVIE.";
    }
    bytes_.assign(kMagic.begin(), kMagic.end());
    append(bytes_, checksum, 8);
    append(bytes_, state.size(), 4);
    append(bytes_, core.size(), 2);
    append(bytes_, version.size(), 2);
    append(bytes_, 0, 4);
    append(bytes_, displayMode, 1);
    bytes_.insert(bytes_.end(), core.begin(), core.end());
    bytes_.insert(bytes_.end(), version.begin(), version.end());
    stateOffset_ = bytes_.size();
    stateSize_ = state.size();
    bytes_.insert(bytes_.end(), state.begin(), state.end());
    mode_ = MovieMode::Recording;
    displayMode_ = displayMode;
    path_ = path;
    return {};
}

std::string Movie::play(const fs::path& path, std::uint64_t checksum, std::string_view core,
                        std::string_view version, std::string& warning) {
    warning.clear();
    if (mode_ != MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    const auto file = file::open(path, file::Mode::Read);
    if (!file || !file::seek(file.get(), 0, SEEK_END)) return "MOVIE COULD NOT BE OPENED.";
    const auto size = file::tell(file.get());
    constexpr auto kInvalid = "MOVIE COULD NOT BE STARTED.";
    if (size < static_cast<std::int64_t>(kHeaderSize) ||
        size > static_cast<std::int64_t>(kMaxFileSize) || !file::seek(file.get(), 0, SEEK_SET)) {
        return kInvalid;
    }
    Bytes bytes(static_cast<std::size_t>(size));
    if (std::fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size() ||
        !std::ranges::equal(kMagic, std::span(bytes).first(kMagic.size()))) {
        return kInvalid;
    }
    std::size_t at = kMagic.size();
    const auto storedChecksum = read(bytes, at, 8);
    const auto stateSize = static_cast<std::size_t>(read(bytes, at, 4));
    const auto coreSize = static_cast<std::size_t>(read(bytes, at, 2));
    const auto versionSize = static_cast<std::size_t>(read(bytes, at, 2));
    const auto frames = static_cast<std::uint32_t>(read(bytes, at, 4));
    const auto displayMode = static_cast<std::uint8_t>(read(bytes, at, 1));
    if (stateSize == 0 || frames == 0 || coreSize + versionSize + stateSize > bytes.size() - at) {
        return kInvalid;
    }
    if (storedChecksum != checksum) return "THIS MOVIE IS FOR A DIFFERENT GAME.";

    const auto* text = reinterpret_cast<const char*>(bytes.data() + at);
    if (std::string_view(text, coreSize) != core) return "THIS MOVIE USES A DIFFERENT CORE.";
    const std::string_view recordedVersion(text + coreSize, versionSize);
    const auto start = at + coreSize + versionSize;
    const auto stream = start + stateSize;
    at = stream;
    for (std::uint32_t f = 0; f < frames; ++f) {
        if (bytes.size() - at < 2) return kInvalid;
        const auto count = static_cast<std::size_t>(read(bytes, at, 2));
        if (count > (bytes.size() - at) / kInputSize) return kInvalid;
        at += count * kInputSize;
    }
    const auto streamEnd = at;
    std::vector<Chapter> chapters;
    std::uint32_t priorChapter = 0;
    std::uint32_t scanFrame = 0;
    auto scan = stream;
    while (at != bytes.size()) {
        if (bytes.size() - at < kChapterHeader) return kInvalid;
        const auto frame = static_cast<std::uint32_t>(read(bytes, at, 4));
        const auto chapterSize = static_cast<std::size_t>(read(bytes, at, 4));
        if (frame <= priorChapter || frame >= frames || chapterSize == 0 ||
            chapterSize > bytes.size() - at) {
            return kInvalid;
        }
        while (scanFrame < frame) {
            const auto count = static_cast<std::size_t>(read(bytes, scan, 2));
            scan += count * kInputSize;
            ++scanFrame;
        }
        const auto payload = std::span(bytes).subspan(at, chapterSize);
        chapters.push_back({frame, scan, {payload.begin(), payload.end()}});
        at += chapterSize;
        priorChapter = frame;
    }
    if (recordedVersion != version) warning = "MOVIE RECORDED WITH A DIFFERENT CORE VERSION.";

    bytes_ = std::move(bytes);
    path_ = path;
    stateOffset_ = start;
    stateSize_ = stateSize;
    offset_ = stream;
    streamEnd_ = streamEnd;
    chapterBytes_ = bytes_.size() - streamEnd;
    chapters_ = std::move(chapters);
    frames_ = frames;
    displayMode_ = displayMode;
    mode_ = MovieMode::Playing;
    return {};
}

std::string Movie::stop() {
    const bool recording = mode_ == MovieMode::Recording;
    if ((recording && frames_ != 0) || chaptersChanged_) {
        for (unsigned i = 0; i < 4; ++i) {
            bytes_[kFrameCountOffset + i] = static_cast<std::uint8_t>(frames_ >> (i * 8));
        }
        const auto streamEnd = recording ? bytes_.size() : streamEnd_;
        auto data = std::span<const std::uint8_t>(bytes_).first(streamEnd);
        Bytes indexed;
        if (!chapters_.empty()) {
            indexed.reserve(streamEnd + chapterBytes_);
            indexed.assign(data.begin(), data.end());
            for (const auto& chapter : chapters_) {
                if (chapter.frame == frames_) break;
                append(indexed, chapter.frame, 4);
                append(indexed, chapter.state.size(), 4);
                indexed.insert(indexed.end(), chapter.state.begin(), chapter.state.end());
            }
            data = indexed;
        }
        if (auto error = file::writeAtomic(path_, data); !error.empty()) return error;
    }
    clear();
    return {};
}

void Movie::clear() { *this = Movie{}; }

bool Movie::insertChapter(Bytes state) {
    if (frame_ == 0 || state.empty()) return false;
    const auto where = std::ranges::lower_bound(chapters_, frame_, {}, &Chapter::frame);
    if (where != chapters_.end() && where->frame == frame_) return false;
    const auto end = mode_ == MovieMode::Recording ? bytes_.size() : streamEnd_;
    if (state.size() + kChapterHeader > kMaxFileSize - end - chapterBytes_) return false;
    chapterBytes_ += kChapterHeader + state.size();
    chapters_.insert(where, Chapter{frame_, offset_, std::move(state)});
    chaptersChanged_ = mode_ == MovieMode::Playing;
    return true;
}

const Movie::Chapter* Movie::chapter(bool next) const {
    if (next) {
        const auto found = std::ranges::upper_bound(chapters_, frame_, {}, &Chapter::frame);
        return found == chapters_.end() ? nullptr : &*found;
    }
    const auto found = std::ranges::lower_bound(chapters_, frame_, {}, &Chapter::frame);
    return found == chapters_.begin() ? nullptr : &*(found - 1);
}

void Movie::seek(const Chapter& chapter) {
    offset_ = chapter.offset;
    frame_ = chapter.frame;
}

void Movie::beginFrame() {
    if (mode_ == MovieMode::Inactive || full_) return;
    inFrame_ = true;
    inputs_.clear();
    if (mode_ != MovieMode::Playing) return;
    const auto count = read(bytes_, offset_, 2);
    for (std::uint64_t i = 0; i < count; ++i) {
        Input key{};
        for (unsigned& field : key) field = static_cast<unsigned>(read(bytes_, offset_, 4));
        const auto value = std::bit_cast<std::int16_t>(
            static_cast<std::uint16_t>(read(bytes_, offset_, 2)));
        inputs_.emplace(key, value);
    }
}

std::optional<std::int16_t> Movie::input(const Input& key) const {
    if (!inFrame_) return std::nullopt;
    if (const auto found = inputs_.find(key); found != inputs_.end()) return found->second;
    if (mode_ == MovieMode::Playing) return 0;
    return std::nullopt;
}

void Movie::recordInput(const Input& key, std::int16_t value) {
    if (inFrame_ && mode_ == MovieMode::Recording) inputs_.emplace(key, value);
}

bool Movie::endFrame() {
    if (!std::exchange(inFrame_, false)) return false;
    if (mode_ == MovieMode::Playing) return ++frame_ == frames_;
    const auto count = static_cast<std::size_t>(std::ranges::count_if(
        inputs_, [](const auto& entry) { return entry.second != 0; }));
    if (count > std::numeric_limits<std::uint16_t>::max() ||
        2 + count * kInputSize > kMaxFileSize - bytes_.size() - chapterBytes_) {
        full_ = true;
        return true;
    }
    append(bytes_, count, 2);
    for (const auto& [key, value] : inputs_) {
        if (value == 0) continue;
        for (const unsigned field : key) append(bytes_, field, 4);
        append(bytes_, std::bit_cast<std::uint16_t>(value), 2);
    }
    frame_ = ++frames_;
    return false;
}

} // namespace retroz::emu
