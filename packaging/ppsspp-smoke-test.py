#!/usr/bin/env python3
"""Verify PPSSPP booted PSP homebrew inside a windowed retroZ session."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MACOS = sys.platform == "darwin"
WINDOWS = sys.platform == "win32"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retroz", type=Path, help="retroZ executable or macOS app")
    parser.add_argument("core_dir", type=Path, help="directory from tools/install-ppsspp.py")
    args = parser.parse_args()
    binary = args.retroz.resolve()
    if MACOS and binary.suffix == ".app":
        binary /= "Contents/MacOS/retroz"
    core_dir = args.core_dir.resolve()
    extension = ".dll" if WINDOWS else ".dylib" if MACOS else ".so"
    core = core_dir / ("ppsspp_libretro" + extension)
    assets = core_dir / "PPSSPP/compat.ini"
    if not binary.is_file() or not os.access(binary, os.X_OK):
        parser.error(f"not an executable: {binary}")
    if not core.is_file() or not assets.is_file():
        parser.error(f"PPSSPP core or its assets are missing from {core_dir}")

    with tempfile.TemporaryDirectory(prefix="retroz-psp-smoke-") as scratch:
        work = Path(scratch)
        config = work / "Player data"
        config.mkdir()
        (config / "retroz.cfg").write_text(f"[paths]\ncores={core_dir}\n", encoding="utf-8")
        fixture = "psp-loop.elf"
        # PPSSPP makes a homebrew ID from the first four characters and a filename checksum.
        # An existing CWCheat file must not be truncated when retroZ loads the game.
        saves = config / "saves/psp"
        fake_id = f"{fixture[:4].upper()}{sum(fixture.encode()):05d}"
        cheat = saves / "Cheats" / f"{fake_id}.ini"
        cheat.parent.mkdir(parents=True)
        cheat_data = f"_S {fake_id}\n_G retroZ smoke test\n"
        cheat.write_text(cheat_data, encoding="utf-8")
        roms = work / "PSP games \u96ea"
        subprocess.run([sys.executable, ROOT / "tools/make-test-roms.py", roms], check=True)
        env = dict(os.environ)
        if WINDOWS:
            env.setdefault("SDL_AUDIO_DRIVER", "dummy")
        result = subprocess.run([binary, "--verbose", "--frames", "120", "--hash",
                                 "--data-dir", config, roms / fixture],
                                env=env, cwd=work, timeout=60,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8",
                                errors="replace")
        log = result.stdout.replace("\\", "/") if WINDOWS else result.stdout
        required = (core.as_posix(), "Hardware rendering: OpenGL", "Copied ppsspp_libretro's data",
                    "/saves/psp/", "stdout: retroZ PSP smoke: guest booted", "\nframes: 120\n")
        missing = [entry for entry in required if entry not in log]
        if result.returncode or missing:
            print(f"FAIL PSP: exit {result.returncode}, missing {missing}\n{result.stdout}", file=sys.stderr)
            return 1
        mirrored = config / "system/PPSSPP/compat.ini"
        if not mirrored.is_file() or mirrored.read_bytes() != assets.read_bytes():
            print("FAIL PSP: retroZ did not copy the installed compatibility data", file=sys.stderr)
            return 1
        if not cheat.is_file() or cheat.read_text(encoding="utf-8") != cheat_data:
            print("FAIL PSP: loading the game changed its CWCheat file", file=sys.stderr)
            return 1
        print("ok   PSP homebrew booted and ran for 120 frames through PPSSPP and OpenGL")
    return 0


if __name__ == "__main__":
    sys.exit(main())
