#pragma once

#include <cstdint>

namespace retroz::video {

// The active picture can be smaller than a reused texture's allocation.
struct TextureView {
    unsigned id = 0;
    int width = 0;
    int height = 0;
    int allocationWidth = 0;
    int allocationHeight = 0;
    std::uint64_t revision = 0;

    bool valid() const { return id != 0 && width > 0 && height > 0; }
    bool operator==(const TextureView&) const = default;
};

} // namespace retroz::video
