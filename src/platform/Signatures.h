#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace retroz::platform {

// Platform crypto libraries provide both operations. A runtime error returns an empty digest.
std::string sha256Hex(std::span<const std::uint8_t> bytes);
bool verifyRsaSha256(std::span<const std::uint8_t> bytes, std::span<const std::uint8_t> signature,
                     std::span<const std::uint8_t> publicKeyDer);

} // namespace retroz::platform
