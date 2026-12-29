#include "video/HwRenderer.h"

#include "platform/Platform.h"
#include "util/Log.h"
#include "video/GlProgram.h"

#include <glad/gl.h>

#include <SDL3/SDL_error.h>

#include <algorithm>
#include <string_view>

namespace retroz::video {
namespace {

bool macOS() { return platform::currentOs() == platform::Os::MacOS; }

// Puts back the GL bindings `allocate` touches, so a resize in the middle of the core's frame
// doesn't disturb state the core has cached.
class SavedBindings {
public:
    SavedBindings() {
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active_);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_);
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer_);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_);
    }
    ~SavedBindings() {
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_));
        glActiveTexture(static_cast<GLenum>(active_));
        glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(renderbuffer_));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_));
    }
    SavedBindings(const SavedBindings&) = delete;
    SavedBindings& operator=(const SavedBindings&) = delete;

private:
    GLint active_ = 0, texture_ = 0, renderbuffer_ = 0, draw_ = 0, read_ = 0;
};

void setNearest() {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

constexpr char kRotateVertex[] = R"(
void main() {
    vec2 p = vec2(gl_VertexID & 1, (gl_VertexID >> 1) & 1);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Copies the core's frame turned counter-clockwise, as video::rotateFrame does. `src` counts from
// the frame's top row, which is the texture's last when the core's origin is at the bottom left.
constexpr char kRotateFragment[] = R"(
uniform sampler2D uTexture;
uniform ivec2 uSize;
uniform int uQuarterTurns;
uniform bool uBottomLeft;
out vec4 fragColor;
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    ivec2 last = uSize - 1;
    ivec2 src = at;
    if (uQuarterTurns == 1) src = ivec2(last.x - at.y, at.x);
    if (uQuarterTurns == 2) src = last - at;
    if (uQuarterTurns == 3) src = ivec2(at.y, last.y - at.x);
    if (uBottomLeft) src.y = last.y - src.y;
    fragColor = texelFetch(uTexture, src, 0);
}
)";

// The attributes retroZ's own context was made with (see App), for contexts made later.
void frontendAttributes() {
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, macOS() ? 4 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, macOS() ? 1 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, macOS() ? SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG : 0);
}

} // namespace

HwRenderer::HwRenderer(SDL_Window* window, SDL_GLContext frontend)
    : window_(window), frontend_(frontend) {}

HwRenderer::~HwRenderer() { destroy(); }

bool HwRenderer::supports(retro_hw_context_type type, unsigned major, unsigned minor) const {
    if (!window_ || !frontend_) return false;
    const unsigned version = major * 10 + minor;
    if (type == RETRO_HW_CONTEXT_OPENGL_CORE) return version <= (macOS() ? 41u : 46u);
    // A compatibility profile can't share with macOS's core profile context.
    if (type == RETRO_HW_CONTEXT_OPENGL) return !macOS() && version <= 46u;
    if (type == RETRO_HW_CONTEXT_VULKAN) return VulkanCore::available();
    return false;
}

bool HwRenderer::setNegotiation(const retro_hw_render_context_negotiation_interface* interface) {
    negotiation_ = interface;
    return true;
}

const retro_hw_render_interface* HwRenderer::renderInterface() const {
    return vulkan_ ? vulkan_->renderInterface() : nullptr;
}

bool HwRenderer::create(const retro_hw_render_callback& request, unsigned maxWidth,
                        unsigned maxHeight) {
    destroy();
    if (!glGenFramebuffers || !glBlitFramebuffer) {
        log::error("This OpenGL has no framebuffer objects, which hardware-rendered cores need");
        return false;
    }
    request_ = request;
    if (request.context_type == RETRO_HW_CONTEXT_VULKAN) {
        std::string error;
        vulkan_ = VulkanCore::create(negotiation_, error);
        if (!vulkan_) {
            log::error("Could not make the core's Vulkan device: {}", error);
            return false;
        }
        log::debug("Core Vulkan device: {}", vulkan_->deviceName());
        return true;
    }
    const bool coreProfile = request.context_type == RETRO_HW_CONTEXT_OPENGL_CORE;
    unsigned major = request.version_major;
    unsigned minor = request.version_minor;
    if (coreProfile && major * 10 + minor < 32) major = 3, minor = 2; // the first core profile
    if (macOS() && coreProfile) major = 4, minor = 1;                 // all macOS offers
    if (!coreProfile && major == 0) major = 2, minor = 1;

    SDL_GL_MakeCurrent(window_, frontend_);
    if (platform::currentOs() == platform::Os::Windows) {
        // On AMD's Windows driver, waiting on a shared context's fence can stall VSync swaps.
        const auto* name = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
        const std::string_view vendor = name ? name : "";
        finishBeforeContextSwitch_ =
            vendor.starts_with("ATI ") || vendor.starts_with("Advanced Micro Devices");
    }
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, coreProfile
                                                         ? SDL_GL_CONTEXT_PROFILE_CORE
                                                         : SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, static_cast<int>(major));
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, static_cast<int>(minor));
    unsigned flags =
        macOS() && coreProfile ? static_cast<unsigned>(SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG) : 0;
    if (request.debug_context) flags |= static_cast<unsigned>(SDL_GL_CONTEXT_DEBUG_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, static_cast<int>(flags));
    core_ = SDL_GL_CreateContext(window_); // also makes it current
    frontendAttributes();
    if (!core_) {
        log::error("Could not make the core's OpenGL {}.{} {} context: {}", major, minor,
                   coreProfile ? "core" : "compatibility", SDL_GetError());
        SDL_GL_MakeCurrent(window_, frontend_);
        return false;
    }

    glGenFramebuffers(1, &coreFbo_);
    allocate(std::max(maxWidth, 1u), std::max(maxHeight, 1u));
    glBindFramebuffer(GL_FRAMEBUFFER, coreFbo_);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    SDL_GL_MakeCurrent(window_, frontend_);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        log::error("The core's framebuffer is incomplete (0x{:x})", status);
        destroy();
        return false;
    }
    log::debug("Core GL context {}.{} ({}), framebuffer {}x{}{}{}", major, minor,
               coreProfile ? "core" : "compatibility", allocWidth_, allocHeight_,
               request.depth ? ", depth" : "", request.stencil ? ", stencil" : "");
    return true;
}

void HwRenderer::allocate(unsigned width, unsigned height) {
    // With the core's context current.
    if (static_cast<int>(width) <= allocWidth_ && static_cast<int>(height) <= allocHeight_ &&
        color_ != 0) {
        return;
    }
    const SavedBindings saved;
    allocWidth_ = std::max(allocWidth_, static_cast<int>(width));
    allocHeight_ = std::max(allocHeight_, static_cast<int>(height));
    if (color_ == 0) glGenTextures(1, &color_);
    glBindTexture(GL_TEXTURE_2D, color_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, allocWidth_, allocHeight_, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    setNearest();
    glBindFramebuffer(GL_FRAMEBUFFER, coreFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    if (request_.depth || request_.stencil) {
        if (depthStencil_ == 0) glGenRenderbuffers(1, &depthStencil_);
        glBindRenderbuffer(GL_RENDERBUFFER, depthStencil_);
        glRenderbufferStorage(GL_RENDERBUFFER,
                              request_.stencil ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24,
                              allocWidth_, allocHeight_);
        glFramebufferRenderbuffer(
            GL_FRAMEBUFFER, request_.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
            GL_RENDERBUFFER, depthStencil_);
    }
}

void HwRenderer::resize(unsigned maxWidth, unsigned maxHeight) {
    if (!core_) return;
    allocate(maxWidth, maxHeight);
}

void HwRenderer::destroy() {
    vulkan_.reset();
    if (core_) {
        SDL_GL_MakeCurrent(window_, core_);
        if (coreFbo_) glDeleteFramebuffers(1, &coreFbo_);
        if (depthStencil_) glDeleteRenderbuffers(1, &depthStencil_);
        SDL_GL_MakeCurrent(window_, frontend_);
        SDL_GL_DestroyContext(core_);
        core_ = nullptr;
    }
    if (color_) glDeleteTextures(1, &color_);
    if (readFbo_) glDeleteFramebuffers(1, &readFbo_);
    if (drawFbo_) glDeleteFramebuffers(1, &drawFbo_);
    if (resolved_.id) glDeleteTextures(1, &resolved_.id);
    if (rotateProgram_) glDeleteProgram(rotateProgram_);
    if (rotateVao_) glDeleteVertexArrays(1, &rotateVao_);
    rotateProgram_ = rotateVao_ = 0;
    coreFbo_ = depthStencil_ = color_ = readFbo_ = drawFbo_ = 0;
    allocWidth_ = allocHeight_ = 0;
    resolved_ = TextureView{};
    frameWidth_ = frameHeight_ = 0;
    quarterTurns_ = 0;
    dirty_ = false;
    finishBeforeContextSwitch_ = false;
}

void HwRenderer::makeCoreCurrent() {
    if (core_) SDL_GL_MakeCurrent(window_, core_);
}

void HwRenderer::makeFrontendCurrent() {
    if (!core_) return;
    // Everything the core queued must land before retroZ reads the shared texture.
    GLsync sync = !finishBeforeContextSwitch_ && glFenceSync
                      ? glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)
                      : nullptr;
    if (sync)
        glFlush();
    else
        glFinish();
    SDL_GL_MakeCurrent(window_, frontend_);
    if (sync) {
        glWaitSync(sync, 0, GL_TIMEOUT_IGNORED);
        glDeleteSync(sync);
    }
}

retro_proc_address_t HwRenderer::procAddress(const char* symbol) const {
    return reinterpret_cast<retro_proc_address_t>(SDL_GL_GetProcAddress(symbol));
}

void HwRenderer::frameReady(unsigned width, unsigned height, unsigned quarterTurns) {
    if (vulkan_) {
        vulkan_->frameReady(width, height);
        frameWidth_ = width;
        frameHeight_ = height;
    } else {
        frameWidth_ = std::min(width, static_cast<unsigned>(allocWidth_));
        frameHeight_ = std::min(height, static_cast<unsigned>(allocHeight_));
    }
    quarterTurns_ = quarterTurns & 3u;
    dirty_ = true;
}

// Draws the core's frame, `width` x `height` before turning, into the bound draw framebuffer.
bool HwRenderer::drawRotated(int width, int height) {
    if (!rotateProgram_) {
        rotateProgram_ = buildProgram("Rotation", kRotateVertex, kRotateFragment);
        if (!rotateProgram_) return false;
    }
    if (!rotateVao_) glGenVertexArrays(1, &rotateVao_);
    const bool swap = (quarterTurns_ & 1u) != 0;
    glViewport(0, 0, swap ? height : width, swap ? width : height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color_);
    glUseProgram(rotateProgram_);
    glUniform1i(glGetUniformLocation(rotateProgram_, "uTexture"), 0);
    glUniform2i(glGetUniformLocation(rotateProgram_, "uSize"), width, height);
    glUniform1i(glGetUniformLocation(rotateProgram_, "uQuarterTurns"),
                static_cast<GLint>(quarterTurns_));
    glUniform1i(glGetUniformLocation(rotateProgram_, "uBottomLeft"), bottomLeft() ? 1 : 0);
    glBindVertexArray(rotateVao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    return true;
}

// Copies a Vulkan core's picture into `color_`, where drawRotated() can sample it.
void HwRenderer::copyToColor(const VulkanCore::Picture& picture) {
    const int width = static_cast<int>(picture.width);
    const int height = static_cast<int>(picture.height);
    if (!color_) glGenTextures(1, &color_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color_);
    if (width > allocWidth_ || height > allocHeight_) {
        allocWidth_ = std::max(allocWidth_, width);
        allocHeight_ = std::max(allocHeight_, height);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, allocWidth_, allocHeight_, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        setNearest();
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo_);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE,
                           picture.texture, 0);
    // Not glCopyTexSubImage2D: macOS's driver crashes in it with a shared surface.
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo_);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

bool HwRenderer::resolve() {
    // With retroZ's context current.
    if (!dirty_) return resolved_.valid();
    dirty_ = false;
    const VulkanCore::Picture picture = vulkan_ ? vulkan_->picture() : VulkanCore::Picture{};
    if (vulkan_) {
        frameWidth_ = picture.width;
        frameHeight_ = picture.height;
    }
    if ((!color_ && !picture.texture) || frameWidth_ == 0 || frameHeight_ == 0) return false;
    const int w = static_cast<int>(frameWidth_);
    const int h = static_cast<int>(frameHeight_);
    if (!resolved_.id) glGenTextures(1, &resolved_.id);
    const bool swap = (quarterTurns_ & 1u) != 0;
    const int outWidth = swap ? h : w;
    const int outHeight = swap ? w : h;
    if (outWidth > resolved_.allocationWidth || outHeight > resolved_.allocationHeight) {
        resolved_.allocationWidth =
            std::max({resolved_.allocationWidth, outWidth, swap ? allocHeight_ : allocWidth_});
        resolved_.allocationHeight =
            std::max({resolved_.allocationHeight, outHeight, swap ? allocWidth_ : allocHeight_});
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, resolved_.id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, resolved_.allocationWidth,
                     resolved_.allocationHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        setNearest();
    }
    if (!readFbo_) glGenFramebuffers(1, &readFbo_);
    if (!drawFbo_) glGenFramebuffers(1, &drawFbo_);
    if (picture.texture && quarterTurns_ != 0) copyToColor(picture);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo_);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           picture.texture ? GL_TEXTURE_RECTANGLE : GL_TEXTURE_2D,
                           picture.texture ? picture.texture : color_, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo_);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolved_.id,
                           0);
    glDisable(GL_SCISSOR_TEST);
    // retroZ's textures hold the top row first; a bottom-left origin frame is flipped.
    bool drawn = true;
    if (quarterTurns_ != 0) {
        drawn = drawRotated(w, h);
    } else if (bottomLeft()) {
        glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    } else {
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!drawn) return false;
    resolved_.width = outWidth;
    resolved_.height = outHeight;
    resolved_.revision = ++revision_;
    return true;
}

TextureView HwRenderer::texture() {
    resolve();
    return resolved_;
}

bool HwRenderer::read(Frame& out) {
    if (!resolve()) return false;
    out.width = static_cast<unsigned>(resolved_.width);
    out.height = static_cast<unsigned>(resolved_.height);
    out.pixels.resize(std::size_t{out.width} * out.height);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, drawFbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, resolved_.width, resolved_.height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                 out.pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (auto& p : out.pixels) p |= 0xFF000000u;
    return true;
}

} // namespace retroz::video
