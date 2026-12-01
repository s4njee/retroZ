#include "util/Png.h"

#include "util/File.h"

#include <miniz.h>

#include <cstdlib>
#include <cstring>
#include <format>

namespace retroz::png {
namespace {

std::uint32_t be32(const std::uint8_t* p) {
    return (std::uint32_t{p[0]} << 24u) | (std::uint32_t{p[1]} << 16u) |
           (std::uint32_t{p[2]} << 8u) | std::uint32_t{p[3]};
}

int paeth(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

std::optional<video::Frame> fail(std::string* error, std::string message) {
    if (error) *error = std::move(message);
    return std::nullopt;
}

} // namespace

std::vector<std::uint8_t> encode(const video::Frame& frame) {
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(frame.width) * frame.height * 3);
    for (std::size_t i = 0; i < frame.pixels.size(); ++i) {
        const std::uint32_t p = frame.pixels[i];
        rgb[i * 3 + 0] = static_cast<std::uint8_t>(p >> 16u);
        rgb[i * 3 + 1] = static_cast<std::uint8_t>(p >> 8u);
        rgb[i * 3 + 2] = static_cast<std::uint8_t>(p);
    }
    std::size_t size = 0;
    void* data = tdefl_write_image_to_png_file_in_memory_ex(
        rgb.data(), static_cast<int>(frame.width), static_cast<int>(frame.height), 3, &size,
        MZ_BEST_COMPRESSION, MZ_FALSE);
    if (!data) return {};
    const auto* begin = static_cast<const std::uint8_t*>(data);
    std::vector<std::uint8_t> out(begin, begin + size);
    mz_free(data);
    return out;
}

std::optional<video::Frame> decode(std::span<const std::uint8_t> bytes, std::string* error,
                                   bool preserveAlpha) {
    static constexpr std::uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (bytes.size() < 8 || std::memcmp(bytes.data(), kSignature, 8) != 0) {
        return fail(error, "not a PNG file");
    }

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    int channels = 0;
    std::vector<std::uint8_t> idat;
    std::size_t pos = 8;
    while (pos + 12 <= bytes.size()) {
        const std::uint32_t length = be32(&bytes[pos]);
        if (length > bytes.size() - pos - 12) return fail(error, "truncated PNG chunk");
        const auto* type = &bytes[pos + 4];
        const auto* data = &bytes[pos + 8];
        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (length != 13) return fail(error, "bad IHDR");
            width = be32(data);
            height = be32(data + 4);
            const int depth = data[8];
            const int colorType = data[9];
            if (depth != 8 || data[12] != 0) {
                return fail(error, "only 8-bit non-interlaced PNGs are supported");
            }
            if (colorType == 2) {
                channels = 3;
            } else if (colorType == 6) {
                channels = 4;
            } else {
                return fail(error, std::format("unsupported PNG color type {}", colorType));
            }
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), data, data + length);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + length;
    }
    if (channels == 0 || width == 0 || height == 0) return fail(error, "missing IHDR");
    if (width > 16384 || height > 16384) return fail(error, "PNG too large");

    std::size_t rawSize = 0;
    void* raw = tinfl_decompress_mem_to_heap(idat.data(), idat.size(), &rawSize,
                                             TINFL_FLAG_PARSE_ZLIB_HEADER);
    if (!raw) return fail(error, "corrupt PNG image data");
    const std::size_t stride = static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);
    if (rawSize < (stride + 1) * height) {
        mz_free(raw);
        return fail(error, "truncated PNG image data");
    }

    std::vector<std::uint8_t> image(stride * height);
    const auto* src = static_cast<const std::uint8_t*>(raw);
    const auto bpp = static_cast<std::size_t>(channels);
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t filter = src[y * (stride + 1)];
        const std::uint8_t* in = src + y * (stride + 1) + 1;
        std::uint8_t* out = image.data() + y * stride;
        const std::uint8_t* prev = y > 0 ? out - stride : nullptr;
        for (std::size_t i = 0; i < stride; ++i) {
            const int a = i >= bpp ? out[i - bpp] : 0;
            const int b = prev ? prev[i] : 0;
            const int c = (prev && i >= bpp) ? prev[i - bpp] : 0;
            int value = in[i];
            switch (filter) {
            case 0: break;
            case 1: value += a; break;
            case 2: value += b; break;
            case 3: value += (a + b) / 2; break;
            case 4: value += paeth(a, b, c); break;
            default: mz_free(raw); return fail(error, "bad PNG filter");
            }
            out[i] = static_cast<std::uint8_t>(value);
        }
    }
    mz_free(raw);

    video::Frame frame;
    frame.width = width;
    frame.height = height;
    frame.pixels.resize(static_cast<std::size_t>(width) * height);
    for (std::size_t i = 0; i < frame.pixels.size(); ++i) {
        const std::uint8_t* p = &image[i * bpp];
        const std::uint32_t alpha = preserveAlpha && channels == 4 ? p[3] : 255u;
        frame.pixels[i] = (alpha << 24u) | (std::uint32_t{p[0]} << 16u) |
                          (std::uint32_t{p[1]} << 8u) | std::uint32_t{p[2]};
    }
    return frame;
}

std::string write(const std::filesystem::path& path, const video::Frame& frame) {
    const auto bytes = encode(frame);
    if (bytes.empty()) return "Could not encode PNG";
    return file::writeAtomic(path, bytes);
}

std::optional<video::Frame> read(const std::filesystem::path& path, std::string* error) {
    const auto bytes = file::readAll(path);
    if (!bytes) return fail(error, "could not read file");
    return decode(*bytes, error);
}

} // namespace retroz::png
