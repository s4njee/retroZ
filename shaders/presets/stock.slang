#version 450
// SPDX-License-Identifier: GPL-2.0-only
// Pass-through input for ScaleFX.
layout(std140, set = 0, binding = 0) uniform Transform {
    mat4 MVP;
} transform;

#pragma stage vertex
layout(location = 0) in vec4 Position;
layout(location = 1) in vec2 TexCoord;
layout(location = 0) out vec2 uv;
void main() {
    gl_Position = transform.MVP * Position;
    uv = TexCoord;
}

#pragma stage fragment
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 0, binding = 1) uniform sampler2D Source;
void main() {
    color = vec4(texture(Source, uv).rgb, 1.0);
}
