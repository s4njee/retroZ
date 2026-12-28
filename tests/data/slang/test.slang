#version 450
// SPDX-License-Identifier: GPL-2.0-only
#pragma parameter REVERSE "Invert red" 1.0 0.0 1.0 1.0
layout(std140, set = 0, binding = 0) uniform UBO {
    mat4 MVP;
    float REVERSE;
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
void main() {
    vec4 color = texture(Source, uv);
    FragColor = vec4(mix(color.r, 1.0 - color.r, params.REVERSE), color.gb, 1.0);
}
