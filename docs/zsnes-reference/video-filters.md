# Video filters

Choose filters under CONFIG → VIDEO → FILTERS. HQ FILTER enables the 2×, 3× and 4× choices. Bilinear interpolation can combine with the SaI family, HQx and scanlines. The NTSC option uses the composite preset and includes its own shaded rows.

## Comparison with ZSNES 1.51

The comparison uses a synthetic 256×224 SNES frame with diagonal lines, alternating pixels and hard color edges. The left column uses ZSNES 1.51's SDL build for the displayed filters and its original RGB565 assembly for HQ3x and HQ4x. The right column uses Snes9x in retroZ. Both columns show the same crop enlarged with nearest-neighbor sampling.

![Side-by-side crops of ZSNES 1.51 and retroZ video filters](video-filters.png)

| Filter | What the comparison shows |
|---|---|
| Nearest | The diagonal steps line up. ZSNES and Snes9x expand RGB565 colors slightly differently |
| SaI and Super 2xSaI | Both soften the same diagonal edges. Interpolated colors differ because retroZ blends the core's 8-bit channels |
| Super Eagle | Both round the hard corners. The original 16-bit path leaves some edge transitions narrower |
| HQ2x, HQ3x and HQ4x | The captures show the same broad edge choices. The weighted GPU blend and original 16-bit assembly produce differences at individual pixels |
| NTSC composite | Both show color fringing, horizontal color bleed and alternate shaded rows. The ZSNES window was 602×446. retroZ fits the shader output into the selected native-size viewport |
| Scanlines | The 25%, 50% and full settings darken alternating output rows in both renderers |
| Grayscale | Both remove chroma. ZSNES uses its palette mode, while retroZ calculates luma from the core's RGB output |
| Bilinear interpolation | The original OpenGL source selects `GL_LINEAR`. The retroZ readback test verifies the same sampling and checks cropped texture borders. The ZSNES 1.51 executable failed to produce an interpolation capture on the test system. [ZSNES OpenGL source](https://github.com/xyproto/zsnes/blob/1da57809be7753d0344524841143ab4e9a18cbae/src/linux/gl_draw.c#L267) |

## Verification

The OpenGL test renders every shader at Game Boy, GBA, SNES and double-resolution SNES sizes. It checks row orientation, scanline values, HQx with a following color pass, the NTSC output against reference packed samples, interpolation and fallback to the source texture. The GUI and in-game overlays have separate golden images. The GLSL sources were also validated in both 330 and 410 core profiles.

A GBA game opened in a 720×480 native 3× window. Alt+Enter switched to the 1600×1050 desktop without changing display mode, then restored the 720×480 window on the second press.

A 60-second Linux timer-paced run with Snes9x and HQ3x measured 3,606 swaps, zero estimated missed intervals and zero repeated core frames. Peak swap interval was 16.90 ms and average FPS over the full run was 60.098 against a 60.099 target. `--verbose` reports these counts without counting intentional repeats during pause, slow motion or fast-forward.

Fullscreen requests the adaptive swap interval when enabled and available. A higher-refresh desktop still uses the core timer for emulation speed, and the display driver controls VRR. The swap log estimates missed intervals from completed swaps. Measurement on a physical 60 Hz VSync or VRR display, and native Windows and macOS checks, are still pending. [SDL swap intervals](https://wiki.libsdl.org/SDL3/SDL_GL_SetSwapInterval)

[Configuration values](../config.md#video) · [Shader implementation and sources](../../shaders/README.md)
