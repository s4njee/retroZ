# Third-party code

Everything in this directory is vendored unmodified. Each entry records where it came from so it can be updated deliberately.

| Directory | What | Source | Version | License |
|---|---|---|---|---|
| `libretro/` | `libretro.h` core API header | https://github.com/libretro/libretro-common (`include/libretro.h`) | commit `ae22debd425c33fe355ac2e51d9a140d7e8b3fa6` | MIT (see header) |
| `libretro/libretro_vulkan.h` | How a core and its frontend share a Vulkan device | libretro-common, copied from [Dolphin's libretro port](https://github.com/libretro/dolphin)'s `Externals` | the copy in Dolphin commit `ef51acd` | MIT (see header) |
| `vulkan-headers/` | Vulkan's C headers: the files retroZ includes, no others. The library itself is found when retroZ runs | https://github.com/KhronosGroup/Vulkan-Headers, copied from Dolphin's `Externals` | commit `39f924b810e561fd86b2558b6711ca68d4363f68` (1.4.307) | MIT (`vulkan-headers/LICENSE`) |
| `librashader/` | C API header for optional Slang preset rendering | [librashader](https://github.com/SnowflakePowered/librashader) | `0.12.0` | MIT header, MPL-2.0 optional binary (see [notes](librashader/README.md)) |
| `ffmpeg/` | The license and source of the optional `retroz-video` library, which plays the library's videos. No FFmpeg code is here: `tools/build-video-runtime.sh` downloads it | https://ffmpeg.org | release `9.1` | LGPL-2.1-or-later (see [notes](ffmpeg/README.md)) |
| `doctest/` | doctest single-header test framework | https://github.com/doctest/doctest (`doctest/doctest.h`) | tag `v2.5.3` | MIT (`doctest/LICENSE.txt`) |
| `miniz/` | miniz zip library (`miniz.c`/`miniz.h` from the release zip) | https://github.com/richgel999/miniz | release `3.1.2` | MIT (`miniz/LICENSE`) |
| `libchdr/` | libchdr, which reads `.chd` disc images (`src/`, `include/`), with dr_flac in `include/dr_libs/` | https://github.com/rtissera/libchdr | commit `8bba7745d758627258b315997a860039244cedaf` | BSD-3-Clause (`libchdr/LICENSE.txt`); dr_flac: public domain or MIT-0 |
| `libchdr/deps/` | The decoders libchdr uses, from its own `deps/`: the files that decoding needs, no others | the same commit | LZMA SDK 24.05, zstd 1.5.6, zlib 1.3.1 | public domain, BSD-3-Clause, zlib (a `LICENSE` in each folder) |
| `lzma-sdk/` | LZMA SDK's `.7z` archive reader: the files that reading needs, no others. `LzmaDec.c` and `CpuArch.c` come from `libchdr/deps/lzma/` | https://github.com/ip7z/7zip (`C/`), copied from [PPSSPP](https://github.com/hrydgard/ppsspp)'s `ext/lzma-sdk/` | 7-Zip `26.00` | public domain (see the files' headers; `libchdr/deps/lzma/LICENSE`) |
| `pugixml/` | pugixml XML parser (`src/` of the release) | https://github.com/zeux/pugixml | release `1.16`, SHA-256 `4cee1ca4aad395170f4c7a07824f3bdd41f28316c6e1e1090a1425b278ec0b4b` | MIT (`pugixml/LICENSE.md`) |
| `glad/` | OpenGL 3.3 core function loader (generated) | glad2 generator, https://github.com/Dav1dde/glad | glad2 `2.0.8` | Generated code: public domain / CC0. `khrplatform.h`: MIT (Khronos) |
| `stb/` | `stb_truetype.h`, TrueType parsing and rasterizing for the GUI themes, and `stb_image.h`, which reads the library's PNG and JPEG pictures (built from `src/library/ui/StbImage.c`). `LICENSE` is the license text from the header's end; the implementation is built from `src/gui/StbTruetype.c` | https://github.com/nothings/stb | commit `9f755b604db3492df2cbeb39bf84b81e3e3932e3` (v1.28) | MIT or public domain, your choice (`stb/LICENSE`) |
| `snes-ntsc/` | Shay Green's SNES NTSC kernel generator | [ZSNES 1.51 source](https://github.com/xyproto/zsnes/tree/1da57809be7753d0344524841143ab4e9a18cbae/src/video/snes_ntsc) | `0.2.2` | LGPL-2.1-or-later ([license](snes-ntsc/COPYING.LGPL-2.1)) |

## Regenerating glad

```bash
python3 -m venv /tmp/gladenv
/tmp/gladenv/bin/pip install glad2==2.0.8
/tmp/gladenv/bin/glad --api gl:core=3.3 --out-path third_party/glad c --loader
```

retroZ targets GL 3.3 core (4.1 core on macOS). The loader covers 3.3 core plus all extensions, so libretro hardware-render cores can resolve what they need through `get_proc_address`.
