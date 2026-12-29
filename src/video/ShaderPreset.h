#pragma once

#include "video/Frame.h"
#include "video/TextureView.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace retroz::video {

class VulkanPost;

struct ShaderParameter {
    std::string id;
    std::string label;
    float initial;
    float minimum;
    float maximum;
    float step;
    float value;
    float loaded;
};

// A small RetroArch overlay, not a copy of its passes or textures. Only edited values are
// written so all other settings continue inheriting from the referenced preset.
std::string writeShaderOverride(const std::filesystem::path& dest,
                                const std::filesystem::path& original,
                                std::span<const ShaderParameter> parameters);
std::filesystem::path shaderOverridePath(const std::filesystem::path& dir,
                                         const std::filesystem::path& original);

// Optional librashader runtime. A Vulkan postprocessor supplies its device and frame targets.
// For OpenGL, all rendering and destruction require the frontend's current context.
class ShaderPreset {
public:
    explicit ShaderPreset(const std::filesystem::path& dataDir, VulkanPost* post = nullptr);
    ~ShaderPreset();
    ShaderPreset(const ShaderPreset&) = delete;
    ShaderPreset& operator=(const ShaderPreset&) = delete;

    // An empty path clears the selection. Failure also clears the live chain.
    std::string load(const std::filesystem::path& path, const std::filesystem::path& overlay = {});
    bool active() const;
    void resetStream();
    std::span<const ShaderParameter> parameters() const { return params_; }
    std::string setParameter(std::size_t index, float value);

    // Reuses output on duplicate GUI draws. While paused, a resize alone does not advance the
    // feedback/history chain. A parameter edit may render a new preview of the frozen input.
    TextureView render(TextureView input, int width, int height, std::size_t frame, float fps,
                       bool paused, std::string& error);
    const Frame& render(const Frame& input, int width, int height, std::size_t frame, float fps,
                        bool paused, std::string& error);
    bool vulkan() const { return post_ != nullptr; }
    std::uint64_t outputRevision() const { return vulkan() ? vkRevision_ : output_.revision; }
    Frame readOutput() const;

private:
    struct Runtime;
    std::unique_ptr<Runtime> runtime_;
    std::vector<ShaderParameter> params_;
    VulkanPost* post_;
    Frame vkOutput_;
    std::uint64_t vkRevision_ = 0;
    TextureView output_{};
    TextureView lastInput_{};
    unsigned readFbo_ = 0;
    unsigned copyFbo_ = 0;
    unsigned cropped_ = 0;
    int cropWidth_ = 0;
    int cropHeight_ = 0;
    std::size_t lastFrame_ = 0;
    bool dirty_ = true;
    bool resetHistory_ = true;
    bool hasFrame_ = false;
};

} // namespace retroz::video
