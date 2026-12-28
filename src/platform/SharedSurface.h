// A picture in GPU memory that both Vulkan and OpenGL can use without copying it through the CPU,
// for cores that draw with Vulkan (video/VulkanCore). Only macOS has one so far: an IOSurface.
#pragma once

#include <filesystem>
#include <memory>
#include <vector>

namespace retroz::platform {

class SharedSurface {
public:
    // Null where the system has no such surfaces, or this one couldn't be made.
    static std::unique_ptr<SharedSurface> create(unsigned width, unsigned height);
    // Whether create() can work on this system at all.
    static bool available();

    ~SharedSurface();
    SharedSurface(const SharedSurface&) = delete;
    SharedSurface& operator=(const SharedSurface&) = delete;

    // The IOSurfaceRef, for Vulkan to draw into (32-bit BGRA).
    void* handle() const { return handle_; }
    unsigned width() const { return width_; }
    unsigned height() const { return height_; }

    // Makes the texture bound to GL_TEXTURE_RECTANGLE in the current OpenGL context show it.
    bool attachToTexture() const;

private:
    SharedSurface(void* handle, unsigned width, unsigned height)
        : handle_(handle), width_(width), height_(height) {}

    void* handle_;
    unsigned width_, height_;
};

// Returns once everything already sent to this Metal command queue has its place in line on the
// GPU, so that OpenGL work sent afterwards sees its results. Doesn't wait for it to be done.
void waitUntilScheduled(void* metalCommandQueue);

// Where the system's Vulkan may be, best first: MoltenVK on macOS.
std::vector<std::filesystem::path> vulkanLibraries();

} // namespace retroz::platform
