#!/usr/bin/env bash
# Build the MPL-2.0 librashader runtime on Linux, macOS or Git for Windows.
# On Linux, use the oldest distribution the package targets. This script requires Rust.
set -euo pipefail
output=${1:?usage: build-shader-runtime.sh OUTPUT_DIR [CACHE_DIR]}
cache=${2:-build/librashader}
platform=$(uname -s)
if [[ $platform == MINGW* || $platform == MSYS* ]]; then
    output=$(cygpath -u "$output")
    cache=$(cygpath -u "$cache")
fi
mkdir -p "$cache" "$output"
output=$(cd "$output" && pwd)
cache=$(cd "$cache" && pwd)
version=0.12.0
archive="$cache/librashader-$version.tar.gz"
sha=4bf8cf2489d00848dcabbf2163204093776082da4217d5a5db45e4cbf335cedf
if [[ ! -f "$archive" ]]; then
    curl -fsSL --retry 3 -o "$archive.tmp" \
        "https://codeload.github.com/SnowflakePowered/librashader/tar.gz/refs/tags/librashader-v$version"
    mv "$archive.tmp" "$archive"
fi
sum=(sha256sum)
if [[ $(uname -s) == Darwin ]]; then sum=(shasum -a 256); fi
echo "$sha  $archive" | "${sum[@]}" --check --quiet
tar -xzf "$archive" -C "$cache"
src="$cache/librashader-librashader-v$version"
export CARGO_TARGET_DIR="$cache/target"
case "$platform" in
Darwin)
    library=liblibrashader_capi.dylib
    installed=librashader.dylib
    export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-13.3}
    ;;
MINGW*|MSYS*)
    library=librashader_capi.dll
    installed=librashader.dll
    export RUSTFLAGS="${RUSTFLAGS:+$RUSTFLAGS }-C target-feature=+crt-static"
    ;;
*)
    library=liblibrashader_capi.so
    installed=librashader.so
    ;;
esac
cargo build --manifest-path "$src/Cargo.toml" --locked --release -p librashader-capi \
    --no-default-features --features runtime-opengl,runtime-vulkan
install -m755 "$CARGO_TARGET_DIR/release/$library" "$output/$installed"
# Cargo names a macOS library after the folder it was built in.
if [[ $platform == Darwin ]]; then
    install_name_tool -id @rpath/librashader.dylib "$output/librashader.dylib"
fi
