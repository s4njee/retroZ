#!/usr/bin/env bash
# Build the optional GPL-compatible MPL-2.0 librashader OpenGL shared library for Linux.
# Run on your oldest deployment distribution when packaging. The regular retroZ build
# does not use this script or need Rust.
set -euo pipefail
output=$(realpath -m "${1:?usage: build-shader-runtime.sh OUTPUT_DIR [CACHE_DIR]}")
cache=$(realpath -m "${2:-build/librashader}")
version=0.12.0
archive="$cache/librashader-$version.tar.gz"
sha=4bf8cf2489d00848dcabbf2163204093776082da4217d5a5db45e4cbf335cedf
mkdir -p "$cache" "$output"
if [[ ! -f "$archive" ]]; then
    curl -fsSL --retry 3 -o "$archive.tmp" \
        "https://codeload.github.com/SnowflakePowered/librashader/tar.gz/refs/tags/librashader-v$version"
    mv "$archive.tmp" "$archive"
fi
echo "$sha  $archive" | sha256sum --check --quiet
tar -xzf "$archive" -C "$cache"
src="$cache/librashader-librashader-v$version"
export CARGO_TARGET_DIR="$cache/target"
cargo build --manifest-path "$src/Cargo.toml" --locked --release -p librashader-capi \
    --no-default-features --features runtime-opengl
install -m755 -D "$CARGO_TARGET_DIR/release/liblibrashader_capi.so" "$output/librashader.so"
