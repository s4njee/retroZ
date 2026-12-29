#!/usr/bin/env bash
# Check that a packaged retroZ.app runs and finds its bundled cores.
#
#   packaging/macos/smoke-test.sh retroZ.app
#
# Runs a tiny generated ROM for each core headless for 120 frames and checks that the core came from
# inside the app, then opens the GUI window for 60 frames. Settings and saves go to a new temporary
# folder. Set RETROZ_SMOKE_SHADER=1 when the app includes the optional shader runtime.
set -euo pipefail

app=$(cd "$1" && pwd)
source_dir=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
export HOME="$work/home" CFFIXED_USER_HOME="$work/home"
data="$HOME/Library/Application Support/retroZ/retroZ"
mkdir -p "$data/system"

codesign --verify --deep --strict "$app"
python3 "$source_dir/tools/make-test-roms.py" "$work/roms" >/dev/null
if [[ -d "$work/roms/sega-cd-system" ]]; then cp "$work/roms/sega-cd-system/"* "$data/system/"; fi
cp "$work/roms/pce-cd-system/syscard3.pce" "$data/system/"
cp "$work/roms/snes-addon-system/"* "$data/system/"
printf '[super_game_boy]\ngame0 = %s\n' "$work/roms/sgb-loop.gb" > "$data/retroz.cfg"
retroz="$app/Contents/MacOS/retroz"
"$retroz" --version

status=0
fail() {
    echo "FAIL $1" >&2
    cat "$2" >&2
    status=1
}
log="$work/log"
if [[ "${RETROZ_SMOKE_CORES:-1}" == 1 ]]; then
    for test in snes9x:loop.sfc mesen:loop.nes gambatte:loop.gb mgba:loop.gba melondsds:loop.nds \
        genesis_plus_gx:loop.md genesis_plus_gx:loop.sms genesis_plus_gx:loop.gg \
        genesis_plus_gx:sega-cd.cue picodrive:loop.32x \
        mednafen_pce:loop.pce mednafen_pce:loop.sgx mednafen_pce:pce-cd.cue \
        mednafen_ngp:loop.ngp mednafen_ngp:loop.ngc mednafen_wswan:loop.ws mednafen_wswan:loop.wsc \
        mednafen_vb:loop.vb stella:loop.a26 prosystem:loop.a78 handy:loop.lnx \
        snes9x:sufami-a.st snes9x:loop.bs bsnes:sgb-loop.gb; do
        core="$app/Contents/PlugIns/cores/${test%%:*}_libretro.dylib"
        rom=${test#*:}
        if [[ ! -f "$core" ]]; then
            echo "     $rom: ${test%%:*} isn't in this app"
        elif ! "$retroz" --headless --frames 120 --verbose "$work/roms/$rom" >"$log" 2>&1; then
            fail "$rom: retroZ exited with an error" "$log"
        elif grep -q "melonDS DS (Error)" "$log"; then
            fail "$rom: the core showed its error screen" "$log"
        elif ! grep -Fq "($core)" "$log"; then
            fail "$rom: the core was not loaded from the app" "$log"
        else
            echo "ok   $rom"
        fi
    done
    # These two need a BIOS or a graphics card, so only see that they are there and signed.
    for core in swanstation mupen64plus_next; do
        codesign --verify "$app/Contents/PlugIns/cores/${core}_libretro.dylib"
        echo "ok   $core is there"
    done

fi

if "$retroz" --frames 60 --verbose >"$log" 2>&1; then
    echo "ok   GUI window"
else
    fail "GUI window" "$log"
fi
if [[ "${RETROZ_SMOKE_SHADER:-0}" == 1 && "${RETROZ_SMOKE_CORES:-1}" == 1 ]]; then
    printf '[video]\nshader_preset = %s\n' "$source_dir/tests/data/slang/test.slangp" \
        >"$data/retroz.cfg"
    if "$retroz" --frames 30 --verbose "$work/roms/loop.sfc" >"$log" 2>&1 &&
        grep -Fq "Loaded shader preset" "$log" && ! grep -Fq "Shader preset:" "$log"; then
        echo "ok   bundled shader runtime"
    else
        fail "bundled shader runtime" "$log"
    fi
fi
exit $status
