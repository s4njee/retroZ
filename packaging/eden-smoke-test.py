#!/usr/bin/env python3
"""Boot generated Switch homebrew through retroZ and an installed Eden."""

import argparse
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
MARKER = "retroZ Eden smoke: guest booted"
MACOS = sys.platform == "darwin"


def executable(path, name):
    return path / "Contents/MacOS" / name if MACOS and path.suffix == ".app" else path


def read(path):
    return path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""


def signal_group(child, sig):
    # The test runs its own session. Never signal an already-running Eden or retroZ.
    try:
        os.killpg(child.pid, sig)
    except ProcessLookupError:
        pass


def smoke(retroz, eden, timeout, discover=False):
    with tempfile.TemporaryDirectory(prefix="retroz-eden-smoke-") as scratch:
        work = Path(scratch)
        data = work / "data"
        retroz_data = work / "Library/Application Support" if MACOS else data
        config = retroz_data / "retroZ" / "retroZ" / "retroz.cfg"
        config.parent.mkdir(parents=True)
        config.write_text("" if discover else f"[paths]\neden={eden}\n", encoding="utf-8")
        eden_config = work / "config" / "eden" / "qt-config.ini"
        eden_config.parent.mkdir(parents=True)
        # macOS uses MoltenVK. Xvfb on Linux has no Vulkan present queue, so use OpenGL there.
        eden_config.write_text(f"[Renderer]\nbackend\\default=false\nbackend={int(MACOS)}\n"
                               "[Miscellaneous]\nflush_line\\default=false\nflush_line=true\n",
                               encoding="utf-8")
        roms = work / "roms"
        subprocess.run([sys.executable, ROOT / "tools/make-test-roms.py", roms], check=True)
        fixture = roms / "Homebrew é ; smoke.NRO"
        (roms / "loop.nro").rename(fixture)
        env = dict(os.environ, CFFIXED_USER_HOME=str(work),
                   XDG_DATA_HOME=str(data), XDG_CONFIG_HOME=str(work / "config"),
                   XDG_CACHE_HOME=str(work / "cache"), TMPDIR=str(work))
        command = [executable(retroz, "retroz")]
        if retroz.suffix.lower() == ".appimage":
            command.append("--appimage-extract-and-run")
        console = work / "console.log"
        eden_log = data / "eden" / "log" / "eden_log.txt"
        print("If Eden asks for decryption keys, choose No. This homebrew does not use them.",
              flush=True)
        with console.open("wb") as output:
            child = subprocess.Popen([*command, fixture], cwd=work, env=env, stdout=output,
                                     stderr=subprocess.STDOUT, start_new_session=True)
            try:
                deadline = time.monotonic() + timeout
                while time.monotonic() < deadline and child.poll() is None:
                    log = read(console)
                    if "Launched Eden for" in log and MARKER in read(eden_log):
                        mode = "default discovery" if discover else "[paths] eden"
                        print(f"ok   {retroz.name} launched {eden} via {mode}; the guest printed "
                              "its boot marker")
                        return 0
                    if "Eden exited with status" in log or "Eden exited normally" in log:
                        break
                    time.sleep(0.2)
                print(f"FAIL: {fixture.name} did not print its boot marker.\n"
                      f"--- launcher ---\n{read(console)}\n--- Eden ---\n{read(eden_log)}",
                      file=sys.stderr)
                return 1
            finally:
                signal_group(child, signal.SIGTERM)
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    signal_group(child, signal.SIGKILL)
                    child.wait()
                # Eden can outlive retroZ by design, but should not outlive the smoke test.
                signal_group(child, signal.SIGKILL)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retroz", type=Path, help="retroZ binary, AppImage, or app bundle")
    parser.add_argument("eden", type=Path, help="installed Eden executable or app bundle")
    parser.add_argument("--timeout", type=float, default=90, help="seconds to wait for the guest")
    parser.add_argument("--discover", action="store_true",
                        help="test discovery from the installer's default location")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    for path, name in ((args.retroz, "retroz"), (args.eden, "eden")):
        binary = executable(path, name)
        if not binary.is_file() or not os.access(binary, os.X_OK):
            parser.error(f"not an executable: {binary}")
    if args.discover:
        default = Path.home() / ("Applications/eden.app" if MACOS else ".local/bin/eden")
        if executable(args.eden, "eden").resolve() != executable(default, "eden").resolve():
            parser.error(f"--discover requires the default installation at {default}")
    return smoke(args.retroz.resolve(), args.eden.resolve(), args.timeout, args.discover)


if __name__ == "__main__":
    sys.exit(main())
