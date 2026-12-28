#include "video/Presenter.h"

#include "video/GlProgram.h"

#include <glad/gl.h>

#include <algorithm>

namespace retroz::video {
namespace {

constexpr char kVertexShader[] = R"(
uniform vec2 uUvScale;
uniform int uRotation;
out vec2 vUv;
void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
    // Texture row 0 is the top of the image.
    vec2 uv = vec2(corner.x, 1.0 - corner.y);
    if (uRotation == 1) uv = vec2(1.0 - uv.y, uv.x);
    if (uRotation == 2) uv = 1.0 - uv;
    if (uRotation == 3) uv = vec2(uv.y, 1.0 - uv.x);
    vUv = uv * uUvScale;
}
)";

constexpr char kFragmentShader[] = R"(
uniform sampler2D uTexture;
uniform float uBlend;
uniform vec4 uUvBounds;
in vec2 vUv;
out vec4 fragColor;
void main() {
    vec4 texel = texture(uTexture, clamp(vUv, uUvBounds.xy, uUvBounds.zw));
    fragColor = vec4(texel.rgb, mix(1.0, texel.a, uBlend));
}
)";

} // namespace

Presenter::Presenter(bool initialize) {
    if (!initialize) return;
    program_ = buildProgram("Presenter", kVertexShader, kFragmentShader);
    if (!program_) return;

    uvScaleLocation_ = glGetUniformLocation(program_, "uUvScale");
    uvBoundsLocation_ = glGetUniformLocation(program_, "uUvBounds");
    blendLocation_ = glGetUniformLocation(program_, "uBlend");
    rotationLocation_ = glGetUniformLocation(program_, "uRotation");
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "uTexture"), 0);
    glGenVertexArrays(1, &vao_);
    glGenTextures(1, &image_.id);
}

Presenter::~Presenter() {
    if (image_.id) glDeleteTextures(1, &image_.id);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
}

void Presenter::upload(const Frame& frame) {
    if (!ok() || frame.width == 0 || frame.height == 0) return;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, image_.id);
    image_.width = static_cast<int>(frame.width);
    image_.height = static_cast<int>(frame.height);
    if (image_.width > image_.allocationWidth || image_.height > image_.allocationHeight) {
        image_.allocationWidth = std::max(image_.allocationWidth, image_.width);
        image_.allocationHeight = std::max(image_.allocationHeight, image_.height);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image_.allocationWidth, image_.allocationHeight, 0,
                     GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, image_.width, image_.height, GL_BGRA,
                    GL_UNSIGNED_INT_8_8_8_8_REV, frame.pixels.data());
    ++image_.revision;
}

void Presenter::draw(int drawableWidth, int drawableHeight, const Rect& viewport) const {
    draw(drawableWidth, drawableHeight, viewport, image_, false);
}

void Presenter::draw(int drawableWidth, int drawableHeight, const Rect& viewport,
                     TextureView source, bool linear, unsigned quarterTurns) const {
    glViewport(0, 0, drawableWidth, drawableHeight);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    drawQuad(drawableHeight, viewport, source, false, linear, quarterTurns);
}

void Presenter::overlay(int drawableHeight, const Rect& viewport) const {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    drawQuad(drawableHeight, viewport, image_, true, false);
    glDisable(GL_BLEND);
}

void Presenter::drawQuad(int drawableHeight, const Rect& viewport, TextureView source, bool blend,
                         bool linear, unsigned quarterTurns) const {
    if (!ok() || !source.valid() || viewport.width <= 0 || viewport.height <= 0) return;

    glViewport(viewport.x, drawableHeight - viewport.y - viewport.height, viewport.width,
               viewport.height);
    glUseProgram(program_);
    glUniform1f(blendLocation_, blend ? 1.0f : 0.0f);
    glUniform1i(rotationLocation_, static_cast<GLint>(quarterTurns & 3u));
    const float dx = 1.0f / static_cast<float>(source.allocationWidth);
    const float dy = 1.0f / static_cast<float>(source.allocationHeight);
    const float width = static_cast<float>(source.width);
    const float height = static_cast<float>(source.height);
    glUniform2f(uvScaleLocation_, width * dx, height * dy);
    glUniform4f(uvBoundsLocation_, 0.5f * dx, 0.5f * dy, (width - 0.5f) * dx, (height - 0.5f) * dy);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source.id);
    const GLint sampling = linear ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, sampling);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, sampling);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
}

Frame Presenter::read(TextureView texture) {
    if (!texture.valid()) return {};
    GLint saved = 0;
    GLint alignment = 0;
    GLint rowLength = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved);
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &rowLength);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture.id, 0);
    Frame frame;
    if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        frame.width = static_cast<unsigned>(texture.width);
        frame.height = static_cast<unsigned>(texture.height);
        frame.pixels.resize(static_cast<std::size_t>(frame.width) * frame.height);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glReadPixels(0, 0, texture.width, texture.height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                     frame.pixels.data());
    }
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, rowLength);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(saved));
    glDeleteFramebuffers(1, &fbo);
    return frame;
}

} // namespace retroz::video
