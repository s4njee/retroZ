#include "video/AviWriter.h"

#include "util/Png.h"

#include <array>
#include <bit>
#include <cmath>
#include <format>
#include <numeric>
#include <random>

namespace fs = std::filesystem;

namespace retroz::video {
namespace {

using Bytes = std::vector<std::uint8_t>;
constexpr std::int64_t kMaxFile = 0x7fff'fff0;

constexpr std::uint32_t tag(const char (&text)[5]) {
    return std::uint32_t{text[0] & 255u} | ((text[1] & 255u) << 8u) | ((text[2] & 255u) << 16u) |
           ((text[3] & 255u) << 24u);
}

void append(Bytes& bytes, std::uint32_t value, unsigned size = 4) {
    for (unsigned i = 0; i < size; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8u)));
    }
}

void patch(Bytes& bytes, std::size_t position, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        bytes[position + i] = static_cast<std::uint8_t>(value >> (i * 8u));
    }
}

std::size_t beginChunk(Bytes& data, std::uint32_t id) {
    append(data, id);
    const auto length = data.size();
    append(data, 0);
    return length;
}

void endChunk(Bytes& data, std::size_t length) {
    patch(data, length, static_cast<std::uint32_t>(data.size() - length - 4));
    if ((data.size() & 1u) != 0) data.push_back(0);
}

std::size_t beginList(Bytes& data, std::uint32_t list) {
    const auto size = beginChunk(data, tag("LIST"));
    append(data, list);
    return size;
}

// AVISTREAMHEADER shared by video and PCM. dwLength is filled as frames are written.
std::size_t stream(Bytes& data, std::uint32_t type, std::uint32_t handler, std::uint32_t scale,
                   std::uint32_t rate, std::uint32_t sampleSize, unsigned width, unsigned height) {
    const auto header = beginChunk(data, tag("strh"));
    append(data, type);
    append(data, handler);
    append(data, 0); // flags
    append(data, 0); // priority and language
    append(data, 0); // initial frames
    append(data, scale);
    append(data, rate);
    append(data, 0); // start
    const auto length = data.size();
    append(data, 0);
    append(data, 0);            // suggested buffer size
    append(data, 0xffff'ffffu); // default quality
    append(data, sampleSize);
    append(data, 0); // left and top
    append(data, width, 2);
    append(data, height, 2);
    endChunk(data, header);
    return length;
}

bool write(std::FILE* file, std::span<const std::uint8_t> data) {
    return data.empty() || std::fwrite(data.data(), 1, data.size(), file) == data.size();
}

bool patch(std::FILE* handle, std::int64_t offset, std::uint32_t value) {
    std::array<std::uint8_t, 4> bytes{};
    for (unsigned i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(value >> (i * 8u));
    }
    return file::seek(handle, offset, SEEK_SET) && write(handle, bytes);
}

} // namespace

AviWriter::~AviWriter() { discard(); }

std::string AviWriter::start(const fs::path& path, unsigned width, unsigned height, double fps,
                             double sampleRate) {
    if (open()) return "A video dump is already open";
    if (width == 0 || height == 0 || width > 8192 || height > 8192 || !std::isfinite(fps) ||
        fps < 1 || fps > 1000 || !std::isfinite(sampleRate) || sampleRate < 1 ||
        sampleRate > 192000) {
        return "The core supplied an unsupported video or audio format";
    }
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec || fs::exists(path, ec) || ec) return "Could not reserve the video dump filename";
    std::random_device random;
    const auto tempDir = path.parent_path() / std::format(".retroz-dump-{:08x}", random());
    if (!fs::create_directory(tempDir, ec)) return "Could not reserve the video dump file";
    temporary_ = tempDir / "capture.avi";
    file_ = file::open(temporary_, file::Mode::Create);
    if (!file_) {
        discard();
        return "Could not open the video dump file";
    }
    path_ = path;
    width_ = width;
    height_ = height;
    videoFrames_ = audioFrames_ = 0;
    index_.clear();

    auto rate = static_cast<std::uint32_t>(std::llround(fps * 1'000'000.0));
    const auto divisor = std::gcd(rate, 1'000'000u);
    rate /= divisor;
    const auto scale = 1'000'000u / divisor;
    const auto hz = static_cast<std::uint32_t>(std::llround(sampleRate));
    Bytes header;
    append(header, tag("RIFF"));
    append(header, 0); // RIFF size, filled in finish()
    append(header, tag("AVI "));
    const auto hdrl = beginList(header, tag("hdrl"));
    const auto avih = beginChunk(header, tag("avih"));
    append(header, static_cast<std::uint32_t>(std::llround(1'000'000.0 / fps)));
    append(header, 0);     // max bytes per second, unspecified
    append(header, 0);     // alignment padding
    append(header, 0x110); // AVIF_HASINDEX | AVIF_ISINTERLEAVED
    totalFrames_ = header.size();
    append(header, 0);
    append(header, 0); // initial frames
    append(header, 2); // streams
    append(header, 0); // suggested buffer size
    append(header, width);
    append(header, height);
    header.insert(header.end(), 16, 0); // reserved
    endChunk(header, avih);

    const auto video = beginList(header, tag("strl"));
    videoLength_ = stream(header, tag("vids"), tag("MPNG"), scale, rate, 0, width, height);
    const auto bitmap = beginChunk(header, tag("strf"));
    append(header, 40); // BITMAPINFOHEADER
    append(header, width);
    append(header, height);
    append(header, 1, 2); // planes
    append(header, 24, 2);
    append(header, tag("MPNG"));
    append(header, width * height * 3);
    header.insert(header.end(), 16, 0); // pixels per meter and palette sizes
    endChunk(header, bitmap);
    endChunk(header, video);

    const auto audio = beginList(header, tag("strl"));
    audioLength_ = stream(header, tag("auds"), 0, 4, hz * 4, 4, 0, 0);
    const auto wave = beginChunk(header, tag("strf"));
    append(header, 1, 2); // WAVE_FORMAT_PCM
    append(header, 2, 2); // stereo
    append(header, hz);
    append(header, hz * 4);
    append(header, 4, 2);  // block alignment
    append(header, 16, 2); // bits per sample
    append(header, 0, 2);  // extra bytes
    endChunk(header, wave);
    endChunk(header, audio);
    endChunk(header, hdrl);
    movi_ = static_cast<std::int64_t>(beginList(header, tag("movi")) + 4);
    if (!write(file_.get(), header)) {
        discard();
        return "Could not write the video dump header";
    }
    return {};
}

bool AviWriter::chunk(std::uint32_t id, std::span<const std::uint8_t> data) {
    const auto offset = file::tell(file_.get()) - movi_;
    if (offset < 0) return false;
    const auto size = static_cast<std::uint32_t>(data.size());
    Bytes header;
    append(header, id);
    append(header, size);
    constexpr std::array<std::uint8_t, 1> zero{};
    if (!write(file_.get(), header) || !write(file_.get(), data) ||
        (size % 2 != 0 && !write(file_.get(), zero))) {
        return false;
    }
    index_.push_back({id, static_cast<std::uint32_t>(offset), size});
    return true;
}

std::string AviWriter::frame(const Frame& picture, std::span<const std::int16_t> audio) {
    if (!open()) return "No video dump is open";
    if (picture.width != width_ || picture.height != height_ ||
        picture.pixels.size() != static_cast<std::size_t>(width_) * height_ ||
        audio.size() % 2 != 0 || audio.size() > 192000u * 2u) {
        return "The core changed the video or audio format during the dump";
    }
    const auto image = png::encode(picture);
    if (image.empty()) return "Could not encode the video frame";
    const auto pos = file::tell(file_.get());
    const auto next = image.size() + audio.size_bytes() + 26 + (index_.size() + 2) * 16;
    if (pos < 0 || next > static_cast<std::uint64_t>(kMaxFile - pos)) {
        return "The video dump reached the 2 GB AVI limit";
    }
    Bytes samples;
    samples.reserve(audio.size_bytes());
    for (const auto value : audio) append(samples, std::bit_cast<std::uint16_t>(value), 2);
    if (!chunk(tag("00dc"), image) || (!samples.empty() && !chunk(tag("01wb"), samples))) {
        discard();
        return "Could not write the video or audio frame";
    }
    ++videoFrames_;
    audioFrames_ += static_cast<std::uint32_t>(audio.size() / 2);
    return {};
}

std::string AviWriter::finish() {
    if (!open()) return {};
    if (videoFrames_ == 0) {
        discard();
        return "The video dump has no frames";
    }
    const auto indexAt = file::tell(file_.get());
    Bytes index;
    const auto length = beginChunk(index, tag("idx1"));
    for (const auto& entry : index_) {
        append(index, entry.tag);
        append(index, 0x10); // keyframe
        append(index, entry.offset);
        append(index, entry.bytes);
    }
    endChunk(index, length);
    auto* handle = file_.get();
    const bool valid =
        indexAt > movi_ && write(handle, index) &&
        patch(handle, 4,
              static_cast<std::uint32_t>(indexAt + static_cast<std::int64_t>(index.size()) - 8)) &&
        patch(handle, movi_ - 4, static_cast<std::uint32_t>(indexAt - movi_)) &&
        patch(handle, static_cast<std::int64_t>(totalFrames_), videoFrames_) &&
        patch(handle, static_cast<std::int64_t>(videoLength_), videoFrames_) &&
        patch(handle, static_cast<std::int64_t>(audioLength_), audioFrames_) &&
        std::fflush(handle) == 0;
    file_.reset();
    std::error_code ec;
    if (valid) fs::rename(temporary_, path_, ec);
    discard();
    return valid && !ec ? std::string{} : "Could not finish the video dump";
}

void AviWriter::discard() {
    file_.reset();
    if (temporary_.empty()) return;
    std::error_code ec;
    fs::remove(temporary_, ec);
    fs::remove(temporary_.parent_path(), ec);
    temporary_.clear();
}

} // namespace retroz::video
