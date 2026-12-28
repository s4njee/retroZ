#!/usr/bin/env bash
# Builds retroZ and makes out/retroZ.app, with the app icon. Run it again after any change: it
# rebuilds only what changed and replaces its last app.
#
#   ./build.sh           build the app
#   ./build.sh --open    and start it
#
# Cores in build/macos-cores/ go into the app. Any others are found in retroZ's data folder.
set -euo pipefail

if [[ $(uname -s) != Darwin ]]; then
    echo "This makes the macOS app. For Linux and Windows, see README.md, Building from source." >&2
    exit 2
fi
open_app=false
case ${1:-} in
"") ;;
--open) open_app=true ;;
*)
    echo "Usage: $0 [--open]" >&2
    exit 2
    ;;
esac

cd "$(dirname "$0")"
build=build/macos-release
app=out/retroZ.app
identifier=io.github.s4njee.retroz

if [[ -e $app ]] &&
    [[ $(plutil -extract CFBundleIdentifier raw "$app/Contents/Info.plist" 2>/dev/null) != "$identifier" ]]; then
    echo "$PWD/$app isn't an app this script made. Move it away first." >&2
    exit 1
fi

cmake --preset macos-release -DRETROZ_FETCH_SDL3=ON -DCMAKE_OSX_ARCHITECTURES="$(uname -m)"
cmake --build "$build" --target retroz
# What plays the library's videos. Takes a minute the first time, with FFmpeg's source to fetch;
# without it the library shows pictures.
if tools/build-video-runtime.sh build/retroz-video/lib; then
    export RETROZ_VIDEO_RUNTIME=$PWD/build/retroz-video/lib/libretroz-video.dylib
else
    echo "retroz-video couldn't be built: this app shows pictures instead of videos." >&2
fi

mkdir -p out
stage=$(mktemp -d out/.build.XXXXXX)
trap 'rm -rf "$stage"' EXIT
packaging/macos/build-app.sh "$build" "$stage/retroZ.app"

shopt -s nullglob
cores=(build/macos-cores/*_libretro.dylib)
if ((${#cores[@]})); then
    plugins="$stage/retroZ.app/Contents/PlugIns/cores"
    mkdir -p "$plugins"
    for core in "${cores[@]}"; do
        install -m 755 "$core" "$plugins/"
        codesign --force --sign - "$plugins/$(basename "$core")"
    done
    if [[ -f build/macos-cores/sources.sha256.txt ]]; then
        install -m 644 build/macos-cores/sources.sha256.txt \
            "$stage/retroZ.app/Contents/Resources/Core-Sources.txt"
    fi
    codesign --force --sign - "$stage/retroZ.app"
    codesign --verify --deep --strict "$stage/retroZ.app"
fi

if [[ -e $app ]]; then mv "$app" "$stage/last.app"; fi
mv "$stage/retroZ.app" "$app"
echo "Ready: $PWD/$app (${#cores[@]} cores included)"
if $open_app; then open "$app"; fi
