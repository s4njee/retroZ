// SPDX-License-Identifier: LGPL-2.1-or-later
// HQx by Maxim Stepin (2003), Cameron Zemek (2010) and Jules Blok (2014).
// Adapted from libretro/glsl-shaders for texelFetch and integer pattern indices.
const ivec3 threshold = ivec3(48, 7, 6);

// ZSNES 1.51 builds this color comparison from its RGB565 renderer.
ivec3 yuv(ivec2 p) {
    ivec3 rgb = ivec3(round(pixel(p) * 255.0)) & ivec3(248, 252, 248);
    return ivec3((rgb.r + rgb.g + rgb.b) >> 2, (rgb.r - rgb.b) >> 2,
                 (2 * rgb.g - rgb.r - rgb.b) >> 3);
}

int differs(ivec3 a, ivec3 b) {
    return int(any(greaterThan(abs(a - b), threshold)));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec3 nw = yuv(p + ivec2(-1, -1));
    ivec3 n  = yuv(p + ivec2( 0, -1));
    ivec3 ne = yuv(p + ivec2( 1, -1));
    ivec3 w  = yuv(p + ivec2(-1,  0));
    ivec3 c  = yuv(p);
    ivec3 e  = yuv(p + ivec2( 1,  0));
    ivec3 sw = yuv(p + ivec2(-1,  1));
    ivec3 s  = yuv(p + ivec2( 0,  1));
    ivec3 se = yuv(p + ivec2( 1,  1));

    int around = differs(c, nw) | (differs(c, n) << 1) | (differs(c, ne) << 2) |
                 (differs(c, w) << 3) | (differs(c, e) << 4) | (differs(c, sw) << 5) |
                 (differs(c, s) << 6) | (differs(c, se) << 7);
    int cross = differs(w, n) | (differs(n, e) << 1) | (differs(s, w) << 2) | (differs(e, s) << 3);
    fragColor = vec4(vec2(around, cross) / 255.0, 0.0, 1.0);
}
