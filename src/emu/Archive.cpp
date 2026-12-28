#include "emu/Archive.h"

#include "systems/Systems.h"

#include <7z.h>
#include <7zCrc.h>
#include <miniz.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <span>
#include <unordered_map>
#include <utility>

namespace retroz::emu {
namespace {

// --- .zip ---------------------------------------------------------------------------------------

class ZipArchive final : public Archive {
public:
    ZipArchive(std::vector<std::uint8_t> bytes, std::uint64_t limit)
        : bytes_(std::move(bytes)), limit_(limit) {
        mz_zip_zero_struct(&zip_);
        ok_ = !bytes_.empty() && mz_zip_reader_init_mem(&zip_, bytes_.data(), bytes_.size(), 0);
    }
    ~ZipArchive() override {
        if (ok_) mz_zip_reader_end(&zip_);
    }

    bool ok() const { return ok_; }
    std::string_view extension() const override { return "zip"; }
    unsigned count() const override { return zip_.m_total_files; }

    std::optional<std::string> name(unsigned index) override {
        if (mz_zip_reader_is_file_a_directory(&zip_, index)) return std::nullopt;
        const mz_uint length = mz_zip_reader_get_filename(&zip_, index, nullptr, 0);
        if (length <= 1) return std::nullopt;
        std::string name(length, '\0');
        mz_zip_reader_get_filename(&zip_, index, name.data(), length);
        name.pop_back();
        if (name.find('\0') != std::string::npos) return std::nullopt;
        return name;
    }

    bool supported(unsigned index) override {
        return mz_zip_reader_is_file_supported(&zip_, index) != 0;
    }

    std::optional<std::vector<std::uint8_t>> extract(unsigned index) override {
        problem_ = check(index);
        if (problem_ != Problem::None) return std::nullopt;
        std::size_t size = 0;
        const std::unique_ptr<void, decltype(&mz_free)> data(
            mz_zip_reader_extract_to_heap(&zip_, index, &size, 0), &mz_free);
        problem_ = data ? Problem::None : Problem::Damaged;
        if (!data) return std::nullopt;
        const auto* begin = static_cast<const std::uint8_t*>(data.get());
        return std::vector<std::uint8_t>(begin, begin + size);
    }

    std::vector<std::uint8_t> header(unsigned index) override {
        // miniz's own way to read part of a file never ends if the file's data stops short. Take
        // only where the data is from it: this fails unless all of it is in the archive.
        const std::unique_ptr<mz_zip_reader_extract_iter_state,
                              decltype(&mz_zip_reader_extract_iter_free)>
            entry(mz_zip_reader_extract_iter_new(&zip_, index, MZ_ZIP_FLAG_COMPRESSED_DATA),
                  &mz_zip_reader_extract_iter_free);
        problem_ = entry ? check(index) : Problem::Damaged;
        if (problem_ != Problem::None) return {};
        const auto& file = entry->file_stat;
        const auto* packed = static_cast<const std::uint8_t*>(entry->pRead_buf);
        auto packedSize = static_cast<std::size_t>(file.m_comp_size);
        std::vector<std::uint8_t> header(static_cast<std::size_t>(
            std::min<std::uint64_t>(file.m_uncomp_size, systems::kHeaderBytes)));
        if (file.m_method == 0) {
            std::copy_n(packed, header.size(), header.begin());
            return header;
        }
        if (header.empty()) return header;
        auto inflator = std::make_unique<tinfl_decompressor>();
        tinfl_init(inflator.get());
        std::size_t size = header.size();
        const auto status =
            tinfl_decompress(inflator.get(), packed, &packedSize, header.data(), header.data(),
                             &size, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        if (status < TINFL_STATUS_DONE) problem_ = Problem::Damaged;
        header.resize(problem_ == Problem::None ? size : 0);
        return header;
    }

private:
    // What is wrong with a file before unpacking it. miniz "unpacks" a folder, or a file that has
    // a size but no data, to memory that nothing was written to.
    Problem check(unsigned index) {
        mz_zip_archive_file_stat file;
        if (!mz_zip_reader_file_stat(&zip_, index, &file) || file.m_is_directory)
            return Problem::Damaged;
        if (!file.m_is_supported) return Problem::Unsupported;
        if (file.m_uncomp_size > limit_) return Problem::TooBig;
        const bool sizesAgree = file.m_method == 0
                                    ? file.m_comp_size == file.m_uncomp_size
                                    : file.m_comp_size > 0 || file.m_uncomp_size == 0;
        return sizesAgree ? Problem::None : Problem::Damaged;
    }

    std::vector<std::uint8_t> bytes_;
    std::uint64_t limit_;
    mz_zip_archive zip_{};
    bool ok_ = false;
};

// --- .7z ----------------------------------------------------------------------------------------

// The SDK's memory. A damaged archive can ask for any amount, and the SDK loses track of some of
// it when a header repeats a part, so this has a limit and frees what is left.
class SdkMemory {
public:
    explicit SdkMemory(std::uint64_t limit) : limit_(limit) {}
    ~SdkMemory() {
        for (const auto& [address, size] : blocks_) std::free(address);
    }
    SdkMemory(const SdkMemory&) = delete;
    SdkMemory& operator=(const SdkMemory&) = delete;

    ISzAllocPtr get() const { return &calls_.functions; }

private:
    struct Calls {
        ISzAlloc functions; // first, so that a pointer to it is one to the whole
        SdkMemory* self;
    };

    static SdkMemory& from(ISzAllocPtr p) { return *reinterpret_cast<const Calls*>(p)->self; }
    static void* allocate(ISzAllocPtr p, std::size_t size) {
        auto& memory = from(p);
        if (size == 0 || size > memory.limit_ - memory.used_) return nullptr;
        void* address = std::malloc(size);
        if (!address) return nullptr;
        memory.blocks_.emplace(address, size);
        memory.used_ += size;
        return address;
    }
    static void release(ISzAllocPtr p, void* address) {
        auto& memory = from(p);
        const auto block = memory.blocks_.find(address);
        if (block == memory.blocks_.end()) return;
        memory.used_ -= block->second;
        memory.blocks_.erase(block);
        std::free(address);
    }

    std::uint64_t limit_;
    std::uint64_t used_ = 0;
    std::unordered_map<void*, std::size_t> blocks_;
    Calls calls_{{&allocate, &release}, this};
};

// The archive's bytes, as the SDK reads them.
class SdkStream {
public:
    explicit SdkStream(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    SdkStream(const SdkStream&) = delete;
    SdkStream& operator=(const SdkStream&) = delete;

    ILookInStreamPtr get() const { return &calls_.functions; }

private:
    struct Calls {
        ILookInStream functions;
        SdkStream* self;
    };

    static SdkStream& from(ILookInStreamPtr p) { return *reinterpret_cast<const Calls*>(p)->self; }
    std::span<const std::uint8_t> rest() const {
        return bytes_.subspan(std::min(position_, bytes_.size()));
    }
    static SRes look(ILookInStreamPtr p, const void** data, std::size_t* size) {
        const auto rest = from(p).rest();
        *data = rest.data();
        *size = std::min(*size, rest.size());
        return SZ_OK;
    }
    static SRes skip(ILookInStreamPtr p, std::size_t count) {
        from(p).position_ += std::min(count, from(p).rest().size());
        return SZ_OK;
    }
    static SRes read(ILookInStreamPtr p, void* data, std::size_t* size) {
        const auto rest = from(p).rest();
        *size = std::min(*size, rest.size());
        std::ranges::copy(rest.first(*size), static_cast<std::uint8_t*>(data));
        from(p).position_ += *size;
        return SZ_OK;
    }
    static SRes seek(ILookInStreamPtr p, Int64* position, ESzSeek origin) {
        auto& stream = from(p);
        const auto size = static_cast<Int64>(stream.bytes_.size());
        const Int64 start = origin == SZ_SEEK_SET   ? 0
                            : origin == SZ_SEEK_CUR ? static_cast<Int64>(stream.position_)
                                                    : size;
        if (*position < -start || *position > size - start) return SZ_ERROR_INPUT_EOF;
        *position += start;
        stream.position_ = static_cast<std::size_t>(*position);
        return SZ_OK;
    }

    std::span<const std::uint8_t> bytes_;
    std::size_t position_ = 0; // never past the end
    Calls calls_{{&look, &skip, &read, &seek}, this};
};

std::string utf8(std::span<const UInt16> text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        std::uint32_t c = text[i];
        const bool pair = c >= 0xD800 && c < 0xDC00 && i + 1 < text.size() &&
                          text[i + 1] >= 0xDC00 && text[i + 1] < 0xE000;
        if (pair) {
            c = 0x10000 + ((c - 0xD800) << 10) + (text[++i] - 0xDC00u);
        } else if (c >= 0xD800 && c < 0xE000) {
            c = 0xFFFD; // half of a pair
        }
        const auto put = [&](std::uint32_t byte) { out += static_cast<char>(byte); };
        if (c < 0x80) {
            put(c);
            continue;
        }
        if (c < 0x800) {
            put(0xC0 | (c >> 6));
        } else {
            if (c < 0x10000) {
                put(0xE0 | (c >> 12));
            } else {
                put(0xF0 | (c >> 18));
                put(0x80 | ((c >> 12) & 0x3F));
            }
            put(0x80 | ((c >> 6) & 0x3F));
        }
        put(0x80 | (c & 0x3F));
    }
    return out;
}

class SevenZipArchive final : public Archive {
public:
    SevenZipArchive(std::vector<std::uint8_t> bytes, std::uint64_t limit)
        // Unpacking takes the block, for some programs' code its parts again, and a little more.
        : bytes_(std::move(bytes)), limit_(limit), memory_(2 * limit + (16u << 20)),
          stream_(bytes_) {
        static const bool tables = (CrcGenerateTable(), true);
        static_cast<void>(tables);
        SzArEx_Init(&archive_);
        problem_ = problemOf(SzArEx_Open(&archive_, stream_.get(), memory_.get(), memory_.get()));
    }
    ~SevenZipArchive() override {
        dropBlock();
        SzArEx_Free(&archive_, memory_.get());
    }

    std::string_view extension() const override { return "7z"; }
    unsigned count() const override { return archive_.NumFiles; }

    std::optional<std::string> name(unsigned index) override {
        if (index >= count() || !archive_.FileNameOffsets || SzArEx_IsDir(&archive_, index))
            return std::nullopt;
        std::vector<UInt16> text(SzArEx_GetFileNameUtf16(&archive_, index, nullptr));
        SzArEx_GetFileNameUtf16(&archive_, index, text.data());
        if (!text.empty()) text.pop_back(); // the terminator
        if (text.empty()) return std::nullopt;
        return utf8(text);
    }

    std::optional<std::vector<std::uint8_t>> extract(unsigned index) override {
        const auto bytes = unpack(index);
        if (!bytes) return std::nullopt;
        return std::vector<std::uint8_t>(bytes->begin(), bytes->end());
    }

    std::vector<std::uint8_t> header(unsigned index) override {
        const auto bytes = unpack(index);
        if (!bytes) return {};
        const auto start =
            bytes->first(std::min<std::size_t>(bytes->size(), systems::kHeaderBytes));
        return {start.begin(), start.end()};
    }

private:
    static constexpr UInt32 kNoBlock = std::numeric_limits<UInt32>::max();

    static Problem problemOf(SRes result) {
        switch (result) {
        case SZ_OK: return Problem::None;
        case SZ_ERROR_UNSUPPORTED: return Problem::Unsupported;
        case SZ_ERROR_MEM: return Problem::TooBig;
        default: return Problem::Damaged;
        }
    }

    void dropBlock() {
        ISzAlloc_Free(memory_.get(), block_);
        block_ = nullptr;
        blockSize_ = 0;
        blockIndex_ = kNoBlock;
    }

    // A file's bytes, in the block it was packed in. The last block stays unpacked, so that a
    // solid archive's files don't each unpack it again; so does the news that one can't be.
    std::optional<std::span<const std::uint8_t>> unpack(unsigned index) {
        problem_ = Problem::Damaged;
        if (index >= count()) return std::nullopt;
        const UInt32 folder = archive_.FileToFolder[index];
        if (folder == kNoBlock || SzArEx_GetFileSize(&archive_, index) == 0) {
            problem_ = Problem::None;
            return std::span<const std::uint8_t>{};
        }
        if (folder == badBlock_) {
            problem_ = badBlockProblem_;
            return std::nullopt;
        }
        std::size_t offset = 0;
        std::size_t size = 0;
        problem_ = SzAr_GetFolderUnpackSize(&archive_.db, folder) > limit_
                       ? Problem::TooBig
                       : problemOf(SzArEx_Extract(&archive_, stream_.get(), index, &blockIndex_,
                                                  &block_, &blockSize_, &offset, &size,
                                                  memory_.get(), memory_.get()));
        if (problem_ != Problem::None) {
            dropBlock();
            badBlock_ = folder;
            badBlockProblem_ = problem_;
            return std::nullopt;
        }
        return std::span<const std::uint8_t>(block_ + offset, size);
    }

    std::vector<std::uint8_t> bytes_;
    std::uint64_t limit_;
    SdkMemory memory_;
    SdkStream stream_;
    CSzArEx archive_{};
    Byte* block_ = nullptr;
    std::size_t blockSize_ = 0;
    UInt32 blockIndex_ = kNoBlock;
    UInt32 badBlock_ = kNoBlock;
    Problem badBlockProblem_ = Problem::None;
};

} // namespace

bool isArchive(std::string_view extension) { return extension == "zip" || extension == "7z"; }

std::unique_ptr<Archive> Archive::open(std::vector<std::uint8_t> bytes, std::string_view extension,
                                       Problem& problem, std::uint64_t unpackLimit) {
    if (extension == "7z") {
        auto archive = std::make_unique<SevenZipArchive>(std::move(bytes), unpackLimit);
        problem = archive->problem();
        if (problem != Problem::None) return nullptr;
        return archive;
    }
    auto archive = std::make_unique<ZipArchive>(std::move(bytes), unpackLimit);
    problem = archive->ok() ? Problem::None : Problem::Damaged;
    if (!archive->ok()) return nullptr;
    return archive;
}

} // namespace retroz::emu
