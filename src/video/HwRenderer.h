// Hardware-rendering cores (RETRO_ENVIRONMENT_SET_HW_RENDER): OpenGL ones here, and Vulkan ones
// through VulkanCore, whose pictures join the same path from resolve() on.
//
// The core gets its own GL context, shared with retroZ's, so the two never see each other's GL
// state: cores such as GLideN64 cache state between frames, and retroZ's filters and GUI
// change plenty of it. The core draws into a framebuffer made in its context; the framebuffer's
// color texture is shared, and retroZ blits each finished frame into a texture of its own, the
// right way up and turned as the core asked (SET_ROTATION), for the filters, the GUI backdrop,
// snapshots and savestate pictures.
#pragma once

#include "emu/HwRender.h"
#include "video/TextureView.h"
#include "video/VulkanCore.h"

#include <SDL3/SDL_video.h>

#include <memory>

namespace retroz::video {

class HwRenderer final : public emu::HwRenderHost {
public:
    // `window` and `frontend` are retroZ's window and GL context, current on this thread.
    HwRenderer(SDL_Window* window, SDL_GLContext frontend);
    ~HwRenderer() override;
    HwRenderer(const HwRenderer&) = delete;
    HwRenderer& operator=(const HwRenderer&) = delete;

    bool supports(retro_hw_context_type type, unsigned major, unsigned minor) const override;
    bool setNegotiation(const retro_hw_render_context_negotiation_interface* interface) override;
    const retro_hw_render_interface* renderInterface() const override;
    bool create(const retro_hw_render_callback& request, unsigned maxWidth,
                unsigned maxHeight) override;
    void destroy() override;
    void resize(unsigned maxWidth, unsigned maxHeight) override;
    void makeCoreCurrent() override;
    void makeFrontendCurrent() override;
    std::uintptr_t framebuffer() const override { return coreFbo_; }
    retro_proc_address_t procAddress(const char* symbol) const override;
    void frameReady(unsigned width, unsigned height, unsigned quarterTurns) override;
    bool read(Frame& out) override;

    // The last frame, upright, top row first, in a texture of retroZ's context (empty before one).
    TextureView texture();

private:
    void allocate(unsigned width, unsigned height);
    bool resolve();
    bool drawRotated(int width, int height);
    // Vulkan's images start at the top whatever the core says (Dolphin asks for a bottom-left
    // origin with every renderer).
    bool bottomLeft() const { return !vulkan_ && request_.bottom_left_origin; }
    void copyToColor(const VulkanCore::Picture& picture);

    SDL_Window* window_;
    SDL_GLContext frontend_;
    SDL_GLContext core_ = nullptr;
    bool finishBeforeContextSwitch_ = false;
    retro_hw_render_callback request_{};
    // A Vulkan core has this in place of a GL context and framebuffer.
    std::unique_ptr<VulkanCore> vulkan_;
    const retro_hw_render_context_negotiation_interface* negotiation_ = nullptr; // the core's

    // In the core's context: the framebuffer it draws into.
    unsigned coreFbo_ = 0;
    unsigned depthStencil_ = 0;
    // Shared between the contexts: the framebuffer's color texture.
    unsigned color_ = 0;
    int allocWidth_ = 0, allocHeight_ = 0;

    // In retroZ's context: framebuffers to blit from the shared texture into `resolved_`.
    unsigned readFbo_ = 0;
    unsigned drawFbo_ = 0;
    TextureView resolved_{};
    unsigned frameWidth_ = 0, frameHeight_ = 0;
    unsigned quarterTurns_ = 0;
    // For turned frames, which a blit can't make; built when the first one arrives.
    unsigned rotateProgram_ = 0;
    unsigned rotateVao_ = 0;
    bool dirty_ = false;
    std::uint64_t revision_ = 0;
};

} // namespace retroz::video
