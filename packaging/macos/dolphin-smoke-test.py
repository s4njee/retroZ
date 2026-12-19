#!/usr/bin/env python3
"""Run generated GameCube and Wii homebrew through the pinned Dolphin core on macOS."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retroz", type=Path, help="retroZ binary or app bundle")
    parser.add_argument("core_dir", type=Path, help="directory from tools/install-dolphin.py")
    args = parser.parse_args()
    if sys.platform != "darwin":
        parser.error("this test requires macOS and a desktop session")
    app = args.retroz.resolve()
    binary = app / "Contents/MacOS/retroz" if app.suffix == ".app" else app
    core_dir = args.core_dir.resolve()
    core = core_dir / "dolphin_libretro.dylib"
    if not os.access(binary, os.X_OK):
        parser.error(f"not an executable: {binary}")
    if not core.is_file() or not (core_dir / "dolphin-emu/Sys").is_dir():
        parser.error(f"not a Dolphin source install: {core_dir}")
    pin = json.loads((ROOT / "cores/dolphin/dolphin.lock.json").read_text())["commit"]

    with tempfile.TemporaryDirectory(prefix="retroz-dolphin-smoke-") as scratch:
        work = Path(scratch)
        roms = work / "roms"
        subprocess.run([sys.executable, ROOT / "tools/make-test-roms.py", roms,
                        "--dolphin-timing-switch"], check=True)
        for system, fixture in (("GameCube", "loop.dol"), ("Wii", "wii-loop.elf")):
            home = work / system
            conf = home / "Library/Application Support/retroZ/retroZ/retroz.cfg"
            conf.parent.mkdir(parents=True)
            conf.write_text(f"[paths]\ncores={core_dir}\n", encoding="utf-8")
            env = dict(os.environ, CFFIXED_USER_HOME=str(home), HOME=str(home))
            try:
                result = subprocess.run(
                    [binary, "--verbose", "--frames", "300", "--hash", "--save-dir",
                     home / "saves", roms / fixture], cwd=home, env=env, timeout=60,
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
            except subprocess.TimeoutExpired:
                print(f"FAIL {system}: retroZ did not exit after 300 frames", file=sys.stderr)
                return 1
            log = result.stdout
            checks = (str(core), f"SCM Git revision: {pin}", "Hardware rendering: OpenGL",
                      "Booting from executable:", f"({system} core dolphin-emu",
                      "\nframes: 300\n")
            missing = [check for check in checks if check not in log]
            if not re.search(r"Pacing: [^\n]*core 119\.8801 fps\).*?"
                             r"Pacing: [^\n]*core 59\.9401 fps\)", log, re.DOTALL):
                missing.append("pacing update from 119.8801 to 59.9401 fps")
            if result.returncode != 0 or missing:
                print(f"FAIL {system}: exit {result.returncode}, missing {missing}\n{log}",
                      file=sys.stderr)
                return 1
            print(f"ok   {system}: {fixture} ran for 300 frames using {core.name} ({pin[:12]})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
