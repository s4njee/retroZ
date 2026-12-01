// SPDX-License-Identifier: LGPL-2.1-or-later
// HQx by Maxim Stepin (2003), Cameron Zemek (2010) and Jules Blok (2014).
// Adapted from libretro/glsl-shaders for texelFetch and integer pattern indices.
uniform sampler2D uPattern;
uniform sampler2D uLut;
uniform int uScale;

void main() {
    ivec2 outPixel = ivec2(gl_FragCoord.xy);
    ivec2 p = outPixel / uScale;
    ivec2 sub = outPixel % uScale;
    ivec2 quad = ivec2(sign(2 * sub + 1 - uScale));
    ivec2 pattern = ivec2(round(texelFetch(uPattern, p, 0).rg * 255.0));
    int row = pattern.y * uScale * uScale + sub.y * uScale + sub.x;
    vec4 weights = texelFetch(uLut, ivec2(pattern.x, row), 0);
    weights /= dot(weights, vec4(1.0));
    vec3 color = weights.x * pixel(p) + weights.y * pixel(p + quad) +
                 weights.z * pixel(p + ivec2(quad.x, 0)) +
                 weights.w * pixel(p + ivec2(0, quad.y));
    fragColor = vec4(color, 1.0);
}
