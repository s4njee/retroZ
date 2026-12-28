#!/usr/bin/env bash
# Builds a native Linux AppImage from a linux-package build and the pinned cores.
#
#   packaging/linux/build-appimage.sh BUILD_DIR CORES_DIR CORE_LICENSES_DIR OUTPUT
#
# BUILD_DIR          a configured and built `linux-package` tree (contains `retroz`)
# CORES_DIR          verified cores from tools/fetch-cores.py --out
# CORE_LICENSES_DIR  their licenses from tools/fetch-cores.py --licenses
# OUTPUT             the .AppImage to write
#
# Needs mksquashfs (squashfs-tools) and curl. The AppImage runtime is downloaded from a pinned
# AppImage/type2-runtime release and checked by SHA-256; set RETROZ_APPIMAGE_RUNTIME to use a
# local copy (it is checked too). The type 2 runtime is static and needs no libfuse2 on the host.
# RETROZ_SHADER_RUNTIME can point to an optional glibc-2.35-compatible librashader.so, and
# RETROZ_VIDEO_RUNTIME to a libretroz-video.so.
set -euo pipefail

arch=$(uname -m)
case "$arch" in
    x86_64) RUNTIME_SHA256="2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d" ;;
    aarch64) RUNTIME_SHA256="00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444" ;;
    *) echo "Unsupported AppImage architecture: $arch" >&2; exit 2 ;;
esac
RUNTIME_URL="https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-$arch"
RUNTIME_SOURCE="https://github.com/AppImage/type2-runtime/tree/dd6cebedcbddde9c82f89b011e8e1d40b6e43868"

if [[ $# -ne 4 ]]; then
    sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi
BUILD_DIR=$(realpath "$1")
CORES_DIR=$(realpath "$2")
CORE_LICENSES_DIR=$(realpath "$3")
OUTPUT=$(realpath -m "$4")
SOURCE_DIR=$(realpath "$(dirname "$0")/../..")
HERE="$SOURCE_DIR/packaging/linux"

die() { echo "build-appimage: $*" >&2; exit 1; }
command -v mksquashfs >/dev/null || die "mksquashfs not found (install squashfs-tools)"
[[ -x "$BUILD_DIR/retroz" ]] || die "$BUILD_DIR/retroz not found; build the linux-package preset first"
if [[ "${SKIP_BUNDLED_CORES:-0}" != 1 ]]; then
    compgen -G "$CORES_DIR/*_libretro.so" >/dev/null || die "no cores in $CORES_DIR"
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# --- runtime --------------------------------------------------------------------------------
RUNTIME="${RETROZ_APPIMAGE_RUNTIME:-$WORK/runtime}"
if [[ ! -f "$RUNTIME" ]]; then
    curl -fsSL --retry 3 -o "$RUNTIME" "$RUNTIME_URL"
fi
echo "$RUNTIME_SHA256  $RUNTIME" | sha256sum --check --quiet - \
    || die "AppImage runtime $RUNTIME does not match the pinned SHA-256"

# --- AppDir ---------------------------------------------------------------------------------
APPDIR="$WORK/retroZ.AppDir"
install -Dm755 "$BUILD_DIR/retroz" "$APPDIR/usr/bin/retroz"
strip --strip-unneeded "$APPDIR/usr/bin/retroz"
install -d "$APPDIR/usr/lib/retroz/cores"
if [[ "${SKIP_BUNDLED_CORES:-0}" != 1 ]]; then
    install -m755 "$CORES_DIR"/*_libretro.so "$APPDIR/usr/lib/retroz/cores/"
fi
if [[ -f "$CORES_DIR/fbneo-arcade.txt" ]]; then
    install -Dm644 "$CORES_DIR/fbneo-arcade.txt" "$APPDIR/usr/share/retroz/fbneo-arcade.txt"
fi
if [[ -n "${RETROZ_CORE_CATALOG_DIR:-}" ]]; then
    install -d "$APPDIR/usr/share/retroz"
    install -m644 "$RETROZ_CORE_CATALOG_DIR"/core-catalog.{ini,sig} "$APPDIR/usr/share/retroz/"
    ln -s ../licenses/retroz/cores "$APPDIR/usr/share/retroz/core-licenses"
fi
install -d "$APPDIR/usr/share/retroz/shaders"
cp -R "$SOURCE_DIR/shaders/presets/." "$APPDIR/usr/share/retroz/shaders/"
if [[ -n "${RETROZ_SHADER_RUNTIME:-}" ]]; then
    [[ -f "$RETROZ_SHADER_RUNTIME" ]] || die "shader runtime not found: $RETROZ_SHADER_RUNTIME"
    install -m755 "$RETROZ_SHADER_RUNTIME" "$APPDIR/usr/lib/retroz/librashader.so"
    strip --strip-unneeded "$APPDIR/usr/lib/retroz/librashader.so"
fi
if [[ -n "${RETROZ_VIDEO_RUNTIME:-}" ]]; then
    [[ -f "$RETROZ_VIDEO_RUNTIME" ]] || die "video runtime not found: $RETROZ_VIDEO_RUNTIME"
    install -m755 "$RETROZ_VIDEO_RUNTIME" "$APPDIR/usr/lib/retroz/libretroz-video.so"
fi

install -Dm644 "$HERE/retroz.desktop" "$APPDIR/usr/share/applications/retroz.desktop"
install -Dm644 "$HERE/retroz.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/retroz.png"
cp "$HERE/retroz.desktop" "$HERE/retroz.png" "$APPDIR/"
ln -s retroz.png "$APPDIR/.DirIcon"
ln -s usr/bin/retroz "$APPDIR/AppRun"

LICENSES="$APPDIR/usr/share/licenses/retroz"
install -Dm644 "$SOURCE_DIR/LICENSE" "$LICENSES/LICENSE"
install -Dm644 "$SOURCE_DIR/third_party/appimage-runtime/LICENSE" "$LICENSES/third-party/AppImage-runtime.txt"
install -Dm644 "$SOURCE_DIR/assets/zsnes/PROVENANCE.md" "$LICENSES/ZSNES-PROVENANCE.md"
install -Dm644 "$SOURCE_DIR/third_party/miniz/LICENSE" "$LICENSES/third-party/miniz.txt"
install -Dm644 "$SOURCE_DIR/third_party/libchdr/LICENSE.txt" "$LICENSES/third-party/libchdr.txt"
install -Dm644 "$SOURCE_DIR/third_party/pugixml/LICENSE.md" "$LICENSES/third-party/pugixml.txt"
for dep in lzma zlib zstd; do
    install -Dm644 "$SOURCE_DIR/third_party/libchdr/deps/$dep/LICENSE" "$LICENSES/third-party/$dep.txt"
done
install -Dm644 "$SOURCE_DIR/third_party/snes-ntsc/COPYING.LGPL-2.1" "$LICENSES/third-party/snes_ntsc.txt"
install -Dm644 "$SOURCE_DIR/third_party/stb/LICENSE" "$LICENSES/third-party/stb.txt"
install -Dm644 "$SOURCE_DIR/assets/fonts/plex-sans/LICENSE.txt" "$LICENSES/third-party/IBM-Plex-Sans-OFL.txt"
install -Dm644 "$SOURCE_DIR/assets/fonts/xcalibur-inter/LICENSE.txt" "$LICENSES/third-party/Inter-OFL.txt"
SDL_LICENSE=$(find "$BUILD_DIR/_deps" -maxdepth 2 -name LICENSE.txt -path '*sdl3-src*' -print -quit 2>/dev/null || true)
[[ -n "$SDL_LICENSE" ]] || die "SDL3 license not found under $BUILD_DIR/_deps (is SDL3 built in?)"
install -Dm644 "$SDL_LICENSE" "$LICENSES/third-party/SDL3.txt"
install -Dm644 "$SOURCE_DIR/third_party/librashader/librashader.h" \
    "$LICENSES/third-party/librashader-header.h"
if [[ -n "${RETROZ_SHADER_RUNTIME:-}" ]]; then
    install -Dm644 "$SOURCE_DIR/third_party/librashader/LICENSE.MPL-2.0" \
        "$LICENSES/third-party/librashader-MPL-2.0.txt"
    install -Dm644 "$SOURCE_DIR/third_party/librashader/README.md" \
        "$LICENSES/third-party/librashader-source.md"
fi
if [[ -n "${RETROZ_VIDEO_RUNTIME:-}" ]]; then
    install -Dm644 "$SOURCE_DIR/third_party/ffmpeg/COPYING.LGPL-2.1" \
        "$LICENSES/third-party/FFmpeg-LGPL-2.1.txt"
    install -Dm644 "$SOURCE_DIR/third_party/ffmpeg/README.md" \
        "$LICENSES/third-party/FFmpeg-source.md"
    install -Dm644 "$SOURCE_DIR/tools/build-video-runtime.sh" "$LICENSES/third-party/FFmpeg-build.sh"
fi
install -d "$LICENSES/cores"
install -m644 "$CORE_LICENSES_DIR"/* "$LICENSES/cores/"
audit_args=(--layout linux --sdl-source "$(dirname "$SDL_LICENSE")" --appimage-source "$RUNTIME_SOURCE")
if [[ "${SKIP_BUNDLED_CORES:-0}" == 1 ]]; then audit_args+=(--core-free); fi
python3 "$SOURCE_DIR/tools/audit-package.py" "$APPDIR" "${audit_args[@]}"

# --- squashfs + runtime ---------------------------------------------------------------------
mksquashfs "$APPDIR" "$WORK/image.squashfs" -root-owned -noappend -no-progress -quiet \
    -comp zstd -Xcompression-level 19 -mkfs-time 0 -all-time 0 >/dev/null
mkdir -p "$(dirname "$OUTPUT")"
cat "$RUNTIME" "$WORK/image.squashfs" > "$OUTPUT"
chmod 755 "$OUTPUT"
echo "build-appimage: wrote $OUTPUT ($(du -h "$OUTPUT" | cut -f1))"
