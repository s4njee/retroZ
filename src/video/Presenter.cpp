#include "video/Presenter.h"

#include "util/Log.h"

#include <glad/gl.h>

#include <algorithm>
#include <string>

namespace retroz::video {
namespace {

// A full-viewport quad generated from gl_VertexID, so no vertex buffer is needed.
constexpr const char* kVertexShader = R"(#version 330 core
uniform vec2 uUvScale;
out vec2 vUv;
void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
    // Texture row 0 is the top of the image.
    vUv = vec2(corner.x, 1.0 - corner.y) * uUvScale;
}
)";

constexpr const char* kFragmentShader = R"(#version 330 core
uniform sampler2D uTexture;
uniform float uBlend;
in vec2 vUv;
out vec4 fragColor;
void main() {
    vec4 texel = texture(uTexture, vUv);
    fragColor = vec4(texel.rgb, mix(1.0, texel.a, uBlend));
}
)";

GLuint compile(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buffer[1024] = {};
        glGetShaderInfoLog(shader, sizeof(buffer), nullptr, buffer);
        log::error("Shader compile failed: {}", buffer);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint link(GLuint vs, GLuint fs) {
    const GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char buffer[1024] = {};
        glGetProgramInfoLog(program, sizeof(buffer), nullptr, buffer);
        log::error("Shader link failed: {}", buffer);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

} // namespace

Presenter::Presenter() {
    const GLuint vs = compile(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    if (vs && fs) program_ = link(vs, fs);
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    if (!program_) return;

    uvScaleLocation_ = glGetUniformLocation(program_, "uUvScale");
    blendLocation_ = glGetUniformLocation(program_, "uBlend");
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "uTexture"), 0);

    glGenVertexArrays(1, &vao_); // core profile requires a bound VAO to draw

    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Presenter::setSmooth(bool smooth) const {
    if (!ok()) return;
    const GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

Presenter::~Presenter() {
    if (texture_) glDeleteTextures(1, &texture_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
}

void Presenter::upload(const Frame& frame) {
    if (!ok() || frame.width == 0 || frame.height == 0) return;

    glBindTexture(GL_TEXTURE_2D, texture_);
    if (frame.width > textureWidth_ || frame.height > textureHeight_) {
        textureWidth_ = std::max(textureWidth_, frame.width);
        textureHeight_ = std::max(textureHeight_, frame.height);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(textureWidth_),
                     static_cast<GLsizei>(textureHeight_), 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                     nullptr);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(frame.width),
                    static_cast<GLsizei>(frame.height), GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                    frame.pixels.data());
    frameWidth_ = frame.width;
    frameHeight_ = frame.height;
}

void Presenter::draw(int drawableWidth, int drawableHeight, const Rect& viewport) const {
    glViewport(0, 0, drawableWidth, drawableHeight);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    drawQuad(drawableHeight, viewport, false);
}

void Presenter::overlay(int drawableHeight, const Rect& viewport) const {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    drawQuad(drawableHeight, viewport, true);
    glDisable(GL_BLEND);
}

void Presenter::drawQuad(int drawableHeight, const Rect& viewport, bool blend) const {
    if (!ok() || frameWidth_ == 0) return;
    // Viewport rects are top-left based; GL's origin is bottom-left.
    glViewport(viewport.x, drawableHeight - viewport.y - viewport.height, viewport.width,
               viewport.height);
    glUseProgram(program_);
    glUniform1f(blendLocation_, blend ? 1.0f : 0.0f);
    glUniform2f(uvScaleLocation_,
                static_cast<float>(frameWidth_) / static_cast<float>(textureWidth_),
                static_cast<float>(frameHeight_) / static_cast<float>(textureHeight_));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
}

} // namespace retroz::video
