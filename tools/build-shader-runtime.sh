#!/usr/bin/env bash
# Build the optional GPL-compatible MPL-2.0 librashader shared library for Linux or
# macOS. On Linux, run it on your oldest deployment distribution when packaging. The regular retroZ build
# does not use this script or need Rust.
set -euo pipefail
output=${1:?usage: build-shader-runtime.sh OUTPUT_DIR [CACHE_DIR]}
cache=${2:-build/librashader}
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
extension=so
if [[ $(uname -s) == Darwin ]]; then
    extension=dylib
    export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-13.3}
fi
cargo build --manifest-path "$src/Cargo.toml" --locked --release -p librashader-capi \
    --no-default-features --features runtime-opengl,runtime-vulkan
install -m755 "$CARGO_TARGET_DIR/release/liblibrashader_capi.$extension" \
    "$output/librashader.$extension"
# Cargo names a macOS library after the folder it was built in.
if [[ $extension == dylib ]]; then
    install_name_tool -id @rpath/librashader.dylib "$output/librashader.dylib"
fi
