// Shared by fragment passes. Row zero is the top of the picture, even in an FBO.
uniform sampler2D uSource;
uniform ivec2 uInputSize;
out vec4 fragColor;

vec3 pixel(ivec2 p) {
    return texelFetch(uSource, clamp(p, ivec2(0), uInputSize - 1), 0).rgb;
}
