#!/usr/bin/env bash
# Make a locally signed app from a macOS build linked with static SDL3. RETROZ_SHADER_RUNTIME and
# RETROZ_VIDEO_RUNTIME can point to the optional libraries for shader presets and for videos.
#
# RETROZ_CORES_DIR can point to a folder of cores to bundle, with their licenses in
# RETROZ_CORE_LICENSES_DIR (tools/fetch-cores.py writes both).
set -euo pipefail
identity=${RETROZ_SIGN_IDENTITY:--}
sign_args=(--force --sign "$identity")
if [[ "$identity" != - ]]; then
    sign_args+=(--timestamp)
    if [[ -n "${RETROZ_SIGN_KEYCHAIN:-}" ]]; then
        sign_args+=(--keychain "$RETROZ_SIGN_KEYCHAIN")
    fi
fi


if [[ $(uname -s) != Darwin || $# != 2 || $2 != *.app ]]; then
    echo "Usage on macOS: $0 BUILD_DIR OUTPUT.app" >&2
    exit 2
fi

repo=$(cd "$(dirname "$0")/../.." && pwd)
build=$1
app=$2
binary="$build/retroz"
sdl_license="$build/_deps/sdl3-src/LICENSE.txt"
if [[ ! -x "$binary" || ! -f "$sdl_license" ]]; then
    echo "Build retroZ first with -DRETROZ_FETCH_SDL3=ON." >&2
    exit 1
fi
if [[ -e "$app" || -L "$app" ]]; then
    echo "Output already exists: $app" >&2
    exit 1
fi

parent=$(dirname "$app")
mkdir -p "$parent"
stage=$(mktemp -d "$parent/.retroz-staging.XXXXXX")
trap 'rm -rf "$stage"' EXIT
bundle="$stage/retroZ.app"
contents="$bundle/Contents"
iconset="$stage/retroZ.iconset"
icon="$repo/assets/retroz-icon.png"
mkdir -p "$contents/MacOS" "$contents/Resources" "$iconset"
install -m 755 "$binary" "$contents/MacOS/retroz"
install -m 644 "$repo/LICENSE" "$contents/Resources/LICENSE.txt"
install -m 644 "$repo/assets/zsnes/PROVENANCE.md" "$contents/Resources/ZSNES-PROVENANCE.md"
install -m 644 "$sdl_license" "$contents/Resources/SDL-LICENSE.txt"
install -m 644 "$repo/third_party/miniz/LICENSE" "$contents/Resources/miniz-LICENSE.txt"
install -m 644 "$repo/third_party/libchdr/LICENSE.txt" "$contents/Resources/libchdr-LICENSE.txt"
for dep in lzma zlib zstd; do
    install -m 644 "$repo/third_party/libchdr/deps/$dep/LICENSE" \
        "$contents/Resources/$dep-LICENSE.txt"
done
install -m 644 "$repo/third_party/pugixml/LICENSE.md" "$contents/Resources/pugixml-LICENSE.txt"
install -m 644 "$repo/third_party/snes-ntsc/COPYING.LGPL-2.1" "$contents/Resources/snes_ntsc-LICENSE.txt"
install -m 644 "$repo/third_party/stb/LICENSE" "$contents/Resources/stb-LICENSE.txt"
install -m 644 "$repo/assets/fonts/plex-sans/LICENSE.txt" "$contents/Resources/IBM-Plex-Sans-OFL.txt"
install -m 644 "$repo/assets/fonts/xcalibur-inter/LICENSE.txt" "$contents/Resources/Inter-OFL.txt"
mkdir -p "$contents/Resources/shaders"
cp -R "$repo/shaders/presets/." "$contents/Resources/shaders/"
install -m 644 "$repo/third_party/librashader/librashader.h" "$contents/Resources/librashader-header.h"
if [[ -n "${RETROZ_SHADER_RUNTIME:-}" ]]; then
    mkdir -p "$contents/Frameworks"
    install -m 755 "$RETROZ_SHADER_RUNTIME" "$contents/Frameworks/librashader.dylib"
    codesign "${sign_args[@]}" "$contents/Frameworks/librashader.dylib"
    install -m 644 "$repo/third_party/librashader/LICENSE.MPL-2.0" \
        "$contents/Resources/librashader-MPL-2.0.txt"
    install -m 644 "$repo/third_party/librashader/README.md" \
        "$contents/Resources/librashader-source.md"
fi
if [[ -n "${RETROZ_VIDEO_RUNTIME:-}" ]]; then
    mkdir -p "$contents/Frameworks"
    install -m 755 "$RETROZ_VIDEO_RUNTIME" "$contents/Frameworks/libretroz-video.dylib"
    codesign "${sign_args[@]}" "$contents/Frameworks/libretroz-video.dylib"
    install -m 644 "$repo/third_party/ffmpeg/COPYING.LGPL-2.1" "$contents/Resources/FFmpeg-LGPL-2.1.txt"
    install -m 644 "$repo/third_party/ffmpeg/README.md" "$contents/Resources/FFmpeg-source.md"
    install -m 644 "$repo/tools/build-video-runtime.sh" "$contents/Resources/FFmpeg-build.sh"
fi
if [[ -n "${RETROZ_CORES_DIR:-}" ]]; then
    mkdir -p "$contents/PlugIns/cores"
    for core in "$RETROZ_CORES_DIR"/*_libretro.dylib; do
        install -m 755 "$core" "$contents/PlugIns/cores/"
        codesign "${sign_args[@]}" "$contents/PlugIns/cores/$(basename "$core")"
    done
fi
if [[ -n "${RETROZ_CORE_LICENSES_DIR:-}" ]]; then
    mkdir -p "$contents/Resources/core-licenses"
    install -m 644 "$RETROZ_CORE_LICENSES_DIR/"* "$contents/Resources/core-licenses/"
elif [[ -n "${RETROZ_CORES_DIR:-}" ]]; then
    echo "The cores need their licenses." >&2
    exit 1
fi
if [[ -n "${RETROZ_CORE_CATALOG_DIR:-}" ]]; then
    install -m 644 "$RETROZ_CORE_CATALOG_DIR"/core-catalog.{ini,sig} "$contents/Resources/"
fi
if [[ -f "${RETROZ_ARCADE_LIST:-}" ]]; then
    install -m 644 "$RETROZ_ARCADE_LIST" "$contents/Resources/"
fi
audit_args=(--layout macos --sdl-source "$(dirname "$sdl_license")")
if [[ "${SKIP_BUNDLED_CORES:-0}" == 1 ]]; then audit_args+=(--core-free); fi
python3 "$repo/tools/audit-package.py" "$bundle" "${audit_args[@]}"
version=$("$binary" --version | awk 'NR == 1 {print $2}')
minimum=$(xcrun vtool -show-build "$binary" | awk '/minos/ && !seen++ {print $2}')
python3 - "$contents/Info.plist" "$version" "$minimum" <<'PY'
import plistlib
import sys
from pathlib import Path

output, version, minimum = sys.argv[1:]
Path(output).write_bytes(plistlib.dumps(dict(
    CFBundleExecutable="retroz", CFBundleIdentifier="io.github.s4njee.retroz",
    CFBundleName="retroZ", CFBundleDisplayName="retroZ", CFBundlePackageType="APPL",
    CFBundleShortVersionString=version, CFBundleVersion=version, CFBundleIconFile="retroZ",
    LSMinimumSystemVersion=minimum, NSHighResolutionCapable=True,
    # macOS ends an app that opens the microphone without this. Shown when it asks the player.
    NSMicrophoneUsageDescription="Games that listen to a microphone, such as some "
    "Nintendo DS games, hear you through it.")))
PY

for side in 16 32 128 256 512; do
    sips -z "$side" "$side" "$icon" \
        --out "$iconset/icon_${side}x${side}.png" >/dev/null
    double=$((side * 2))
    sips -z "$double" "$double" "$icon" \
        --out "$iconset/icon_${side}x${side}@2x.png" >/dev/null
done
iconutil -c icns "$iconset" -o "$contents/Resources/retroZ.icns"
plutil -lint "$contents/Info.plist"
codesign "${sign_args[@]}" --options runtime \
    --entitlements "$repo/packaging/macos/entitlements.plist" "$bundle"
codesign --verify --deep --strict "$bundle"
mv "$bundle" "$app"
printf 'Built %s\n' "$app"
