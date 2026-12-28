#include "video/Filters.h"

#include "util/Log.h"
#include "util/Png.h"
#include "video/Embedded.h"
#include "video/GlProgram.h"

#include <glad/gl.h>
#include <snes_ntsc.h>

#include <cstdint>
#include <memory>
#include <span>

namespace retroz::video {
namespace {

constexpr char kVertex[] = R"(
void main() {
    vec2 p = vec2(gl_VertexID & 1, (gl_VertexID >> 1) & 1);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

void bindTexture(GLenum unit, GLuint texture) {
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

GLuint makeTexture() {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    bindTexture(GL_TEXTURE0, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

int darkness(Scanlines strength) {
    switch (strength) {
    case Scanlines::None: return 0;
    case Scanlines::Full: return 100;
    case Scanlines::Quarter: return 25;
    case Scanlines::Half: return 50;
    }
    return 0;
}

} // namespace

FilterPipeline::FilterPipeline(bool initialize) {
    if (!initialize) return;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture_);
    glGenFramebuffers(1, &fbo_);
    glGenVertexArrays(1, &vao_);
}

FilterPipeline::~FilterPipeline() {
    if (!fbo_) return;
    for (const auto& p : programs_) {
        if (p.id) glDeleteProgram(p.id);
    }
    for (const auto& target : targets_) glDeleteTextures(1, &target.id);
    glDeleteTextures(static_cast<GLsizei>(hqTables_.size()), hqTables_.data());
    glDeleteTextures(1, &ntscTable_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteFramebuffers(1, &fbo_);
}

FilterPipeline::Program& FilterPipeline::program(Stage stage) {
    static constexpr std::array<const char*, 5> labels{"SaI / Eagle", "HQx pattern", "HQx resolve",
                                                       "NTSC", "Scanlines / color"};
    static constexpr std::array bodies{shaders::sai, shaders::hqxPattern, shaders::hqxResolve,
                                       shaders::ntsc, shaders::adjust};
    const auto index = static_cast<std::size_t>(stage);
    auto& p = programs_[index];
    if (p.attempted) return p;

    p.attempted = true;
    p.id = buildProgram(labels[index], kVertex, bodies[index], shaders::source);
    if (!p.id) return p;

    glUseProgram(p.id);
    glUniform1i(glGetUniformLocation(p.id, "uSource"), 0);
    glUniform1i(glGetUniformLocation(p.id, "uPattern"), 1);
    glUniform1i(glGetUniformLocation(p.id, "uLut"), 2);
    glUniform1i(glGetUniformLocation(p.id, "uKernels"), 2);
    p.inputSize = glGetUniformLocation(p.id, "uInputSize");
    p.scale = glGetUniformLocation(p.id, "uScale");
    p.variant = glGetUniformLocation(p.id, "uVariant");
    p.phase = glGetUniformLocation(p.id, "uPhase");
    p.scanlines = glGetUniformLocation(p.id, "uScanlines");
    p.grayscale = glGetUniformLocation(p.id, "uGrayscale");
    p.gamma = glGetUniformLocation(p.id, "uGamma");
    return p;
}

unsigned FilterPipeline::hqTable(int scale) {
    static constexpr std::array<std::span<const std::uint8_t>, 3> tables{shaders::hq2, shaders::hq3,
                                                                         shaders::hq4};
    const auto index = static_cast<std::size_t>(scale - 2);
    auto& texture = hqTables_[index];
    if (texture) return texture;
    std::string error;
    auto pixels = png::decode(tables[index], &error, true);
    if (!pixels) {
        log::error("Could not decode HQ{}x rule table: {}", scale, error);
        return 0;
    }
    texture = makeTexture();
    if (texture) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<int>(pixels->width),
                     static_cast<int>(pixels->height), 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                     pixels->pixels.data());
    }
    return texture;
}

unsigned FilterPipeline::ntscTable() {
    if (ntscTable_) return ntscTable_;
    const auto ntsc = std::make_unique<snes_ntsc_t>();
    snes_ntsc_init(ntsc.get(), &snes_ntsc_composite);

    // One 1024x1024 integer texture stores the 8192 rows of 128 packed kernel taps.
    constexpr int size = 1024;
    constexpr auto tapCount = std::size_t{size} * size;
    static_assert(tapCount == static_cast<std::size_t>(snes_ntsc_color_count) *
                                  static_cast<std::size_t>(snes_ntsc_entry_size));
    const auto taps = std::make_unique<std::uint32_t[]>(tapCount);
    for (std::size_t color = 0; color < snes_ntsc_color_count; ++color) {
        for (std::size_t tap = 0; tap < snes_ntsc_entry_size; ++tap) {
            taps[color * snes_ntsc_entry_size + tap] =
                static_cast<std::uint32_t>(ntsc->table[color][tap]);
        }
    }
    ntscTable_ = makeTexture();
    if (ntscTable_) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, size, size, 0, GL_RED_INTEGER, GL_UNSIGNED_INT,
                     taps.get());
    }
    return ntscTable_;
}

TextureView FilterPipeline::render(const Pass& pass, const FilterOptions& options,
                                   std::size_t targetIndex) {
    if (pass.width > maxTexture_ || pass.height > maxTexture_) return {};
    auto& shader = program(pass.stage);
    if (!shader.id || !fbo_ || !vao_) return {};

    auto& target = targets_[targetIndex];
    if (!target.id) target.id = makeTexture();
    if (!target.id) return {};
    bindTexture(GL_TEXTURE0, target.id);
    if (target.width != pass.width || target.height != pass.height) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pass.width, pass.height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        target.width = target.allocationWidth = pass.width;
        target.height = target.allocationHeight = pass.height;
    }
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.id, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return {};

    glViewport(0, 0, pass.width, pass.height);
    glUseProgram(shader.id);
    glUniform2i(shader.inputSize, pass.input.width, pass.input.height);
    glUniform1i(shader.scale, pass.scale);
    glUniform1i(shader.variant, static_cast<int>(options.filter) - static_cast<int>(Filter::Sai));
    glUniform1i(shader.phase, static_cast<int>((pass.input.revision - 1u) % 2u));
    glUniform1i(shader.scanlines, darkness(options.scanlines));
    glUniform1i(shader.grayscale, options.grayscale ? 1 : 0);
    glUniform1i(shader.gamma, options.gamma);
    bindTexture(GL_TEXTURE0, pass.input.id);
    if (pass.auxiliary) bindTexture(GL_TEXTURE1, pass.auxiliary);
    if (pass.table) bindTexture(GL_TEXTURE2, pass.table);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    target.revision = pass.input.revision;
    return target;
}

FilterResult FilterPipeline::process(TextureView source, const FilterOptions& options) {
    auto image = source;
    std::size_t next = 0;
    switch (options.filter) {
    case Filter::None: break;
    case Filter::Sai:
    case Filter::SuperEagle:
    case Filter::SuperSai:
        image = render({Stage::Sai, source, source.width * 2, source.height * 2}, options, next++);
        break;
    case Filter::Hq2x:
    case Filter::Hq3x:
    case Filter::Hq4x: {
        const int scale = static_cast<int>(options.filter) - static_cast<int>(Filter::Hq2x) + 2;
        const GLuint lut = hqTable(scale);
        if (!lut) return {source, true};
        const auto pattern =
            render({Stage::HqPattern, source, source.width, source.height}, options, next++);
        if (!pattern.valid()) return {source, true};
        image = render({Stage::HqResolve, source, source.width * scale, source.height * scale,
                        scale, pattern.id, lut},
                       options, next++);
        break;
    }
    case Filter::Ntsc: {
        const GLuint lut = ntscTable();
        if (!lut) return {source, true};
        const int width = ((source.width + 1) / 3 + 1) * 7;
        image = render({Stage::Ntsc, source, width, source.height * 2, 2, 0, lut}, options, next++);
        break;
    }
    }
    if (!image.valid()) return {source, true};

    if (options.scanlines != Scanlines::None || options.grayscale || options.gamma) {
        const int scale = options.scanlines != Scanlines::None ? 2 : 1;
        image = render({Stage::Adjust, image, image.width, image.height * scale, scale}, options,
                       next % targets_.size());
    }
    return image.valid() ? FilterResult{image, false} : FilterResult{source, true};
}

FilterResult FilterPipeline::apply(TextureView source, const FilterOptions& options) {
    if (!source.valid() || options == FilterOptions{}) return {source, false};
    if (source == previous_ && options == previousOptions_) return result_;
    previous_ = source;
    previousOptions_ = options;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glBindVertexArray(vao_);
    glDisable(GL_BLEND);
    glDisable(GL_DITHER);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    result_ = process(source, options);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    return result_;
}

} // namespace retroz::video
