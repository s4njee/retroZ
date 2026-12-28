// Archives of games held in memory: .zip (miniz) and .7z (LZMA SDK).
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::emu {

// Whether `extension` (lowercase, without the dot) is one of an archive that retroZ opens.
bool isArchive(std::string_view extension);

class Archive {
public:
    // Why something couldn't be read.
    enum class Problem {
        None,
        Damaged,     // or not an archive at all
        Unsupported, // a password, or a compression that retroZ doesn't have
        TooBig,      // it unpacks to more than the limit
    };

    // The biggest file that is unpacked, to memory. A .7z packs files together in blocks that only
    // unpack whole, so there it is the biggest block. The biggest cartridges are 512 MB.
    static constexpr std::uint64_t kUnpackLimit = std::uint64_t{1} << 30;

    // Opens an archive's bytes. Null if they can't be read, and `problem` says why.
    static std::unique_ptr<Archive> open(std::vector<std::uint8_t> bytes,
                                         std::string_view extension, Problem& problem,
                                         std::uint64_t unpackLimit = kUnpackLimit);

    virtual ~Archive() = default;
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;

    virtual std::string_view extension() const = 0; // "zip" or "7z"
    virtual unsigned count() const = 0;
    // A file's path in the archive (UTF-8), or nullopt for a folder or an entry without a name.
    virtual std::optional<std::string> name(unsigned index) = 0;
    // False for a file that is known to be unreadable without trying.
    virtual bool supported(unsigned) { return true; }
    virtual std::optional<std::vector<std::uint8_t>> extract(unsigned index) = 0;
    // A file's first systems::kHeaderBytes, or fewer if it is shorter. Empty if it can't be read.
    virtual std::vector<std::uint8_t> header(unsigned index) = 0;

    // Why the last extract() or header() failed; None if it didn't.
    Problem problem() const { return problem_; }

protected:
    Archive() = default;
    Problem problem_ = Problem::None;
};

} // namespace retroz::emu
