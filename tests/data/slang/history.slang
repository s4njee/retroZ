#version 450
// SPDX-License-Identifier: GPL-2.0-only
layout(std140, set = 0, binding = 0) uniform UBO {
    mat4 MVP;
} params;

#pragma stage vertex
layout(location = 0) in vec4 Position;
layout(location = 1) in vec2 TexCoord;
layout(location = 0) out vec2 uv;
void main() {
    gl_Position = params.MVP * Position;
    uv = TexCoord;
}

#pragma stage fragment
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 FragColor;
layout(set = 0, binding = 1) uniform sampler2D Source;
layout(set = 0, binding = 2) uniform sampler2D OriginalHistory1;
layout(set = 0, binding = 3) uniform sampler2D PassFeedback0;
void main() {
    FragColor = vec4(texture(Source, uv).r,
                     texture(OriginalHistory1, uv).r,
                     texture(PassFeedback0, uv).g, 1.0);
}
