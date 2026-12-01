// SPDX-License-Identifier: LGPL-2.1-or-later
// Shay Green's snes_ntsc 0.2.2, 2006. Ports the lookups and packed color arithmetic
// of the low-resolution blitter. The original C initializer generates the kernels.
uniform usampler2D uKernels;
uniform int uPhase;

uint tap(int x, int y, int offset) {
    // The original blitter pads the beginning and end of a line with black.
    vec3 rgb = (x < 0 || x >= uInputSize.x) ? vec3(0.0) : pixel(ivec2(x, y));
    uvec3 rgb565 = min(uvec3(rgb * vec3(32.0, 64.0, 32.0)), uvec3(31u, 63u, 31u));
    uint color = ((rgb565.r >> 1u) << 9u) | ((rgb565.g >> 1u) << 4u) | (rgb565.b >> 1u);
    uint index = color * 128u + uint(uPhase * 42 + offset);
    return texelFetch(uKernels, ivec2(index & 1023u, index >> 10u), 0).r;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    int group = 3 * (p.x / 7);
    int sub = p.x % 7;
    int y = p.y / 2;

    uint value = tap(group + 1, y, sub) +
                 tap(group + (sub >= 2 ? 2 : -1), y, (sub + 5) % 7 + 14) +
                 tap(group + (sub >= 4 ? 3 : 0), y, (sub + 3) % 7 + 28) +
                 tap(group - 2, y, sub + 7) +
                 tap(group - (sub >= 2 ? 1 : 4), y, (sub + 5) % 7 + 21) +
                 tap(group - (sub >= 4 ? 0 : 3), y, (sub + 3) % 7 + 35);
    const uint builder = (1u << 21u) | (1u << 11u) | (1u << 1u);
    uint subClamp = (value >> 8u) & (builder * 3u / 2u);
    uint mask = builder * 0x101u - subClamp;
    value = (value | mask) & (mask - subClamp);
    uint rgb565 = ((value >> 12u) & 0xF800u) | ((value >> 7u) & 0x07E0u) | ((value >> 3u) & 31u);
    // ZSNES's custom blitter darkens alternate output rows by a quarter in RGB565.
    if ((p.y % 2) != 0) rgb565 -= (rgb565 >> 2u) & 0x39E7u;
    fragColor = vec4(vec3(rgb565 >> 11u, (rgb565 >> 5u) & 63u, rgb565 & 31u) /
                     vec3(31.0, 63.0, 31.0), 1.0);
}
