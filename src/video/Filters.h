#pragma once

#include "video/TextureView.h"

#include <array>
#include <cstddef>

namespace retroz::video {

// Stable values for [video] filter. Scanline darkness is kept independently for the UI.
enum class Filter { None, Sai, SuperEagle, SuperSai, Hq2x, Hq3x, Hq4x, Ntsc };
// Keep the old boolean value (1) for full scanlines in existing configs.
enum class Scanlines { None, Full, Quarter, Half };

struct FilterOptions {
    Filter filter = Filter::None;
    Scanlines scanlines = Scanlines::None;
    int gamma = 0;
    bool grayscale = false;
    bool operator==(const FilterOptions&) const = default;
};

struct FilterResult {
    TextureView image;
    bool failed = false;
};

// Optional passes between the core texture and the final scaling/composite. These shaders
// use exact texels (nearest input and output); the Presenter chooses the final sampler.
class FilterPipeline {
public:
    explicit FilterPipeline(bool initialize = true);
    ~FilterPipeline();
    FilterPipeline(const FilterPipeline&) = delete;
    FilterPipeline& operator=(const FilterPipeline&) = delete;

    // Returns the original image if filters are disabled or a pass fails.
    FilterResult apply(TextureView source, const FilterOptions& options);

private:
    enum class Stage { Sai, HqPattern, HqResolve, Ntsc, Adjust, Count };
    struct Program {
        unsigned id = 0;
        bool attempted = false;
        int inputSize = -1, scale = -1, variant = -1, phase = -1;
        int scanlines = -1, grayscale = -1, gamma = -1;
    };
    struct Pass {
        Stage stage;
        TextureView input;
        int width;
        int height;
        int scale = 1;
        unsigned auxiliary = 0;
        unsigned table = 0;
    };

    Program& program(Stage stage);
    TextureView render(const Pass& pass, const FilterOptions& options, std::size_t target);
    unsigned hqTable(int scale);
    unsigned ntscTable();
    FilterResult process(TextureView source, const FilterOptions& options);

    unsigned fbo_ = 0;
    unsigned vao_ = 0;
    int maxTexture_ = 0;
    std::array<Program, static_cast<std::size_t>(Stage::Count)> programs_{};
    std::array<TextureView, 2> targets_{};
    std::array<unsigned, 3> hqTables_{};
    unsigned ntscTable_ = 0;
    TextureView previous_{};
    FilterOptions previousOptions_{};
    FilterResult result_{};
};

} // namespace retroz::video
