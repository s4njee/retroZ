#!/usr/bin/env bash
# Checks that a retroZ AppImage starts and runs its bundled cores on this machine.
#
#   packaging/linux/smoke-test.sh retroZ-x86_64.AppImage
#
# Runs each tiny test ROM from tools/make-test-roms.py headless for 120 frames and checks the
# core came from inside the AppImage. Uses --appimage-extract-and-run, so FUSE is not needed
# (containers have none). Config and saves go to a temporary XDG_DATA_HOME. With a display
# (DISPLAY or WAYLAND_DISPLAY set), it also opens the GUI window for 60 frames.
# Set RETROZ_SMOKE_SHADER=1 when this AppImage includes the optional shader runtime, and
# RETROZ_SMOKE_VIDEO=1 when it includes retroz-video. On ARM64, with a display, it also
# verifies that both dynamic recompilers are present and boots N64 with its dynarec.
set -euo pipefail

APPIMAGE=$(realpath "$1")
SOURCE_DIR=$(realpath "$(dirname "$0")/../..")
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
export XDG_DATA_HOME="$WORK/data" APPIMAGE_EXTRACT_AND_RUN=1 TMPDIR="$WORK"

python3 "$SOURCE_DIR/tools/make-test-roms.py" "$WORK/roms"

"$APPIMAGE" --version

status=0
if [[ "${RETROZ_SMOKE_CORES:-1}" == 1 ]]; then
    for boot in 'sega-cd.cue:bios_CD_U.bin (USA)' 'pce-cd.cue:syscard3.pce (CD)'; do
        rom=${boot%%:*}
        if "$APPIMAGE" --headless --frames 1 "$WORK/roms/$rom" >"$WORK/bios.log" 2>&1 ||
            ! grep -Fq "${boot#*:}" "$WORK/bios.log"; then
            echo "FAIL $rom BIOS check" >&2
            cat "$WORK/bios.log" >&2
            status=1
        fi
    done
    data="$XDG_DATA_HOME/retroZ/retroZ"
    mkdir -p "$data/system"
    cp "$WORK/roms/sega-cd-system/bios_CD_U.bin" "$WORK/roms/pce-cd-system/syscard3.pce" \
        "$data/system/"
    cp "$WORK/roms/snes-addon-system/"* "$data/system/"
    printf '[super_game_boy]\ngame0 = %s\n' "$WORK/roms/sgb-loop.gb" > "$data/retroz.cfg"
    for rom in loop.sfc loop.nes loop.gb loop.gba loop.nds loop.md loop.sms loop.gg loop.32x \
        sega-cd.cue loop.pce loop.sgx pce-cd.cue loop.ngp loop.ngc loop.ws loop.wsc loop.vb \
        loop.a26 loop.a78 loop.lnx sufami-a.st loop.bs sgb-loop.gb; do
        case "$rom" in
            loop.md|loop.sms|loop.gg|sega-cd.cue) core=genesis_plus_gx ;;
            loop.32x) core=picodrive ;;
            loop.pce|loop.sgx|pce-cd.cue) core=mednafen_pce ;;
            loop.ngp|loop.ngc) core=mednafen_ngp ;;
            loop.ws|loop.wsc) core=mednafen_wswan ;;
            loop.vb) core=mednafen_vb ;;
            loop.a26) core=stella ;;
            loop.a78) core=prosystem ;;
            loop.lnx) core=handy ;;
            sufami-a.st|loop.bs) core=snes9x ;;
            sgb-loop.gb) core=bsnes ;;
            *) core='[a-z0-9_]+' ;;
        esac
        log="$WORK/${rom}.log"
        if ! "$APPIMAGE" --headless --frames 120 --verbose "$WORK/roms/$rom" >"$log" 2>&1; then
            echo "FAIL $rom: retroZ exited with an error" >&2
            cat "$log" >&2
            status=1
        elif grep -q "Error screen initialized" "$log"; then
            # melonDS DS loads a ROM it can't run and shows an error screen instead.
            echo "FAIL $rom: the core showed its error screen" >&2
            cat "$log" >&2
            status=1
        elif ! grep -E "Core: .*/usr/lib/retroz/cores/${core}_libretro\.so" "$log"; then
            echo "FAIL $rom: the core was not loaded from the AppImage" >&2
            cat "$log" >&2
            status=1
        else
            echo "ok   $rom"
        fi
    done

    cp "$WORK/roms/saturn-system/"*.bin "$data/system/"
    printf '\n[core beetle saturn]\nbeetle_saturn_cart = Backup Memory\n' >> "$data/retroz.cfg"
    log="$WORK/saturn.log"
    if timeout 90 "$APPIMAGE" --headless --frames 120 --hash --verbose "$WORK/roms/saturn.m3u" >"$log" 2>&1 &&
        grep -qx 'frames: 120' "$log" &&
        [[ ( -s "$data/saves/saturn/saturn.bkr" || -s "$data/saves/saturn/saturn.srm" ) &&
            -s "$data/saves/saturn/saturn.bcr" ]]; then
        echo 'ok   saturn.m3u (internal and cartridge backup RAM)'
    else
        echo 'FAIL saturn.m3u' >&2
        tail -25 "$log" >&2
        status=1
    fi

    if [[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]]; then
        log="$WORK/dreamcast.log"
        if timeout 90 "$APPIMAGE" --frames 120 --hash --verbose "$WORK/roms/dreamcast.gdi" >"$log" 2>&1 &&
            grep -Fq 'Hardware rendering: OpenGL' "$log" && grep -qx 'frames: 120' "$log" &&
            compgen -G "$data/saves/dreamcast/*.A1.bin" >/dev/null; then
            echo 'ok   dreamcast.gdi (OpenGL and per-game VMU)'
        else
            echo 'FAIL dreamcast.gdi' >&2
            tail -25 "$log" >&2
            status=1
        fi
    fi

    if [[ $(uname -m) == aarch64 && -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]]; then
        log="$WORK/loop.z64.log"
        if timeout 90 "$APPIMAGE" --frames 120 --hash --verbose "$WORK/roms/loop.z64" >"$log" 2>&1 &&
            grep -Fq 'Starting R4300 emulator: Dynamic Recompiler' "$log" &&
            grep -qx 'frames: 120' "$log"; then
            echo 'ok   loop.z64 (ARM64 dynarec)'
        else
            echo 'FAIL loop.z64 ARM64 dynarec' >&2
            tail -25 "$log" >&2
            status=1
        fi
    fi
else
    (cd "$WORK" && "$APPIMAGE" --appimage-extract >/dev/null)
    if [[ -n $(find "$WORK/squashfs-root" -iname '*_libretro.so' -print -quit) ]]; then
        echo "FAIL core-free AppImage contains a libretro library" >&2
        status=1
    fi
fi

if [[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]]; then
    if "$APPIMAGE" --frames 60 --verbose >"$WORK/gui.log" 2>&1; then
        echo "ok   GUI window"
    else
        echo "FAIL GUI window" >&2
        cat "$WORK/gui.log" >&2
        status=1
    fi
fi

if [[ "${RETROZ_SMOKE_VIDEO:-0}" == 1 ]]; then
    if grep -E "Videos: .*/usr/lib/retroz/libretroz-video\.so \(" "$WORK/gui.log"; then
        echo "ok   bundled video runtime"
    else
        echo "FAIL bundled video runtime" >&2
        cat "$WORK/gui.log" >&2
        status=1
    fi
fi

if [[ "${RETROZ_SMOKE_SHADER:-0}" == 1 && "${RETROZ_SMOKE_CORES:-1}" == 1 ]]; then
    mkdir -p "$XDG_DATA_HOME/retroZ/retroZ"
    printf '[video]\nshader_preset = %s\n' "$SOURCE_DIR/tests/data/slang/test.slangp" \
        >"$XDG_DATA_HOME/retroZ/retroZ/retroz.cfg"
    log="$WORK/shader.log"
    if "$APPIMAGE" --frames 30 --verbose "$WORK/roms/loop.sfc" >"$log" 2>&1 &&
        grep -Fq "Loaded shader preset" "$log" && ! grep -Fq "Shader preset:" "$log"; then
        echo "ok   bundled shader runtime"
    else
        echo "FAIL bundled shader runtime" >&2
        cat "$log" >&2
        status=1
    fi
fi
exit $status
