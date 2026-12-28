#!/usr/bin/env bash
# Builds retroz-video, the optional library that plays the videos in retroZ's library: FFmpeg with
# only its MP4 reader and its H.264, AAC and MP3 decoders, and src/library/RetrozVideo.c around it.
#
#   tools/build-video-runtime.sh OUTPUT_DIR [CACHE_DIR]
#
# Linux, macOS, and Windows in an MSYS2 MinGW shell. It needs a C compiler, make, curl and, for
# x86 processors, nasm: without nasm, videos take several times as much processor time there. Run
# it on the oldest system the result is for. To build for Windows on Linux, set
# RETROZ_VIDEO_CROSS=x86_64-w64-mingw32. On a Mac, RETROZ_VIDEO_ARCHS="arm64 x86_64" makes a
# universal library.
#
# FFmpeg stays under LGPL-2.1-or-later: never add --enable-gpl, --enable-version3 or
# --enable-nonfree. third_party/ffmpeg/README.md says what comes with it.
set -euo pipefail

version=9.1
sha=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
minimum_macos=${MACOSX_DEPLOYMENT_TARGET:-13.3}

[[ $# -ge 1 ]] || { sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
repo=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$1" "${2:-$repo/build/retroz-video}"
output=$(cd "$1" && pwd)
cache=$(cd "${2:-$repo/build/retroz-video}" && pwd)
cross=${RETROZ_VIDEO_CROSS:-}

case "${cross:-$(uname -s)}" in
*mingw* | MINGW* | MSYS*) system=windows name=retroz-video.dll ;;
Darwin) system=macos name=libretroz-video.dylib ;;
Linux) system=linux name=libretroz-video.so ;;
*) echo "build-video-runtime: unknown system" >&2; exit 2 ;;
esac

# What it was built from: built again only when that changes.
if command -v sha256sum >/dev/null; then hash() { sha256sum "$@"; }; else hash() { shasum -a 256 "$@"; }; fi
stamp=$({ hash < "$0"; hash < "$repo/src/library/RetrozVideo.c"; hash < "$repo/src/library/RetrozVideo.h"
    echo "$system $cross ${RETROZ_VIDEO_ARCHS:-} $minimum_macos"; } | hash | cut -d' ' -f1)
if [[ -f $output/$name && $(cat "$output/$name.stamp" 2>/dev/null) == "$stamp" ]]; then
    echo "Up to date: $output/$name"
    exit 0
fi

archive=$cache/ffmpeg-$version.tar.xz
if [[ ! -f $archive ]]; then
    curl -fsSL --retry 3 -o "$archive.tmp" "https://ffmpeg.org/releases/ffmpeg-$version.tar.xz"
    mv "$archive.tmp" "$archive"
fi
[[ $(hash < "$archive" | cut -d' ' -f1) == "$sha" ]] || {
    echo "build-video-runtime: $archive doesn't match its checksum. Delete it to download it again." >&2
    exit 1
}
source=$cache/ffmpeg-$version
[[ -f $source/.unpacked ]] || { tar -xJf "$archive" -C "$cache" && touch "$source/.unpacked"; }

jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu)

# build ARCH: makes $cache/ARCH/$name. ARCH is "native" unless it is for a Mac.
build() {
    local arch=$1 dir=$cache/$system-$1 cc=${CC:-cc} strip=${STRIP:-strip}
    local flags=() link=() target=$1
    if [[ $system == macos ]]; then
        flags+=(--arch="$arch" --cc="clang -arch $arch" --target-os=darwin
            --extra-cflags="-mmacosx-version-min=$minimum_macos"
            --extra-ldflags="-mmacosx-version-min=$minimum_macos")
        [[ $arch == "$(uname -m)" ]] || flags+=(--enable-cross-compile)
        cc="clang -arch $arch -mmacosx-version-min=$minimum_macos"
    elif [[ -n $cross ]]; then
        flags+=(--enable-cross-compile --cross-prefix="$cross-" --arch="${cross%%-*}" --target-os=mingw32)
        cc=$cross-gcc strip=$cross-strip target=${cross%%-*}
    fi
    [[ $target != native ]] || target=$(uname -m)
    if [[ $target == x86_64 ]] && ! command -v nasm >/dev/null; then
        echo "build-video-runtime: nasm isn't installed, so videos will take more processor time" >&2
        flags+=(--disable-x86asm)
    fi
    rm -rf "$dir"
    mkdir -p "$dir"
    (
        cd "$dir"
        "$source/configure" --prefix="$dir/out" --enable-static --disable-shared --enable-pic \
            --disable-everything --disable-autodetect --disable-programs --disable-doc \
            --disable-network --disable-debug --disable-avdevice --disable-avfilter \
            --disable-swscale --disable-swresample \
            --enable-protocol=file --enable-demuxer=mov \
            --enable-decoder=h264,aac,mp3 --enable-parser=h264,aac,mpegaudio \
            ${flags[@]+"${flags[@]}"} > configure.log 2>&1 || { tail -20 configure.log >&2; exit 1; }
        grep -q '^License: LGPL version 2.1 or later' configure.log || {
            echo "build-video-runtime: FFmpeg isn't under LGPL 2.1 with these options" >&2
            exit 1
        }
        make -j"$jobs" install > make.log 2>&1 || { tail -20 make.log >&2; exit 1; }
        case $system in
        macos) link=(-dynamiclib -install_name "@rpath/$name" -Wl,-dead_strip
            -Wl,-exported_symbol,'_rzv_*') ;;
        linux) link=(-shared -fPIC -Wl,--gc-sections -Wl,--exclude-libs,ALL -Wl,-Bsymbolic
            -Wl,-z,relro,-z,now -Wl,--no-undefined) ;;
        windows) link=(-shared -static-libgcc -Wl,--gc-sections) ;;
        esac
        # shellcheck disable=SC2086 # cc may have options
        $cc -std=c11 -O2 -Wall -Wextra -Werror -fvisibility=hidden -DRZV_FFMPEG_VERSION="\"$version\"" \
            -isystem out/include "$repo/src/library/RetrozVideo.c" "${link[@]}" \
            out/lib/libavformat.a out/lib/libavcodec.a out/lib/libavutil.a \
            $([[ $system == windows ]] && echo "-lbcrypt -Wl,-Bstatic -lpthread" || echo "-lm -lpthread") \
            -o "$name"
        if [[ $system == macos ]]; then strip -x "$name"; else $strip --strip-unneeded "$name"; fi
    )
}

if [[ $system == macos ]]; then
    slices=()
    for arch in ${RETROZ_VIDEO_ARCHS:-$(uname -m)}; do
        build "$arch"
        slices+=("$cache/$system-$arch/$name")
    done
    lipo -create "${slices[@]}" -output "$output/$name"
    codesign --force --sign - "$output/$name" 2>/dev/null
else
    build "${cross:-native}"
    cp "$cache/$system-${cross:-native}/$name" "$output/$name"
fi
echo "$stamp" > "$output/$name.stamp"
echo "Ready: $output/$name ($(wc -c < "$output/$name" | tr -d ' ') bytes)"
