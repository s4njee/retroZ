#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace retroz {

// 64-bit FNV-1a. Used for framebuffer hashes in headless tests; not cryptographic.
class Fnv1a64 {
public:
    void update(const void* data, std::size_t size) {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        for (std::size_t i = 0; i < size; ++i) {
            hash_ ^= bytes[i];
            hash_ *= 0x100000001b3ULL;
        }
    }
    template <typename T>
    void updateValue(const T& value) {
        update(&value, sizeof(value));
    }
    std::uint64_t value() const { return hash_; }
    std::string hex() const { return std::format("{:016x}", hash_); }

private:
    std::uint64_t hash_ = 0xcbf29ce484222325ULL;
};

} // namespace retroz
