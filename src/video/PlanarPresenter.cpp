#include "video/PlanarPresenter.h"

#include "video/GlProgram.h"

#include <glad/gl.h>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace retroz::video {
namespace {

constexpr char kVertexShader[] = R"(
out vec2 vUv;
void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
    vUv = vec2(corner.x, 1.0 - corner.y);
}
)";

// A tile is several times smaller than its video. Each pixel is the average of the part it
// covers, so the picture doesn't shimmer.
constexpr char kFragmentShader[] = R"(
uniform sampler2D uY;
uniform sampler2D uU;
uniform sampler2D uV;
uniform vec2 uStep;   // a screen pixel's size in the picture
uniform ivec2 uTaps;
uniform vec2 uRange;  // what black is, and 1 / (white - black); U and V are scaled in uColors
uniform vec4 uColors; // V to red, U to green, V to green, U to blue
in vec2 vUv;
out vec4 fragColor;
void main() {
    vec3 yuv = vec3(0.0);
    for (int j = 0; j < uTaps.y; ++j) {
        for (int i = 0; i < uTaps.x; ++i) {
            vec2 at = vUv + uStep * ((vec2(float(i), float(j)) + 0.5) / vec2(uTaps) - 0.5);
            yuv += vec3(texture(uY, at).r, texture(uU, at).r, texture(uV, at).r);
        }
    }
    yuv /= float(uTaps.x * uTaps.y);
    float y = (yuv.x - uRange.x) * uRange.y;
    float u = yuv.y - 128.0 / 255.0;
    float v = yuv.z - 128.0 / 255.0;
    fragColor = vec4(clamp(vec3(y + uColors.x * v, y - uColors.y * u - uColors.z * v,
                                y + uColors.w * u), 0.0, 1.0), 1.0);
}
)";

} // namespace

PlanarImage::~PlanarImage() {
    if (textures_[0]) glDeleteTextures(3, textures_.data());
}

PlanarImage::PlanarImage(PlanarImage&& other) noexcept { *this = std::move(other); }

PlanarImage& PlanarImage::operator=(PlanarImage&& other) noexcept {
    std::swap(textures_, other.textures_);
    std::swap(width_, other.width_);
    std::swap(height_, other.height_);
    std::swap(fullRange_, other.fullRange_);
    std::swap(bt709_, other.bt709_);
    return *this;
}

void PlanarImage::upload(const Source& source) {
    if (source.width <= 0 || source.height <= 0) return;
    const bool resized = source.width != width_ || source.height != height_;
    width_ = source.width;
    height_ = source.height;
    fullRange_ = source.fullRange;
    bt709_ = source.bt709;
    if (!textures_[0]) glGenTextures(3, textures_.data());
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    for (std::size_t i = 0; i < 3; ++i) {
        const int w = i == 0 ? width_ : (width_ + 1) / 2;
        const int h = i == 0 ? height_ : (height_ + 1) / 2;
        glBindTexture(GL_TEXTURE_2D, textures_[i]);
        if (resized) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE,
                         source.planes[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE,
                            source.planes[i]);
        }
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

PlanarPresenter::PlanarPresenter() {
    program_ = buildProgram("Video", kVertexShader, kFragmentShader);
    if (!program_) return;
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "uY"), 0);
    glUniform1i(glGetUniformLocation(program_, "uU"), 1);
    glUniform1i(glGetUniformLocation(program_, "uV"), 2);
    stepLocation_ = glGetUniformLocation(program_, "uStep");
    tapsLocation_ = glGetUniformLocation(program_, "uTaps");
    rangeLocation_ = glGetUniformLocation(program_, "uRange");
    colorsLocation_ = glGetUniformLocation(program_, "uColors");
    glGenVertexArrays(1, &vao_);
}

PlanarPresenter::~PlanarPresenter() {
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
}

void PlanarPresenter::draw(int drawableHeight, const Rect& viewport,
                           const PlanarImage& image) const {
    if (!program_ || !image.textures_[0] || viewport.width <= 0 || viewport.height <= 0) return;
    glViewport(viewport.x, drawableHeight - viewport.y - viewport.height, viewport.width,
               viewport.height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(program_);
    glUniform2f(stepLocation_, 1.0f / static_cast<float>(viewport.width),
                1.0f / static_cast<float>(viewport.height));
    const auto taps = [](int from, int to) { return std::clamp((from + to - 1) / to, 1, 8); };
    glUniform2i(tapsLocation_, taps(image.width_, viewport.width),
                taps(image.height_, viewport.height));
    // The luma weights of red and blue say the rest (BT.601 and BT.709).
    const float red = image.bt709_ ? 0.2126f : 0.299f, blue = image.bt709_ ? 0.0722f : 0.114f;
    const float green = 1 - red - blue;
    const float chroma = image.fullRange_ ? 1.0f : 255.0f / 224.0f;
    if (image.fullRange_)
        glUniform2f(rangeLocation_, 0.0f, 1.0f);
    else
        glUniform2f(rangeLocation_, 16.0f / 255.0f, 255.0f / 219.0f);
    glUniform4f(colorsLocation_, 2 * (1 - red) * chroma, 2 * (1 - blue) * blue / green * chroma,
                2 * (1 - red) * red / green * chroma, 2 * (1 - blue) * chroma);
    for (unsigned i = 0; i < 3; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, image.textures_[i]);
    }
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}

} // namespace retroz::video
