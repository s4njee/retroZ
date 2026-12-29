#include "video/ShaderPreset.h"

#include "platform/Platform.h"
#include "util/File.h"
#include "util/Hash.h"

#include <SDL3/SDL_loadso.h>
#include <SDL3/SDL_video.h>
#include <glad/gl.h>

#define LIBRA_RUNTIME_OPENGL
#include "video/VulkanPost.h"
#include "video/VulkanShaderContext.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <mutex>
#include <string_view>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::video {
namespace {

// The librashader 0.12 GL3 backend uses glTexStorage2D even without DSA. macOS 4.1
// has no ARB_texture_storage. Its calls only allocate 2D images, so mutable levels
// with the same dimensions and formats are sufficient on pre-4.2 contexts.
void GLAD_API_PTR allocateLevels(GLenum target, GLsizei levels, GLenum internalFormat, GLsizei w,
                                 GLsizei h) {
    GLenum format = GL_RGBA;
    switch (internalFormat) {
    case GL_R8I:
    case GL_R8UI:
    case GL_R16I:
    case GL_R16UI:
    case GL_R32I:
    case GL_R32UI: format = GL_RED_INTEGER; break;
    case GL_RG8I:
    case GL_RG8UI:
    case GL_RG16I:
    case GL_RG16UI:
    case GL_RG32I:
    case GL_RG32UI: format = GL_RG_INTEGER; break;
    case GL_RGBA8I:
    case GL_RGBA8UI:
    case GL_RGBA16I:
    case GL_RGBA16UI:
    case GL_RGBA32I:
    case GL_RGBA32UI:
    case GL_RGB10_A2UI: format = GL_RGBA_INTEGER; break;
    default: break;
    }
    GLint unpack = 0;
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (int i = 0; i < levels; ++i) {
        glTexImage2D(target, i, static_cast<GLint>(internalFormat), w, h, 0, format,
                     GL_UNSIGNED_BYTE, nullptr);
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
    }
    glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, levels - 1);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(unpack));
}

// The GL3 runtime uses mipmapped samplers even when the preset doesn't request
// mipmap_input. Frontend textures are mutable and only have level 0 defined. Cap
// that texture at level 0, then let librashader opt into the other levels here.
thread_local GLuint currentSource = 0;

void GLAD_API_PTR generateMipmaps(GLenum target) {
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    if (static_cast<GLuint>(bound) == currentSource && currentSource && target == GL_TEXTURE_2D)
        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, 1000);
    glGenerateMipmap(target);
}

const void* GLAD_API_PTR loadGl(const char* name) {
    const std::string_view proc(name);
    if (proc == "glGenerateMipmap") return reinterpret_cast<const void*>(generateMipmaps);
    if (proc == "glTexStorage2D") {
        GLint major = 0, minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        if (major * 10 + minor < 42) return reinterpret_cast<const void*>(allocateLevels);
    }
    return reinterpret_cast<const void*>(SDL_GL_GetProcAddress(name));
}

// The generated upstream header uses the C calling convention for the loader typedef.
// The Rust callback actually uses extern "system" (stdcall on 32-bit Windows).
using GlLoader = decltype(&loadGl);
using CreateChain = libra_error_t (*)(libra_shader_preset_t*, GlLoader,
                                      const filter_chain_gl_opt_t*, libra_gl_filter_chain_t*);

std::vector<fs::path> libraryPaths(const fs::path& dataDir) {
    using platform::Os;
    constexpr auto os = platform::currentOs();
    const auto name = os == Os::Windows ? "librashader.dll"
                      : os == Os::MacOS ? "librashader.dylib"
                                        : "librashader.so";
    std::vector<fs::path> paths;
    if (!dataDir.empty()) paths.push_back(dataDir / "shaders" / name);
    if (const auto base = platform::executableDir(); !base.empty()) {
        paths.push_back(base / name);
        if constexpr (os == Os::MacOS) paths.push_back(base.parent_path() / "Frameworks" / name);
        if constexpr (os == Os::Linux)
            paths.push_back(base.parent_path() / "lib" / "retroz" / name);
    }
    if constexpr (os != Os::Windows) paths.emplace_back(name); // system library search path
    return paths;
}

void allocateTexture(unsigned& texture, int w, int h) {
    if (!texture) glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void normalizeDrawState() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // Presenter uses unit 0, and the built-in filter pipeline uses 0–2.
    for (GLuint unit = 0; unit < 3; ++unit) glBindSampler(unit, 0);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

} // namespace

struct ShaderPreset::Runtime {
    explicit Runtime(const fs::path& dir, bool useVulkan) : dataDir(dir), vulkan(useVulkan) {}
    ~Runtime() { clear(); }
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    bool open() {
        if (library) return true;
        // librashader's Rayon workers can outlive every filter chain. Retain one loader
        // reference per runtime so those threads can still execute until process exit.
        static std::mutex modulesMutex;
        static std::map<fs::path, SDL_SharedObject*> modules;
        const std::lock_guard lock(modulesMutex);
        for (const auto& path : libraryPaths(dataDir)) {
            if (const auto loaded = modules.find(path); loaded != modules.end()) {
                library = loaded->second;
                if (bindFunctions()) return true;
                library = nullptr; // retained for the runtime that loaded it
                continue;
            }
            library = SDL_LoadObject(platform::pathToUtf8(path).c_str());
            if (!library) continue;
            if (bindFunctions()) {
                modules.emplace(path, library);
                return true;
            }
            SDL_UnloadObject(std::exchange(library, nullptr));
        }
        return false;
    }

    template <class Fn>
    bool bind(Fn& fn, const char* name) {
        fn = reinterpret_cast<Fn>(SDL_LoadFunction(library, name));
        return fn != nullptr;
    }

    bool bindFunctions() {
        PFN_libra_instance_abi_version abi = nullptr;
        PFN_libra_instance_api_version api = nullptr;
        return bind(abi, "libra_instance_abi_version") && abi() == LIBRASHADER_CURRENT_ABI &&
               bind(api, "libra_instance_api_version") && api() >= LIBRASHADER_CURRENT_VERSION &&
               bind(createPreset, "libra_preset_create") && bind(freePreset, "libra_preset_free") &&
               bind(getPresetParam, "libra_preset_get_param") &&
               bind(getParams, "libra_preset_get_runtime_params") &&
               bind(freeParams, "libra_preset_free_runtime_params") &&
               bind(writeError, "libra_error_write") &&
               bind(freeString, "libra_error_free_string") && bind(freeError, "libra_error_free") &&
               (vulkan ? bind(createVk, "libra_vk_filter_chain_create") &&
                             bind(freeVk, "libra_vk_filter_chain_free") &&
                             bind(getVk, "libra_vk_filter_chain_get_param") &&
                             bind(setVk, "libra_vk_filter_chain_set_param") &&
                             bind(frameVk, "libra_vk_filter_chain_frame")
                       : bind(createChain, "libra_gl_filter_chain_create") &&
                             bind(freeChain, "libra_gl_filter_chain_free") &&
                             bind(getParam, "libra_gl_filter_chain_get_param") &&
                             bind(setParam, "libra_gl_filter_chain_set_param") &&
                             bind(frame, "libra_gl_filter_chain_frame"));
    }

    std::string consume(libra_error_t err) const {
        if (!err) return {};
        char* message = nullptr;
        writeError(err, &message);
        const std::string text = message && *message ? message : "Unknown librashader error";
        if (message) freeString(&message);
        freeError(&err);
        return text;
    }

    void clear() {
        if (chain) {
            consume(freeChain(&chain));
            chain = nullptr;
        }
        if (vkChain) {
            consume(freeVk(&vkChain));
            vkChain = nullptr;
        }
    }

    fs::path dataDir;
    bool vulkan;
    libra_vk_filter_chain_t vkChain = nullptr;
    PFN_libra_vk_filter_chain_create createVk = nullptr;
    PFN_libra_vk_filter_chain_free freeVk = nullptr;
    PFN_libra_vk_filter_chain_get_param getVk = nullptr;
    PFN_libra_vk_filter_chain_set_param setVk = nullptr;
    PFN_libra_vk_filter_chain_frame frameVk = nullptr;
    SDL_SharedObject* library = nullptr;
    libra_gl_filter_chain_t chain = nullptr;
    PFN_libra_preset_create createPreset = nullptr;
    PFN_libra_preset_free freePreset = nullptr;
    PFN_libra_preset_get_param getPresetParam = nullptr;
    PFN_libra_preset_get_runtime_params getParams = nullptr;
    PFN_libra_preset_free_runtime_params freeParams = nullptr;
    CreateChain createChain = nullptr;
    PFN_libra_gl_filter_chain_free freeChain = nullptr;
    PFN_libra_gl_filter_chain_get_param getParam = nullptr;
    PFN_libra_gl_filter_chain_set_param setParam = nullptr;
    PFN_libra_gl_filter_chain_frame frame = nullptr;
    PFN_libra_error_write writeError = nullptr;
    PFN_libra_error_free_string freeString = nullptr;
    PFN_libra_error_free freeError = nullptr;
};

ShaderPreset::ShaderPreset(const fs::path& dataDir, VulkanPost* post)
    : runtime_(std::make_unique<Runtime>(dataDir, post != nullptr)), post_(post) {}

ShaderPreset::~ShaderPreset() {
    if (readFbo_) glDeleteFramebuffers(1, &readFbo_);
    if (copyFbo_) glDeleteFramebuffers(1, &copyFbo_);
    if (output_.id) glDeleteTextures(1, &output_.id);
    if (cropped_) glDeleteTextures(1, &cropped_);
}

bool ShaderPreset::active() const { return runtime_->chain || runtime_->vkChain; }

void ShaderPreset::resetStream() {
    dirty_ = resetHistory_ = true;
    lastInput_ = {};
}

std::string ShaderPreset::load(const fs::path& path, const fs::path& overlay) {
    auto& r = *runtime_;
    r.clear();
    params_.clear();
    hasFrame_ = false;
    vkOutput_ = {};
    resetStream();
    if (path.empty()) return {};
    if (file::extensionLower(path) != "slangp") return "Expected a .slangp preset";
    if (post_ && !post_->shaderContext()) return "Vulkan shaders are unavailable";
    if (!r.open())
        return post_ ? "librashader 0.12 Vulkan runtime not found"
                     : "librashader 0.12 OpenGL runtime not found";

    libra_shader_preset_t preset = nullptr;
    if (auto err = r.consume(r.createPreset(platform::pathToUtf8(path).c_str(), &preset));
        !err.empty())
        return err;

    libra_preset_param_list_t list{};
    if (auto err = r.consume(r.getParams(&preset, &list)); !err.empty()) {
        r.consume(r.freePreset(&preset));
        return err;
    }
    std::vector<ShaderParameter> parameters;
    for (std::uint64_t i = 0; i < list.length; ++i) {
        const auto& p = list.parameters[i];
        if (std::isfinite(p.initial) && std::isfinite(p.minimum) && std::isfinite(p.maximum) &&
            std::isfinite(p.step) && p.maximum >= p.minimum) {
            parameters.push_back({p.name, p.description, p.initial, p.minimum, p.maximum, p.step,
                                  p.initial, p.initial});
        }
    }
    r.consume(r.freeParams(list));
    if (!overlay.empty()) {
        for (auto& p : parameters) r.consume(r.getPresetParam(&preset, p.id.c_str(), &p.loaded));
        r.consume(r.freePreset(&preset));
        if (auto err = r.consume(r.createPreset(platform::pathToUtf8(overlay).c_str(), &preset));
            !err.empty())
            return err;
    }

    // Chain creation consumes the preset, even on failure.
    std::string error;
    if (post_) {
        const filter_chain_vk_opt_t options{LIBRASHADER_CURRENT_VERSION, 1, false, false, false};
        error =
            r.consume(r.createVk(&preset, post_->shaderContext()->device, &options, &r.vkChain));
    } else {
        GLint major = 3, minor = 3;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        const filter_chain_gl_opt_t options{LIBRASHADER_CURRENT_VERSION,
                                            static_cast<std::uint16_t>(major * 100 + minor * 10),
                                            false, false, false};
        error = r.consume(r.createChain(&preset, loadGl, &options, &r.chain));
        normalizeDrawState();
    }
    if (!error.empty()) return error;

    for (auto& p : parameters) {
        if (auto err = r.consume(post_ ? r.getVk(&r.vkChain, p.id.c_str(), &p.value)
                                       : r.getParam(&r.chain, p.id.c_str(), &p.value));
            !err.empty()) {
            r.clear();
            return err;
        }
        if (overlay.empty()) p.loaded = p.value;
    }
    params_ = std::move(parameters);
    return {};
}

std::string ShaderPreset::setParameter(std::size_t index, float value) {
    if (!active() || index >= params_.size() || !std::isfinite(value)) return {};
    auto& p = params_[index];
    value = std::clamp(value, p.minimum, p.maximum);
    if (p.value == value) return {};
    auto& r = *runtime_;
    auto err = r.consume(post_ ? r.setVk(&r.vkChain, p.id.c_str(), value)
                               : r.setParam(&r.chain, p.id.c_str(), value));
    if (err.empty()) {
        p.value = value;
        dirty_ = true;
    }
    return err;
}

TextureView ShaderPreset::render(TextureView input, int width, int height, std::size_t frame,
                                 float fps, bool paused, std::string& error) {
    error.clear();
    if (!runtime_->chain || !input.valid() || width <= 0 || height <= 0) return {};
    if (!dirty_ && lastInput_ == input && lastFrame_ == frame &&
        (paused || (output_.width == width && output_.height == height)))
        return output_;

    normalizeDrawState();
    if (input.width != input.allocationWidth || input.height != input.allocationHeight) {
        // Both upload and hardware resolve reuse allocations. Slang sees the exact input
        // dimensions (including in history/LUT coordinate math), not the padded allocation.
        if (!readFbo_) glGenFramebuffers(1, &readFbo_);
        if (!copyFbo_) glGenFramebuffers(1, &copyFbo_);
        if (cropWidth_ != input.width || cropHeight_ != input.height) {
            cropWidth_ = input.width;
            cropHeight_ = input.height;
            allocateTexture(cropped_, cropWidth_, cropHeight_);
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo_);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, input.id,
                               0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copyFbo_);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, cropped_,
                               0);
        glBlitFramebuffer(0, 0, input.width, input.height, 0, 0, input.width, input.height,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    if (output_.width != width || output_.height != height) {
        allocateTexture(output_.id, width, height);
        output_.width = output_.allocationWidth = width;
        output_.height = output_.allocationHeight = height;
    }
    const auto image = [](unsigned id, int w, int h) {
        return libra_image_gl_t{id, GL_RGBA8, static_cast<unsigned>(w), static_cast<unsigned>(h)};
    };
    frame_gl_opt_t options{};
    options.version = LIBRASHADER_CURRENT_VERSION;
    // In 0.12 the GL history FBOs are allocated lazily, so clearing them before the
    // first frame tries to clear incomplete targets. A new chain has no history to clear.
    options.clear_history = resetHistory_ && hasFrame_;
    options.frame_direction = frame < lastFrame_ && !resetHistory_ ? -1 : 1;
    options.total_subframes = options.current_subframe = 1;
    options.frames_per_second = fps;
    if (fps > 0.0f && fps <= 1000.0f)
        options.frametime_delta = static_cast<unsigned>(std::lround(1000.0f / fps));
    options.brightness_nits = 200.0f;
    auto& r = *runtime_;
    const auto sourceId =
        input.width == input.allocationWidth && input.height == input.allocationHeight ? input.id
                                                                                       : cropped_;
    glBindTexture(GL_TEXTURE_2D, sourceId);
    GLint previousMaxLevel = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &previousMaxLevel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    currentSource = sourceId;
    error = r.consume(r.frame(&r.chain, frame, image(sourceId, input.width, input.height),
                              image(output_.id, width, height), nullptr, nullptr, &options));
    currentSource = 0;
    normalizeDrawState();
    glBindTexture(GL_TEXTURE_2D, sourceId);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, previousMaxLevel);
    if (!error.empty()) {
        r.clear();
        params_.clear();
        return {};
    }
    dirty_ = resetHistory_ = false;
    hasFrame_ = true;
    lastInput_ = input;
    lastFrame_ = frame;
    ++output_.revision;
    return output_;
}

const Frame& ShaderPreset::render(const Frame& input, int width, int height, std::size_t frame,
                                  float fps, bool paused, std::string& error) {
    error.clear();
    if (!runtime_->vkChain || input.pixels.empty() || width <= 0 || height <= 0) {
        vkOutput_ = {};
        return vkOutput_;
    }
    const auto w = static_cast<unsigned>(width), h = static_cast<unsigned>(height);
    if (!dirty_ && lastFrame_ == frame &&
        (paused || (vkOutput_.width == w && vkOutput_.height == h)))
        return vkOutput_;

    frame_vk_opt_t options{};
    options.version = LIBRASHADER_CURRENT_VERSION;
    options.clear_history = resetHistory_ && hasFrame_;
    options.frame_direction = frame < lastFrame_ && !resetHistory_ ? -1 : 1;
    options.total_subframes = options.current_subframe = 1;
    options.frames_per_second = fps;
    if (fps > 0.0f && fps <= 1000.0f)
        options.frametime_delta = static_cast<unsigned>(std::lround(1000.0f / fps));
    options.brightness_nits = 200.0f;
    auto& r = *runtime_;
    VulkanShaderContext context;
    context.record = [&](VkCommandBuffer command, libra_image_vk_t in, libra_image_vk_t out) {
        error =
            r.consume(r.frameVk(&r.vkChain, command, frame, in, out, nullptr, nullptr, &options));
        return error.empty();
    };
    vkOutput_ = post_->shader(input, w, h, context);
    if (vkOutput_.pixels.empty()) {
        if (error.empty()) error = "Could not render the Vulkan shader";
        r.clear();
        params_.clear();
        return vkOutput_;
    }
    dirty_ = resetHistory_ = false;
    hasFrame_ = true;
    lastFrame_ = frame;
    ++vkRevision_;
    return vkOutput_;
}

Frame ShaderPreset::readOutput() const {
    if (post_) return active() && !dirty_ ? vkOutput_ : Frame{};
    if (!active() || dirty_ || !output_.valid()) return {};
    Frame out;
    out.width = static_cast<unsigned>(output_.width);
    out.height = static_cast<unsigned>(output_.height);
    out.pixels.resize(static_cast<std::size_t>(out.width) * out.height);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, output_.id, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, output_.width, output_.height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                 out.pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return out;
}

fs::path shaderOverridePath(const fs::path& dir, const fs::path& original) {
    const std::string source = platform::pathToUtf8(original);
    Fnv1a64 hash;
    hash.update(source.data(), source.size());
    auto name = original.stem();
    name += "-" + hash.hex() + ".slangp";
    return dir / name;
}

std::string writeShaderOverride(const fs::path& dest, const fs::path& original,
                                std::span<const ShaderParameter> parameters) {
    if (dest.lexically_normal() == original.lexically_normal()) return "Cannot reference itself";
    // librashader resolves #reference from the real folder, so a symlink on the way would
    // give a lexical path the wrong number of "..".
    std::error_code ec;
    auto from = fs::weakly_canonical(dest.parent_path(), ec);
    if (ec) from = dest.parent_path();
    auto to = fs::weakly_canonical(original, ec);
    if (ec) to = original;
    auto path = to.lexically_relative(from);
    if (path.empty()) path = to; // e.g. paths on different Windows drives
    const auto utf8 = path.generic_u8string();
    const std::string reference(utf8.begin(), utf8.end());
    if (reference.find_first_of("\"\r\n") != std::string::npos)
        return "Preset path cannot be quoted in a #reference";
    std::string contents = "#reference \"" + reference + "\"\n";
    for (const auto& p : parameters) {
        if (p.value == p.loaded || !std::isfinite(p.value) || p.id.empty() ||
            p.id.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") !=
                std::string::npos)
            continue;
        contents += std::format("{} = {}\n", p.id, p.value);
    }
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(contents.data());
    return file::writeAtomic(dest, std::span(bytes, contents.size()));
}

} // namespace retroz::video
