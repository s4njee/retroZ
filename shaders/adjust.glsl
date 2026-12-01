uniform int uScale;
uniform int uScanlines;  // amount to darken the second line of each pair, in percent
uniform int uGrayscale;
uniform int uGamma;      // ZSNES's 0..15 intensity steps

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec3 color = pixel(ivec2(p.x, p.y / uScale));
    if (uGrayscale != 0) {
        color = vec3(dot(color, vec3(0.299, 0.587, 0.114)));
    }
    color = clamp(color + float(uGamma / 2) / 31.0, 0.0, 1.0);
    if ((p.y % uScale) != 0) {
        color *= 1.0 - float(uScanlines) / 100.0;
    }
    fragColor = vec4(color, 1.0);
}
