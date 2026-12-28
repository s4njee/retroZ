#pragma once

#include "util/File.h"
#include "video/Frame.h"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace retroz::video {

// Streams AVI with a lossless PNG and stereo PCM for each emulated frame. The AVI index and
// lengths are written at the end, then the temporary file is published in the same directory.
class AviWriter {
public:
    AviWriter() = default;
    ~AviWriter();
    AviWriter(const AviWriter&) = delete;
    AviWriter& operator=(const AviWriter&) = delete;

    bool open() const { return static_cast<bool>(file_); }
    std::string start(const std::filesystem::path& path, unsigned width, unsigned height,
                      double fps, double sampleRate);
    std::string frame(const Frame& picture, std::span<const std::int16_t> audio);
    std::string finish();
    const std::filesystem::path& path() const { return path_; }

private:
    struct Entry {
        std::uint32_t tag, offset, bytes;
    };
    bool chunk(std::uint32_t tag, std::span<const std::uint8_t> data);
    void discard();

    file::Handle file_;
    std::filesystem::path temporary_;
    std::filesystem::path path_;
    std::vector<Entry> index_;
    std::int64_t movi_ = 0;
    std::size_t totalFrames_ = 0, videoLength_ = 0, audioLength_ = 0;
    unsigned width_ = 0, height_ = 0;
    std::uint32_t videoFrames_ = 0, audioFrames_ = 0;
};

} // namespace retroz::video
