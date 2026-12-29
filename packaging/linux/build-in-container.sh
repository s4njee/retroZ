#!/usr/bin/env bash
# Builds, tests and packages the retroZ AppImage in a clean Ubuntu 22.04 container, so the
# binary needs no newer glibc than 2.35. CI runs this script; to run it locally:
#
#   docker run --init --rm -v "$PWD:/src:ro" -v "$PWD/build/appimage:/out" -e HOST_UID=$(id -u) \
#       ubuntu:22.04 /src/packaging/linux/build-in-container.sh /out
#
# Output in OUT_DIR: build/ (the linux-package tree), cores/, core-licenses/, cache/ (the
# downloaded core archive) and the AppImage, named $APPIMAGE_NAME (default
# retroZ-x86_64.AppImage). Set SKIP_DEPS=1 if the packages below are already installed.
#
# With WITH_DOLPHIN=1 it also builds the Dolphin core (GameCube and Wii) with GCC 13 and runs a
# GameCube program with it, into dolphin-build/ and dolphin-core/. The source is mounted
# read-only, so fetch Dolphin's source on the host first (python3 tools/install-dolphin.py
# --fetch-only), and give the container more shared memory than Docker's 64 MB default
# (--shm-size=1g): Dolphin keeps emulated RAM there. The core isn't added to the AppImage until
# its licenses are collected (docs/dolphin-plan.md, E12.9).
# WITH_SHADER_RUNTIME=1 builds, tests and bundles the optional Slang runtime. This needs
# Rust, but the ordinary retroZ build and AppImage without the runtime do not.
# WITH_VIDEO_RUNTIME=1 builds, tests and bundles retroz-video, which plays the library's videos.
set -euo pipefail

OUT=$(realpath -m "${1:?usage: build-in-container.sh OUT_DIR}")
SRC=$(realpath "$(dirname "$0")/../..")
arch=$(uname -m)
case "$arch" in
    x86_64) core_platform=linux-x86_64; catalog_args=(--catalog "$OUT/catalog") ;;
    aarch64) core_platform=linux-arm64; catalog_args=() ;;
    *) echo "Unsupported Linux architecture: $arch" >&2; exit 2 ;;
esac
NAME="${APPIMAGE_NAME:-retroZ-$arch.AppImage}"
mkdir -p "$OUT"

if [[ "${SKIP_DEPS:-0}" != 1 ]]; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends \
        ca-certificates curl git openssl python3 python3-pip software-properties-common gpg-agent \
        make ninja-build pkg-config p7zip-full squashfs-tools file xvfb xauth libgl1-mesa-dri \
        libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev \
        libcurl4-openssl-dev libssl-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev \
        libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libdrm-dev libgbm-dev \
        zlib1g-dev libpng-dev libpcap-dev libglib2.0-dev >/dev/null
    # GCC 13 for C++20 <format>; Ubuntu 22.04 ships GCC 11/12. libstdc++ is linked statically.
    add-apt-repository -y ppa:ubuntu-toolchain-r/test >/dev/null
    apt-get install -y -qq --no-install-recommends g++-13 >/dev/null
    if [[ "${WITH_SHADER_RUNTIME:-0}" == 1 ]]; then
        # Build the shader library against the distribution's baseline C++ runtime.
        apt-get install -y -qq --no-install-recommends g++ >/dev/null
    fi
    if [[ "${WITH_VIDEO_RUNTIME:-0}" == 1 ]]; then
        apt-get install -y -qq --no-install-recommends gcc libc6-dev make nasm xz-utils >/dev/null
    fi
    # CMake 3.25+ (22.04 has 3.22).
    python3 -m pip install --quiet --disable-pip-version-check cmake==3.31.6
fi

cd "$SRC"
CC=gcc-13 CXX=g++-13 python3 tools/fetch-cores.py --platform "$core_platform" --cache "$OUT/cache" \
    --out "$OUT/cores" --licenses "$OUT/core-licenses" "${catalog_args[@]}"
catalog_key=""
if [[ "${#catalog_args[@]}" -ne 0 ]]; then
    export RETROZ_CORE_CATALOG_DIR="$OUT/catalog"
    catalog_key="$OUT/catalog/public.der"
fi
cmake --preset linux-package -B "$OUT/build" \
    -DCMAKE_C_COMPILER=gcc-13 -DCMAKE_CXX_COMPILER=g++-13 -DRETROZ_WARNINGS_AS_ERRORS=ON \
    -DRETROZ_CORE_CATALOG_KEY="$catalog_key"
cmake --build "$OUT/build"
xvfb-run -a -s "-screen 0 1280x1024x24" ctest --test-dir "$OUT/build" --output-on-failure

echo "--- retroz needs:"
objdump -p "$OUT/build/retroz" | awk '/NEEDED/ {print "    " $2}'
echo "    glibc $(objdump -T "$OUT/build/retroz" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)"

# Cheat codes and RAM cheats against the bundled cores (tests/unit/test_core_cheats.cpp).
python3 tools/make-test-roms.py "$OUT/test-roms"
if [[ "$arch" == aarch64 ]]; then
    # This core option is defined only when melonDS DS was compiled with its JIT.
    # The DS smoke ROM runs with that option's default (enabled) in a fresh profile.
    grep -aqF 'melonds_jit_enable' "$OUT/cores/melondsds_libretro.so"
fi
RETROZ_CORES_DIR="$OUT/cores" RETROZ_SEGA_TEST_ROMS="$OUT/test-roms" \
    RETROZ_PCE_TEST_ROMS="$OUT/test-roms" RETROZ_CLASSIC_TEST_ROMS="$OUT/test-roms" \
    RETROZ_SNES_ADDON_TEST_ROMS="$OUT/test-roms" RETROZ_SATURN_TEST_ROMS="$OUT/test-roms" \
    RETROZ_MOVIE_TEST_ROMS="$OUT/test-roms" \
    "$OUT/build/tests/retroz_tests" -tc='bundled cores*'
if [[ "${WITH_SHADER_RUNTIME:-0}" == 1 ]]; then
    if ! command -v cargo >/dev/null; then
        export RUSTUP_HOME="$OUT/rustup" CARGO_HOME="$OUT/cargo"
        installer=$(mktemp)
        curl -fsSL --retry 3 -o "$installer" https://sh.rustup.rs
        sh "$installer" -y --no-modify-path --profile minimal --default-toolchain 1.98.0
        rm -f "$installer"
        export PATH="$CARGO_HOME/bin:$PATH"
    fi
    tools/build-shader-runtime.sh "$OUT/slang/shaders" "$OUT/slang-build"
    export RETROZ_SHADER_RUNTIME="$OUT/slang/shaders/librashader.so"
    # Force both compatibility contexts even though llvmpipe usually exposes OpenGL 4.5.
    for gl in 3.3 4.1; do
        RETROZ_TEST_LIBRASHADER_DIR="$OUT/slang" LIBGL_ALWAYS_SOFTWARE=1 MESA_GL_VERSION_OVERRIDE="$gl" \
            xvfb-run -a "$OUT/build/tests/retroz_gl_tests" --test-case='slang*'
    done
fi
if [[ "${WITH_VIDEO_RUNTIME:-0}" == 1 ]]; then
    tools/build-video-runtime.sh "$OUT/video" "$OUT/video-build"
    export RETROZ_VIDEO_RUNTIME="$OUT/video/libretroz-video.so"
    RETROZ_VIDEO_LIBRARY="$RETROZ_VIDEO_RUNTIME" "$OUT/build/tests/retroz_tests" -tc='retroz-video*'
fi
packaging/linux/build-appimage.sh "$OUT/build" "$OUT/cores" "$OUT/core-licenses" "$OUT/$NAME"
RETROZ_SMOKE_CORES=$((1 - ${SKIP_BUNDLED_CORES:-0})) \
    RETROZ_SMOKE_SHADER="${WITH_SHADER_RUNTIME:-0}" RETROZ_SMOKE_VIDEO="${WITH_VIDEO_RUNTIME:-0}" \
    xvfb-run -a -s "-screen 0 1280x1024x24" packaging/linux/smoke-test.sh "$OUT/$NAME"

if [[ "${WITH_DOLPHIN:-0}" == 1 ]]; then
    # git runs here as another user than the one who owns the mounted checkout.
    git config --global --add safe.directory '*'
    CC=gcc-13 CXX=g++-13 python3 tools/install-dolphin.py --no-fetch \
        --build-dir "$OUT/dolphin-build" --install-to "$OUT/dolphin-core"
    echo "--- dolphin_libretro.so needs:"
    objdump -p "$OUT/dolphin-core/dolphin_libretro.so" | awk '/NEEDED/ {print "    " $2}'
    echo "    glibc $(objdump -T "$OUT/dolphin-core/dolphin_libretro.so" |
        grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)"
    xvfb-run -a -s "-screen 0 1280x1024x24" \
        packaging/linux/dolphin-smoke-test.sh "$OUT/build/retroz" "$OUT/dolphin-core"
fi

if [[ -n "${HOST_UID:-}" ]]; then chown -R "$HOST_UID" "$OUT"; fi
