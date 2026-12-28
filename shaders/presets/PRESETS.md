# retroZ starter shader presets

These are Slang presets, separate from retroZ's built-in ZSNES filters. The source assets are
from [libretro/slang-shaders at 04d615b](https://github.com/libretro/slang-shaders/tree/04d615b86b236e391a12306cb5feefc68d408e3c),
with directory layout kept intact so relative references work.

retroZ changes one file: `include/blur-functions.h` (2026-12-22) keeps the divisors in
`tex2Dblur17fast` above zero. Without that, CRT-Royale can be black in small windows.

| Preset | Cost | License and attribution |
| --- | --- | --- |
| `crt/crt-royale.slangp` | Heavy (12 passes, mask textures) | CRT-Royale by TroggleMonkey and contributors, GNU GPL v2 or later. See the original README, notices in the shaders and includes, and COPYING.GPL-2.0. The phosphor-mask textures are part of the CRT-Royale distribution. |
| `handheld/lcd3x.slangp` | Light | LCD3x by Gigaherz, public domain, as noted in the shader. |
| `edge-smoothing/xbrz/xbrz-freescale.slangp` | Single pass, cost rises with output size | Hyllian's port of Zenju's xBRZ, MIT notice in the shader. |
| `edge-smoothing/scalefx/scalefx.slangp` | Heavy (6 passes) | ScaleFX by Sp00kyFox and contributors, MIT notices in the passes. The simple `stock.slang` it uses is supplied by retroZ and is GPL-2.0-only. |
