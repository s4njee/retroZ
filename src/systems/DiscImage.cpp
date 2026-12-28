#include "systems/DiscImage.h"

#include "platform/Platform.h"
#include "util/File.h"

#include <libchdr/chd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <limits>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace retroz::systems {
namespace {

// How a track stores its sectors.
struct Layout {
    std::size_t sectorBytes; // without a .chd's subcode
    std::size_t dataOffset;
    bool raw; // 2352 bytes with a header, whose mode byte settles dataOffset
};

constexpr std::size_t kRawSector = 2352;

// The names cue sheets and .chd files use. nullopt for audio and unknown types.
std::optional<Layout> layoutOf(std::string_view type) {
    if (type == "MODE1_RAW" || type == "MODE2_RAW" || type == "MODE1/2352" ||
        type == "MODE2/2352" || type == "CDI/2352") {
        return Layout{kRawSector, 0, true};
    }
    if (type == "MODE1" || type == "MODE2_FORM1" || type == "MODE1/2048" || type == "MODE2/2048") {
        return Layout{2048, 0, false};
    }
    // Mode 2 without the sync and header: eight bytes of subheader, then the data.
    if (type == "MODE2" || type == "MODE2_FORM_MIX" || type == "MODE2/2336" || type == "CDI/2336") {
        return Layout{2336, 8, false};
    }
    return std::nullopt;
}

// Copies a sector's user data.
void userData(std::span<const std::uint8_t> sector, const Layout& layout,
              std::span<std::uint8_t, kDiscSector> out) {
    // A raw sector's header is 12 sync bytes, an address and the mode. Mode 2 adds a subheader.
    const std::size_t offset = !layout.raw ? layout.dataOffset : sector[15] == 1 ? 16 : 24;
    std::ranges::copy(sector.subspan(offset, kDiscSector), out.begin());
}

class FileSource final : public ByteSource {
public:
    static std::unique_ptr<FileSource> open(const fs::path& path) {
        std::error_code ec;
        const auto size = fs::file_size(path, ec);
        if (ec) return nullptr;
        auto file = file::open(path, file::Mode::Read);
        if (!file) return nullptr;
        return std::unique_ptr<FileSource>(new FileSource(std::move(file), size));
    }
    std::uint64_t size() const override { return size_; }
    std::size_t read(std::uint64_t offset, std::span<std::uint8_t> out) override {
        if (offset >= size_ ||
            !file::seek(file_.get(), static_cast<std::int64_t>(offset), SEEK_SET))
            return 0;
        return std::fread(out.data(), 1, out.size(), file_.get());
    }

private:
    FileSource(file::Handle file, std::uint64_t size) : file_(std::move(file)), size_(size) {}
    file::Handle file_;
    std::uint64_t size_;
};

class MemorySource final : public ByteSource {
public:
    explicit MemorySource(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes)) {}
    std::uint64_t size() const override { return bytes_.size(); }
    std::size_t read(std::uint64_t offset, std::span<std::uint8_t> out) override {
        if (offset >= bytes_.size()) return 0;
        const auto from = std::span(bytes_).subspan(static_cast<std::size_t>(offset));
        const auto count = std::min(from.size(), out.size());
        std::ranges::copy(from.first(count), out.begin());
        return count;
    }

private:
    std::vector<std::uint8_t> bytes_;
};

// --- CHD ----------------------------------------------------------------------------------------

std::uint64_t bigEndian(std::span<const std::uint8_t> bytes) {
    std::uint64_t value = 0;
    for (const std::uint8_t b : bytes) value = value << 8u | b;
    return value;
}

// libchdr's view of a ByteSource.
class ChdFile {
public:
    explicit ChdFile(std::unique_ptr<ByteSource> source) : source_(std::move(source)) {
        file_.argp = this;
        file_.fsize = [](struct chd_core_file* f) { return self(f).source_->size(); };
        file_.fread = [](void* to, std::size_t size, std::size_t count, struct chd_core_file* f) {
            ChdFile& file = self(f);
            if (size == 0) return std::size_t{0};
            const auto read = file.source_->read(
                file.position_, std::span(static_cast<std::uint8_t*>(to), size * count));
            file.position_ += read;
            return read / size;
        };
        file_.fclose = [](struct chd_core_file*) { return 0; }; // this object owns the source
        file_.fseek = [](struct chd_core_file* f, std::int64_t offset, int origin) {
            // libchdr only seeks from the start.
            if (origin != SEEK_SET || offset < 0) return -1;
            self(f).position_ = static_cast<std::uint64_t>(offset);
            return 0;
        };
    }
    ChdFile(const ChdFile&) = delete;
    ChdFile& operator=(const ChdFile&) = delete;

    ByteSource& source() { return *source_; }
    core_file* get() { return &file_; }

private:
    static ChdFile& self(struct chd_core_file* f) { return *static_cast<ChdFile*>(f->argp); }
    std::unique_ptr<ByteSource> source_;
    std::uint64_t position_ = 0;
    core_file file_{};
};

constexpr std::size_t kChdHeader = 124;                        // version 5's
constexpr std::size_t kChdFrame = kRawSector + 96;             // a CD sector and its subcode
constexpr std::uint32_t kMaxHunk = 1024 * 1024;                // the most chdman writes
constexpr std::uint64_t kMaxDisc = 10ull * 1024 * 1024 * 1024; // libchdr's limit
constexpr std::uint8_t kSelfReference = 5;   // map entry types: another hunk of this file,
constexpr std::uint8_t kParentReference = 6; // or of a parent file

// libchdr trusts parts of a file that could make it loop, recurse without end or reserve
// gigabytes. This checks them first.
bool safeHeader(ByteSource& file) {
    std::array<std::uint8_t, kChdHeader> h;
    if (file.read(0, h) != h.size() ||
        !std::ranges::equal(std::span(h).first(8), std::string_view("MComprHD"), {}, {},
                            [](char c) { return std::uint8_t(c); }))
        return false;
    const auto field = [&](std::size_t at, std::size_t bytes) {
        return bigEndian(std::span(h).subspan(at, bytes));
    };
    const auto discBytes = field(32, 8), hunkBytes = field(56, 4), unitBytes = field(60, 4);
    if (field(8, 4) != kChdHeader || field(12, 4) != 5) return false;
    if (discBytes == 0 || discBytes > kMaxDisc || hunkBytes == 0 || hunkBytes > kMaxHunk ||
        unitBytes == 0 || hunkBytes % unitBytes != 0 || discBytes / hunkBytes > kMaxDisc / 2048)
        return false;
    if (field(16, 4) == 0) return true; // not compressed: a plain map
    // The compressed map's header ends with the widths of its bit fields.
    std::array<std::uint8_t, 16> map;
    return file.read(field(40, 8), map) == map.size() &&
           std::ranges::all_of(std::span(map).subspan(12, 3), [](auto bits) { return bits < 32; });
}

struct ChdTrack {
    std::string type;
    std::uint64_t frames = 0;
    std::uint64_t pregap = 0; // frames of it stored in the track
    bool gdrom = false;
};

// "TRACK:1 TYPE:MODE2_RAW SUBTYPE:NONE FRAMES:1000 PREGAP:0 PGTYPE:MODE1 ..."
ChdTrack parseTrack(std::string_view text) {
    ChdTrack track;
    bool stored = false;
    while (!text.empty()) {
        const auto space = text.find(' ');
        const auto word = text.substr(0, space);
        text.remove_prefix(space == std::string_view::npos ? text.size() : space + 1);
        const auto colon = word.find(':');
        if (colon == std::string_view::npos) continue;
        const auto key = word.substr(0, colon), value = word.substr(colon + 1);
        std::uint32_t number = 0;
        std::from_chars(value.data(), value.data() + value.size(), number);
        if (key == "TYPE") track.type = value;
        if (key == "FRAMES") track.frames = number;
        if (key == "PREGAP") track.pregap = number;
        if (key == "PGTYPE") stored = value.starts_with('V');
    }
    if (!stored) track.pregap = 0;
    return track;
}

std::vector<ChdTrack> readTracks(ByteSource& file, std::uint64_t offset) {
    std::vector<ChdTrack> tracks;
    // A CD has up to 99 tracks. The limit also ends a list that loops.
    for (int entry = 0; offset != 0 && entry < 128; ++entry) {
        std::array<std::uint8_t, 16> h;
        if (file.read(offset, h) != h.size()) break;
        const auto tag = bigEndian(std::span(h).first(4));
        const bool gdrom = tag == GDROM_TRACK_METADATA_TAG || tag == GDROM_OLD_METADATA_TAG;
        if (tag == CDROM_TRACK_METADATA_TAG || tag == CDROM_TRACK_METADATA2_TAG || gdrom) {
            const auto length = std::min<std::uint64_t>(bigEndian(std::span(h).subspan(5, 3)), 256);
            std::string text(static_cast<std::size_t>(length), '\0');
            const auto read =
                file.read(offset + h.size(),
                          std::span(reinterpret_cast<std::uint8_t*>(text.data()), text.size()));
            text.resize(std::min(read, text.find('\0')));
            auto track = parseTrack(text);
            track.gdrom = gdrom;
            tracks.push_back(std::move(track));
        }
        offset = bigEndian(std::span(h).subspan(8, 8));
    }
    return tracks;
}

class Chd final : public DiscTrack {
public:
    explicit Chd(std::unique_ptr<ByteSource> source) : file_(std::move(source)) {}
    ~Chd() override { chd_close(chd_); }

    bool open() {
        if (!safeHeader(file_.source())) return false;
        if (chd_open_core_file(file_.get(), CHD_OPEN_READ, nullptr, &chd_) != CHDERR_NONE) {
            chd_ = nullptr;
            return false;
        }
        header_ = chd_get_header(chd_);
        hunk_.resize(header_->hunkbytes);
        if (header_->unitbytes != kChdFrame) return true; // a DVD or UMD: plain sectors
        std::uint64_t frame = 0;
        const auto tracks = readTracks(file_.source(), header_->metaoffset);
        for (std::size_t index = 0; index < tracks.size(); ++index) {
            const auto& track = tracks[index];
            // The first two GD-ROM tracks belong to the low-density CD area. The
            // first high-density data track contains the Dreamcast boot header.
            const auto layout = track.gdrom && index < 2 ? std::nullopt : layoutOf(track.type);
            if (layout) {
                layout_ = *layout;
                stride_ = kChdFrame;
                start_ = (frame + track.pregap) * kChdFrame;
                end_ = std::min(end_, (frame + track.frames) * kChdFrame);
                return true;
            }
            frame += (track.frames + 3) / 4 * 4; // tracks start at multiples of four frames
        }
        return false;
    }

    bool read(std::uint32_t sector, std::span<std::uint8_t, kDiscSector> out) override {
        std::array<std::uint8_t, kRawSector> bytes;
        const auto stored = std::span(bytes).first(layout_.sectorBytes);
        const std::uint64_t offset = start_ + std::uint64_t{sector} * stride_;
        if (offset + stored.size() > std::min(end_, header_->logicalbytes) ||
            !readBytes(offset, stored))
            return false;
        userData(stored, layout_, out);
        return true;
    }

private:
    bool readBytes(std::uint64_t offset, std::span<std::uint8_t> out) {
        while (!out.empty()) {
            if (!loadHunk(offset / hunk_.size())) return false;
            const auto from = std::span(hunk_).subspan(offset % hunk_.size());
            const auto count = std::min(from.size(), out.size());
            std::ranges::copy(from.first(count), out.begin());
            out = out.subspan(count);
            offset += count;
        }
        return true;
    }

    bool loadHunk(std::uint64_t index) {
        if (index == loaded_) return true;
        const auto wanted = index;
        // Follow references to identical hunks here: libchdr does it by recursion, without
        // noticing a circle. chdman points at the first copy, so one step is enough.
        if (header_->compression[0] != CHD_CODEC_NONE) {
            for (int step = 0;; ++step) {
                if (index >= header_->totalhunks || step > 8) return false;
                const std::span entry(header_->rawmap + index * 12, 12);
                if (entry[0] == kParentReference) return false;
                if (entry[0] != kSelfReference) break;
                index = bigEndian(entry.subspan(4, 6));
            }
        }
        if (index >= header_->totalhunks) return false;
        loaded_ = kNone;
        if (chd_read(chd_, static_cast<std::uint32_t>(index), hunk_.data()) != CHDERR_NONE)
            return false;
        loaded_ = wanted;
        return true;
    }

    static constexpr auto kNone = std::numeric_limits<std::uint64_t>::max();
    ChdFile file_;
    chd_file* chd_ = nullptr;
    const chd_header* header_ = nullptr;
    std::vector<std::uint8_t> hunk_;
    std::uint64_t loaded_ = kNone;
    Layout layout_{kDiscSector, 0, false};
    std::uint64_t stride_ = kDiscSector;
    std::uint64_t start_ = 0, end_ = kNone;
};

// --- Cue sheets ---------------------------------------------------------------------------------

class CueFile final : public DiscTrack {
public:
    CueFile(std::unique_ptr<ByteSource> file, const CueTrack& track)
        : file_(std::move(file)), track_(track) {}

    bool read(std::uint32_t sector, std::span<std::uint8_t, kDiscSector> out) override {
        std::array<std::uint8_t, kRawSector> bytes;
        const auto stored = std::span(bytes).first(track_.sectorBytes);
        const auto offset = track_.offset + std::uint64_t{sector} * track_.sectorBytes;
        if (file_->read(offset, stored) != stored.size()) return false;
        userData(stored, {track_.sectorBytes, track_.dataOffset, track_.raw}, out);
        return true;
    }

private:
    std::unique_ptr<ByteSource> file_;
    CueTrack track_;
};

// Takes the next word, or the text in quotes, off the front of a cue sheet line.
std::string_view nextWord(std::string_view& line) {
    const auto start = line.find_first_not_of(" \t");
    if (start == std::string_view::npos) return line = {};
    line.remove_prefix(start);
    const bool quoted = line.front() == '"';
    if (quoted) line.remove_prefix(1);
    const auto end = std::min(quoted ? line.find('"') : line.find_first_of(" \t"), line.size());
    const auto word = line.substr(0, end);
    line.remove_prefix(std::min(end + (quoted ? 1u : 0u), line.size()));
    return word;
}

std::string upper(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

// "mm:ss:ff" in frames, 75 a second.
std::optional<std::uint64_t> frames(std::string_view time) {
    std::array<std::uint32_t, 3> part{};
    for (std::size_t i = 0; i < part.size(); ++i) {
        const auto* end = time.data() + time.size();
        const auto [next, error] = std::from_chars(time.data(), end, part[i]);
        if (error != std::errc{} || part[i] > 999 || (i < 2 && (next == end || *next != ':')))
            return std::nullopt;
        if (i < 2) time.remove_prefix(static_cast<std::size_t>(next - time.data()) + 1);
    }
    return (std::uint64_t{part[0]} * 60 + part[1]) * 75 + part[2];
}

} // namespace

std::unique_ptr<DiscTrack> openChd(std::unique_ptr<ByteSource> file) {
    if (!file) return nullptr;
    auto chd = std::make_unique<Chd>(std::move(file));
    if (!chd->open()) return nullptr;
    return chd;
}

std::unique_ptr<DiscTrack> openChd(std::vector<std::uint8_t> bytes) {
    return openChd(std::make_unique<MemorySource>(std::move(bytes)));
}

std::vector<std::string> cueFiles(std::string_view sheet) {
    std::vector<std::string> files;
    if (sheet.starts_with("\xEF\xBB\xBF")) sheet.remove_prefix(3);
    while (!sheet.empty()) {
        const auto newline = std::min(sheet.find('\n'), sheet.size());
        auto line = sheet.substr(0, newline);
        sheet.remove_prefix(std::min(newline + 1, sheet.size()));
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (upper(nextWord(line)) != "FILE") continue;
        const auto name = nextWord(line);
        if (!name.empty() && std::ranges::find(files, name) == files.end())
            files.emplace_back(name);
    }
    return files;
}

std::optional<CueTrack> firstDataTrack(std::string_view sheet) {
    CueTrack track;
    std::optional<Layout> layout; // of the current track, if it holds data
    std::uint64_t start = 0;      // where the current track starts in its file, in bytes...
    std::uint64_t startFrame = 0; // ...and in frames
    std::size_t sectorBytes = kRawSector;
    bool started = false; // the current track had an INDEX
    while (!sheet.empty()) {
        const auto newline = std::min(sheet.find('\n'), sheet.size());
        auto line = sheet.substr(0, newline);
        sheet.remove_prefix(std::min(newline + 1, sheet.size()));
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.starts_with("\xEF\xBB\xBF")) line.remove_prefix(3);

        const std::string command = upper(nextWord(line));
        if (command == "FILE") {
            track.file = nextWord(line);
            layout.reset();
            start = startFrame = 0;
            sectorBytes = kRawSector;
            started = false;
        } else if (command == "TRACK") {
            nextWord(line); // its number
            layout = layoutOf(upper(nextWord(line)));
            started = false;
        } else if (command == "INDEX") {
            const std::string_view number = nextWord(line);
            const auto at = frames(nextWord(line));
            if (!at || *at < startFrame) continue;
            // The sectors before a track's first index belong to the track before it.
            const std::size_t own = layout ? layout->sectorBytes : kRawSector;
            start += (*at - startFrame) * (started ? own : sectorBytes);
            startFrame = *at;
            sectorBytes = own;
            started = true;
            if (layout && (number == "01" || number == "1") && !track.file.empty()) {
                track.offset = start;
                track.sectorBytes = layout->sectorBytes;
                track.dataOffset = layout->dataOffset;
                track.raw = layout->raw;
                return track;
            }
        }
    }
    return std::nullopt;
}

namespace {

std::string readCueSheet(const fs::path& path) {
    auto cue = FileSource::open(path);
    if (!cue) return {};
    // Cue sheets are short. Anything longer has its tracks in the part this reads, or isn't one.
    std::string sheet(static_cast<std::size_t>(std::min<std::uint64_t>(cue->size(), 0x10000)),
                      '\0');
    sheet.resize(
        cue->read(0, std::span(reinterpret_cast<std::uint8_t*>(sheet.data()), sheet.size())));
    return sheet;
}

} // namespace

std::filesystem::path cueDataFile(const fs::path& path) {
    const auto sheet = readCueSheet(path);
    const auto track = firstDataTrack(sheet);
    if (!track || track->offset != 0 || cueFiles(sheet).size() != 1) return {};
    return path.parent_path() / platform::pathFromUtf8(track->file);
}

std::unique_ptr<DiscTrack> openDiscTrack(const fs::path& path, std::string_view extension) {
    if (extension == "chd") return openChd(FileSource::open(path));
    if (extension != "cue") return nullptr;
    const auto track = firstDataTrack(readCueSheet(path));
    if (!track) return nullptr;
    const fs::path name = platform::pathFromUtf8(track->file);
    auto file = FileSource::open(name.is_absolute() ? name : path.parent_path() / name);
    if (!file) return nullptr;
    return std::make_unique<CueFile>(std::move(file), *track);
}

} // namespace retroz::systems
