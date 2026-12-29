#pragma once

#include "video/Filters.h"
#include "video/Frame.h"

#include <cstdint>
#include <memory>
#include <string>

struct SDL_Renderer;

namespace retroz::video {

struct VulkanShaderContext;

// Offscreen passes on the device used by the window's Vulkan renderer. The CPU frames also
// serve snapshots, the classic backdrop, and the portable presentation path.
class VulkanPost {
public:
    explicit VulkanPost(SDL_Renderer* renderer);
    ~VulkanPost();
    VulkanPost(const VulkanPost&) = delete;
    VulkanPost& operator=(const VulkanPost&) = delete;

    bool ok() const;
    const VulkanShaderContext* shaderContext() const;
    Frame shader(const Frame& frame, unsigned width, unsigned height,
                 const VulkanShaderContext& context);
    Frame filter(const Frame& frame, const FilterOptions& options, std::uint64_t phase);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace retroz::video
