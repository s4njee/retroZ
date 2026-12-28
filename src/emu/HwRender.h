// What a session needs from the application to run a hardware-rendered (OpenGL or Vulkan) core
// (RETRO_ENVIRONMENT_SET_HW_RENDER). The application owns the window and GL contexts; see
// video/HwRenderer for the implementation and docs/hw-render.md for the design.
#pragma once

#include "video/Frame.h"

#include <libretro.h>

#include <cstdint>

namespace retroz::emu {

class HwRenderHost {
public:
    virtual ~HwRenderHost() = default;

    // Whether a context of this type and version can be made (asked during SET_HW_RENDER).
    virtual bool supports(retro_hw_context_type type, unsigned major, unsigned minor) const = 0;
    // What SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE gave, for the next create(). Vulkan only;
    // returns false if it can't be used.
    virtual bool
    setNegotiation(const retro_hw_render_context_negotiation_interface* /*interface*/) {
        return false;
    }
    // GET_HW_RENDER_INTERFACE, once the context exists; null for OpenGL.
    virtual const retro_hw_render_interface* renderInterface() const { return nullptr; }
    // Makes the core's context and framebuffer, for frames up to maxWidth x maxHeight.
    // Returns false (and logs why) if that isn't possible.
    virtual bool create(const retro_hw_render_callback& request, unsigned maxWidth,
                        unsigned maxHeight) = 0;
    virtual void destroy() = 0;
    // The core's geometry grew (SET_SYSTEM_AV_INFO / SET_GEOMETRY).
    virtual void resize(unsigned maxWidth, unsigned maxHeight) = 0;

    // Around every call into the core while it has a context.
    virtual void makeCoreCurrent() = 0;
    virtual void makeFrontendCurrent() = 0;

    // retro_hw_render_callback::get_current_framebuffer / get_proc_address.
    virtual std::uintptr_t framebuffer() const = 0;
    virtual retro_proc_address_t procAddress(const char* symbol) const = 0;

    // The core presented a width x height frame (video_refresh with
    // RETRO_HW_FRAME_BUFFER_VALID), to be turned counter-clockwise by `quarterTurns` (0-3).
    virtual void frameReady(unsigned width, unsigned height, unsigned quarterTurns) = 0;
    // The last frame, turned upright, top row first. Returns false if there is none.
    virtual bool read(video::Frame& out) = 0;
};

} // namespace retroz::emu
