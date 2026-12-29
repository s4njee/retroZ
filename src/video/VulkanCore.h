// The Vulkan side of hardware-rendering cores (RETRO_HW_CONTEXT_VULKAN).
//
// retroZ itself draws with OpenGL. The core gets a Vulkan instance and device made the way it
// asks (libretro's negotiation interface: version 2, which Dolphin uses, or 1, which Cemu does),
// and each frame it presents stays on the GPU where the platform's OpenGL interop allows, and is
// copied through memory otherwise.
// See docs/hw-render.md.
#pragma once

#include <libretro.h>

#include <memory>
#include <string>

namespace retroz::video {

class VulkanCore {
public:
    // Whether this system has a Vulkan that retroZ can show the frames of. The first call loads it
    // and makes a device to find out, since a core such as Dolphin can't be loaded again after its
    // graphics failed to start.
    static bool available();

    // `negotiation` is what the core gave with SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE.
    // Returns null and says why in `error` if no device could be made.
    static std::unique_ptr<VulkanCore>
    create(const retro_hw_render_context_negotiation_interface* negotiation, std::string& error);
    ~VulkanCore();
    VulkanCore(const VulkanCore&) = delete;
    VulkanCore& operator=(const VulkanCore&) = delete;

    // For GET_HW_RENDER_INTERFACE.
    const retro_hw_render_interface* renderInterface() const;
    const std::string& deviceName() const;

    // The core presented the image it set last. May be called from the core's own thread.
    void frameReady(unsigned width, unsigned height);

    // The newest frame, in retroZ's OpenGL context: a GL_TEXTURE_RECTANGLE texture that holds the
    // top row first. It stays the same until the next call.
    struct Picture {
        unsigned texture = 0;
        unsigned width = 0, height = 0;
    };
    Picture picture();

private:
    struct Impl;
    enum class Sharing { None, Interop, Default };
    static Sharing sharing();
    explicit VulkanCore(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace retroz::video
