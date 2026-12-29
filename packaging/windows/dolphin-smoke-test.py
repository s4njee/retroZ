"""Boot the generated GameCube and Wii programs using a Windows Dolphin install."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
LOCK = ROOT / "cores/dolphin/dolphin.lock.json"
SYSTEM = Path("dolphin-emu/Sys")


def smoke(binary, cores, logs, commit, renderer):
    core = cores / "dolphin_libretro.dll"
    font = SYSTEM / "GC/font_western.bin"
    assets = cores / font
    if not core.is_file() or not assets.is_file():
        raise ValueError(f"Dolphin's DLL or Sys assets are missing in {cores}")
    receipt = json.loads((cores / "dolphin_libretro.json").read_text(encoding="utf-8"))
    if receipt.get("commit") != commit:
        raise ValueError(f"The installed Dolphin does not match the checkout's pin {commit}")

    logs.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.setdefault("SDL_AUDIO_DRIVER", "dummy")
    with tempfile.TemporaryDirectory(prefix="retroz-dolphin-smoke-") as scratch:
        work = Path(scratch)
        roms = work / "GameCube and Wii \u96ea"
        subprocess.run([sys.executable, ROOT / "tools/make-test-roms.py", roms], check=True)
        for filename, mode in (("loop.dol", "GameCube"), ("wii-loop.elf", "Wii")):
            game = roms / filename
            profile = work / (mode + " player data")
            profile.mkdir()
            (profile / "retroz.cfg").write_text(
                f"[paths]\ncores={cores}\n[options]\npause_in_background=0\n"
                f"[core dolphin-emu]\nretroz_renderer={renderer}\n", encoding="utf-8"
            )
            log = logs / (mode.lower() + ".log")
            with log.open("wb") as transcript:
                result = subprocess.run(
                    [binary, "--data-dir", profile, "--verbose", "--frames", "300", game],
                    cwd=work, env=env, stdout=transcript, stderr=subprocess.STDOUT, timeout=120,
                )
            text = log.read_text(encoding="utf-8", errors="replace").replace("\\", "/")
            required = (f"({core.as_posix()})", f"SCM Git revision: {commit}",
                        f"Starting core = {mode} mode", f"Booting from executable: {game.as_posix()}",
                        f"Hardware rendering: {renderer}", "Copied dolphin_libretro's data",
                        "Ran 300 frames", "Shutting down")
            missing = [marker for marker in required if marker.casefold() not in text.casefold()]
            mirrored = profile / "system" / font
            if result.returncode or missing or not mirrored.is_file():
                raise ValueError(f"{mode}: exit {result.returncode}, missing {missing}; see {log}")
            if mirrored.read_bytes() != assets.read_bytes():
                raise ValueError(f"{mode}: mirrored Sys assets differ from {cores}; see {log}")
            print(f"Passed {mode}: 300 frames with {renderer} and matching Sys assets ({log})", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retroz", type=Path, help="path to retroz.exe")
    parser.add_argument("core_dir", type=Path, help="path from install-dolphin.py --install-to")
    parser.add_argument("--logs", type=Path, required=True)
    parser.add_argument("--renderer", choices=("opengl", "vulkan"), default="opengl")
    args = parser.parse_args()
    try:
        lock = json.loads(LOCK.read_text(encoding="utf-8"))
        smoke(args.retroz.resolve(), args.core_dir.resolve(), args.logs.resolve(), lock["commit"],
              args.renderer)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"Dolphin smoke: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
