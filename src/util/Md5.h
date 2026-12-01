// MD5 (RFC 1321), for checking BIOS files against known-good dumps. Not for security.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace retroz {

// The lowercase hex digest of `data`.
std::string md5Hex(std::span<const std::uint8_t> data);
// The digest of a file, or nullopt if it can't be read.
std::optional<std::string> md5File(const std::filesystem::path& path);

} // namespace retroz
