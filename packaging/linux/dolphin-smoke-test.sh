#!/usr/bin/env bash
# Checks that retroZ runs the Dolphin core tools/install-dolphin.py installed.
#
#   packaging/linux/dolphin-smoke-test.sh RETROZ CORE_DIR
#
# RETROZ is a retroz binary, CORE_DIR the folder install-dolphin.py installed into (with
# dolphin_libretro.so, dolphin-emu/Sys and dolphin_libretro.json). Runs loop.dol, the GameCube
# program tools/make-test-roms.py writes, for 300 frames with the core's OpenGL renderer, and
# checks the core started from CORE_DIR with its data. Needs a display: run it under xvfb-run
# (or with SDL_VIDEO_DRIVER=offscreen). Dolphin keeps emulated RAM in shared memory, so a
# container needs more than Docker's default 64 MB /dev/shm (docker run --shm-size=1g).
set -euo pipefail

RETROZ=$(realpath "$1")
CORE_DIR=$(realpath "$2")
SOURCE_DIR=$(realpath "$(dirname "$0")/../..")
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
export XDG_DATA_HOME="$WORK/data" XDG_CONFIG_HOME="$WORK/config" TMPDIR="$WORK"

python3 "$SOURCE_DIR/tools/make-test-roms.py" "$WORK/roms" >/dev/null
log="$WORK/dolphin.log"
fail() {
    echo "FAIL loop.dol: $1" >&2
    cat "$log" >&2
    exit 1
}

if ! "$RETROZ" --frames 300 --verbose --core "$CORE_DIR/dolphin_libretro.so" \
        "$WORK/roms/loop.dol" >"$log" 2>&1; then
    fail "retroZ exited with an error"
fi
grep -qE "Core: dolphin-emu .*\($CORE_DIR/dolphin_libretro\.so\)" "$log" ||
    fail "the core wasn't loaded from $CORE_DIR"
grep -q "Copied dolphin_libretro's data" "$log" || fail "Dolphin's Sys wasn't copied"
grep -q "Hardware rendering: OpenGL" "$log" || fail "no OpenGL hardware rendering"
grep -q "Ran 300 frames" "$log" || fail "it didn't run 300 frames"
if grep -qE "not found: .*/Sys/|Sys folder" "$log"; then fail "Dolphin couldn't find its data"; fi
echo "ok   loop.dol ($(grep -o 'SCM Git revision: [0-9a-f]*' "$log" | head -1))"
