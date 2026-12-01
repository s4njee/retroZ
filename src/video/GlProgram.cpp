#include "video/GlProgram.h"

#include "platform/Platform.h"
#include "util/Log.h"

#include <glad/gl.h>

#include <array>

namespace retroz::video {
namespace {

constexpr const char* kVersion =
    platform::currentOs() == platform::Os::MacOS ? "#version 410 core\n" : "#version 330 core\n";

GLuint compile(GLenum type, std::string_view label, const char* source, const char* prelude = "") {
    const GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    const std::array parts{kVersion, prelude, source};
    glShaderSource(shader, static_cast<GLsizei>(parts.size()), parts.data(), nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char buffer[1024] = {};
    glGetShaderInfoLog(shader, sizeof(buffer), nullptr, buffer);
    log::error("{} shader compile failed: {}", label, buffer);
    glDeleteShader(shader);
    return 0;
}

} // namespace

unsigned buildProgram(std::string_view label, const char* vertex, const char* fragment,
                      const char* fragmentPrelude) {
    const GLuint vs = compile(GL_VERTEX_SHADER, label, vertex);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, label, fragment, fragmentPrelude);
    GLuint program = 0;
    if (vs && fs) {
        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        GLint ok = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char buffer[1024] = {};
            glGetProgramInfoLog(program, sizeof(buffer), nullptr, buffer);
            log::error("{} shader link failed: {}", label, buffer);
            glDeleteProgram(program);
            program = 0;
        }
    }
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    return program;
}

} // namespace retroz::video
