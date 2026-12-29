#!/usr/bin/env bash
# Build, test and package retroZ for Apple Silicon Macs: retroZ.app with its cores and shader
# runtime, in a .zip. This is what the CI release job runs; it works the same on any such Mac:
#
#   packaging/macos/package.sh OUT_DIR
#
# Writes OUT_DIR/$APP_ZIP_NAME (default retroZ-macos-arm64.zip); its working files go beside it.
# Needs Xcode's command line tools, CMake, Ninja, Python 3 and Rust. SKIP_SHADER_RUNTIME=1 does
# without Rust and the shader runtime.
#
# See docs/packaging.md for Developer ID signing and notarization of stable builds.
set -euo pipefail

if [[ $(uname -sm) != "Darwin arm64" || $# != 1 ]]; then
    echo "Usage on an Apple Silicon Mac: $0 OUT_DIR" >&2
    exit 2
fi
mkdir -p "$1"
out=$(cd "$1" && pwd)
name=${APP_ZIP_NAME:-retroZ-macos-arm64.zip}
cd "$(dirname "$0")/../.."

# Prepare the signed catalog before compiling its verification key into the app.
stage=$(mktemp -d "$out/stage.XXXXXX")
python3 tools/fetch-cores.py --platform macos-arm64 --cache "$out/cache" \
    --out "$stage/cores" --licenses "$stage/core-licenses" --catalog "$stage/catalog"
cmake --preset macos-release -B "$out/build" -DRETROZ_FETCH_SDL3=ON \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DRETROZ_WARNINGS_AS_ERRORS=ON \
    -DRETROZ_CORE_CATALOG_KEY="$stage/catalog/public.der"
cmake --build "$out/build"
ctest --test-dir "$out/build" --output-on-failure
python3 tools/make-test-roms.py "$stage/test-roms"
RETROZ_CORES_DIR="$stage/cores" RETROZ_SEGA_TEST_ROMS="$stage/test-roms" \
    RETROZ_MOVIE_TEST_ROMS="$stage/test-roms" \
    RETROZ_PCE_TEST_ROMS="$stage/test-roms" RETROZ_CLASSIC_TEST_ROMS="$stage/test-roms" \
    RETROZ_SNES_ADDON_TEST_ROMS="$stage/test-roms" RETROZ_SATURN_TEST_ROMS="$stage/test-roms" \
    "$out/build/tests/retroz_tests" -tc='bundled cores*'

export RETROZ_CORE_CATALOG_DIR="$stage/catalog" RETROZ_CORE_LICENSES_DIR="$stage/core-licenses"
export RETROZ_ARCADE_LIST="$stage/cores/fbneo-arcade.txt"
if [[ "${SKIP_BUNDLED_CORES:-0}" != 1 ]]; then
    export RETROZ_CORES_DIR="$stage/cores"
else
    unset RETROZ_CORES_DIR
fi
if [[ "${SKIP_SHADER_RUNTIME:-0}" != 1 ]]; then
    tools/build-shader-runtime.sh "$out/shader" "$out/shader-build"
    export RETROZ_SHADER_RUNTIME="$out/shader/librashader.dylib"
fi
packaging/macos/build-app.sh "$out/build" "$stage/retroZ.app"

# The .zip is what a player gets, so that is what is tested. ditto keeps the signature intact.
ditto -c -k --keepParent "$stage/retroZ.app" "$stage/$name"
if [[ -n "${RETROZ_NOTARY_PROFILE:-}" ]]; then
    notary_args=(--keychain-profile "$RETROZ_NOTARY_PROFILE")
    if [[ -n "${RETROZ_SIGN_KEYCHAIN:-}" ]]; then
        notary_args+=(--keychain "$RETROZ_SIGN_KEYCHAIN")
    fi
    xcrun notarytool submit "$stage/$name" "${notary_args[@]}" --wait
    xcrun stapler staple "$stage/retroZ.app"
    xcrun stapler validate "$stage/retroZ.app"
    spctl --assess --type execute "$stage/retroZ.app"
    ditto -c -k --keepParent "$stage/retroZ.app" "$stage/notarized-$name"
    mv -f "$stage/notarized-$name" "$stage/$name"
fi
ditto -x -k "$stage/$name" "$stage/unpacked"
RETROZ_SMOKE_CORES=$((1 - ${SKIP_BUNDLED_CORES:-0})) \
    RETROZ_SMOKE_SHADER=$((1 - ${SKIP_SHADER_RUNTIME:-0})) \
    packaging/macos/smoke-test.sh "$stage/unpacked/retroZ.app"
mv -f "$stage/$name" "$out/$name"
echo "Built $out/$name"
