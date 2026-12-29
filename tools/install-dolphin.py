#!/usr/bin/env python3
"""Installs GameCube and Wii support (Dolphin's libretro core) for retroZ, from a checkout.

    python3 tools/install-dolphin.py              fetch, build and install for this user
    python3 tools/install-dolphin.py --check      is the installed core the checkout's pin?
    python3 tools/install-dolphin.py --uninstall  remove what it installed
    python3 tools/install-dolphin.py --fetch-only fetch the pinned source, nothing else
    python3 tools/install-dolphin.py --no-fetch   build from source fetched earlier, without
                                                  writing to the checkout (a read-only mount,
                                                  as in the packaging container)

It fetches the Dolphin source pinned in cores/dolphin/dolphin.lock.json (a shallow submodule
and the Externals in cores/dolphin/externals.txt), builds the core with Dolphin's own CMake and
cores/dolphin/options.cmake, and installs it with Dolphin's data where retroZ looks for cores:

    Linux    ~/.local/share/retroZ/retroZ/cores     ($XDG_DATA_HOME is honoured)
    Windows  %APPDATA%\\retroZ\\retroZ\\cores
    macOS    ~/Library/Application Support/retroZ/retroZ/cores

    dolphin_libretro.so (.dll, .dylib)   the core
    dolphin-emu/Sys/                     Dolphin's data
    dolphin_libretro.json                what was installed, from which pin

It needs git, CMake 3.25+, Ninja and a supported C++ compiler. On Windows it
requires MSVC 19.51.36252 or later and Windows SDK 10.0.22621 or later. The
default Visual Studio 2026 generator requires CMake 4.2+ instead of Ninja.
After `git pull` moves the pin, run it again.
See docs/dolphin-plan.md (E12.3) and cores/dolphin/UPDATING.md.
"""

import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUBMODULE = "cores/dolphin/source"
SOURCE = ROOT / SUBMODULE
LOCK = ROOT / "cores" / "dolphin" / "dolphin.lock.json"
EXTERNALS = ROOT / "cores" / "dolphin" / "externals.txt"
OPTIONS = ROOT / "cores" / "dolphin" / "options.cmake"
STAMP = "dolphin_libretro.json"
TARGET = "dolphin_libretro"
SYS_FONT = Path("dolphin-emu", "Sys", "GC", "font_western.bin")

WINDOWS = sys.platform == "win32"
MACOS = sys.platform == "darwin"
CORE_FILE = TARGET + (".dll" if WINDOWS else ".dylib" if MACOS else ".so")
# Externals only some platforms need, on top of externals.txt.
PLATFORM_EXTERNALS = ["Externals/wil"] if WINDOWS else []
# What the fork's LIBRETRO option turns off, and options.cmake must keep off.
MUST_BE_OFF = ["ENABLE_QT", "ENABLE_NOGUI", "ENABLE_TESTS", "ENABLE_CLI_TOOL", "ENABLE_ANALYTICS",
               "ENABLE_AUTOUPDATE", "USE_DISCORD_PRESENCE", "USE_RETRO_ACHIEVEMENTS", "USE_UPNP",
               "ENABLE_LLVM", "ENCODE_FRAMEDUMPS", "ENABLE_EVDEV", "USE_MGBA"]
# Headers a Linux build needs, by distribution family (os-release ID or ID_LIKE).
LINUX_PACKAGES = {
    "debian": "sudo apt install build-essential cmake ninja-build pkg-config libgl-dev "
              "libudev-dev",
    "fedora": "sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config "
              "mesa-libGL-devel systemd-devel",
    "arch": "sudo pacman -S --needed base-devel cmake ninja pkgconf libglvnd systemd-libs",
}


class Failure(Exception):
    pass


def run(cmd, cwd=ROOT, capture=False):
    result = subprocess.run(cmd, cwd=cwd, capture_output=capture, text=True)
    if result.returncode != 0:
        detail = f"\n{result.stderr.strip()}" if capture and result.stderr else ""
        raise Failure(f"{' '.join(str(c) for c in cmd)} failed{detail}")
    return result.stdout.strip() if capture else ""


def user_cores_dir():
    """retroZ's user core folder (SDL_GetPrefPath("retroZ", "retroZ") + "cores")."""
    if WINDOWS:
        base = Path(os.environ.get("APPDATA", Path.home() / "AppData" / "Roaming"))
    elif MACOS:
        base = Path.home() / "Library" / "Application Support"
    else:
        base = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share")
    return base / "retroZ" / "retroZ" / "cores"


def read_lock():
    if not LOCK.exists():
        raise Failure(f"{LOCK.relative_to(ROOT)} is missing; is this a retroZ checkout?")
    return json.loads(LOCK.read_text(encoding="utf-8"))


def externals():
    paths = []
    for line in EXTERNALS.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            paths.append(line)
    return paths + PLATFORM_EXTERNALS


# --- Checking the tools ---------------------------------------------------------------------

def linux_hint():
    try:
        info = Path("/etc/os-release").read_text(encoding="utf-8")
    except OSError:
        return None
    ids = " ".join(re.findall(r'^(?:ID|ID_LIKE)="?([^"\n]*)"?', info, re.MULTILINE)).split()
    for family in ("arch", "fedora", "debian"):
        if family in ids or (family == "debian" and "ubuntu" in ids):
            return LINUX_PACKAGES[family]
    return None


def check_tools(generator):
    missing = []
    if not shutil.which("git"):
        missing.append("git")
    cmake = shutil.which("cmake")
    needed = (3, 25) if generator == "Ninja" else (4, 2)
    wanted = "CMake {}.{} or later".format(*needed)
    if not cmake:
        missing.append(wanted)
    else:
        version = re.search(r"(\d+)\.(\d+)", run([cmake, "--version"], capture=True))
        cmake_version = tuple(map(int, version.groups())) if version else (0, 0)
        if cmake_version < needed:
            found = version.group(0) if version else "unknown version"
            missing.append(f"{wanted} (found {found})")
    if generator == "Ninja" and not shutil.which("ninja"):
        missing.append("Ninja")
    if WINDOWS and generator == "Ninja" and not shutil.which("cl"):
        missing.append("x64 MSVC 19.51.36252 or later on PATH")
    if missing:
        hint = linux_hint() if sys.platform.startswith("linux") else None
        if MACOS:
            hint = "xcode-select --install; brew install cmake ninja"
        lines = [f"  - {m}" for m in missing]
        if hint:
            lines.append(f"To install them: {hint}")
        if WINDOWS:
            lines.append("On Windows use Visual Studio 2026 with the x64 C++ workload.")
        raise Failure("these are needed first:\n" + "\n".join(lines))


# --- Fetching the source --------------------------------------------------------------------

def verify_fetched(lock):
    """Checks the source is already there, at the pin, without writing to the checkout."""
    if not (SOURCE / ".git").exists():
        raise Failure(f"{SUBMODULE} hasn't been fetched: run tools/install-dolphin.py "
                      "--fetch-only first")
    head = run(["git", "rev-parse", "HEAD"], cwd=SOURCE, capture=True)
    if head != lock["commit"]:
        raise Failure(f"{SUBMODULE} is at {head[:12]}, not the pinned {lock['commit'][:12]}")
    empty = [p for p in externals() if not (SOURCE / p).is_dir() or not any((SOURCE / p).iterdir())]
    if empty:
        raise Failure("these Externals haven't been fetched: " + ", ".join(empty) +
                      " (tools/install-dolphin.py --fetch-only)")
    print(f"Using the fetched Dolphin {lock['tag']} ({lock['commit'][:12]}).")


def fetch(lock):
    print(f"Fetching Dolphin {lock['tag']} ({lock['commit'][:12]})...")
    run(["git", "submodule", "update", "--init", "--depth", "1", "--", SUBMODULE])
    head = run(["git", "rev-parse", "HEAD"], cwd=SOURCE, capture=True)
    if head != lock["commit"]:
        raise Failure(f"{SUBMODULE} is at {head[:12]}, not the pinned {lock['commit'][:12]}. "
                      "If you moved it on purpose, run tools/update-dolphin.py; otherwise "
                      f"`git submodule update -- {SUBMODULE}`.")
    paths = externals()
    print(f"Fetching {len(paths)} of Dolphin's bundled libraries (shallow)...")
    run(["git", "submodule", "update", "--init", "--depth", "1", "--", *paths], cwd=SOURCE)


# --- Building -------------------------------------------------------------------------------

def configure(build_dir, build_type, arch, generator):
    cmd = ["cmake", "-S", str(SOURCE), "-B", str(build_dir), "-C", str(OPTIONS),
           f"-DCMAKE_BUILD_TYPE={build_type}", "-G", generator]
    if WINDOWS:
        cmd.append("-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>")
        if generator == "Ninja":
            cmd += ["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl",
                    f"-DCMAKE_TRY_COMPILE_CONFIGURATION={build_type}"]
        else:
            cmd += ["-A", "x64"]
        # MSBuild can drop empty Git config values from the custom command's
        # environment. Read the real checkout metadata before it starts.
        revision = run(["git", "rev-parse", "HEAD"], cwd=SOURCE, capture=True)
        description = run(["git", "describe", "--always", "--dirty"], cwd=SOURCE, capture=True)
        branch = run(["git", "rev-parse", "--abbrev-ref", "HEAD"], cwd=SOURCE, capture=True)
        cmd += ["-DCMAKE_DISABLE_FIND_PACKAGE_Git=ON",
                f"-DDOLPHIN_WC_REVISION={revision}",
                f"-DDOLPHIN_WC_DESCRIBE={description}",
                f"-DDOLPHIN_WC_BRANCH={branch}"]
    if MACOS:
        if arch:
            cmd.append(f"-DCMAKE_OSX_ARCHITECTURES={arch}")
        # Bundled curl's link-only probe finds pipe2 in the macOS 27 SDK even when
        # targeting older macOS. Use curl's pipe() fallback and clear any cached hit.
        cmd.append("-DHAVE_PIPE2:INTERNAL=0")
    if shutil.which("ccache"):
        cmd += ["-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"]
    print("Configuring...")
    log = build_dir / "configure.log"
    build_dir.mkdir(parents=True, exist_ok=True)
    with open(log, "w", encoding="utf-8") as out:
        if subprocess.run(cmd, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT).returncode != 0:
            tail = "".join(log.read_text(encoding="utf-8", errors="replace").splitlines(True)[-25:])
            hint = linux_hint() if sys.platform.startswith("linux") else None
            raise Failure(f"configuring Dolphin failed (full log: {log}):\n{tail}" +
                          (f"\nMissing headers? On this system: {hint}" if hint else ""))
    cache = (build_dir / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    on = [name for name in MUST_BE_OFF
          if re.search(rf"^{name}:BOOL=(ON|TRUE|1)$", cache, re.MULTILINE)]
    if on:
        raise Failure(f"these must be off for retroZ's core but are on: {', '.join(on)}")


def build(build_dir, build_type, jobs):
    print(f"Building {TARGET} ({build_type}); the first build takes a while...")
    start = time.monotonic()
    cmd = ["cmake", "--build", str(build_dir), "--target", TARGET, "--config", build_type]
    if jobs:
        cmd += ["--parallel", str(jobs)]
    else:
        cmd.append("--parallel")
    run(cmd)
    minutes, seconds = divmod(int(time.monotonic() - start), 60)
    print(f"Built in {minutes}m{seconds:02d}s.")
    found = sorted(build_dir.rglob(CORE_FILE))
    if not found:
        raise Failure(f"the build finished but {CORE_FILE} isn't in {build_dir}")
    return found[0]


# --- Installing -----------------------------------------------------------------------------

def install(core, dest, lock, build_type):
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(core, dest / CORE_FILE)
    sys_dest = dest / "dolphin-emu" / "Sys"
    if sys_dest.exists():
        shutil.rmtree(sys_dest)
    shutil.copytree(SOURCE / "Data" / "Sys", sys_dest)
    stamp = {
        "comment": "Installed by retroZ's tools/install-dolphin.py.",
        "tag": lock["tag"],
        "commit": lock["commit"],
        "core_sha256": file_sha256(dest / CORE_FILE),
        "build_type": build_type,
        "installed": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        "files": [CORE_FILE, "dolphin-emu/Sys", STAMP],
    }
    (dest / STAMP).write_text(json.dumps(stamp, indent=2) + "\n", encoding="utf-8")
    print(f"Installed Dolphin {lock['tag']} in {dest}:")
    print(f"  {CORE_FILE}, dolphin-emu/Sys and {STAMP}")


def file_sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def read_stamp(dest):
    path = dest / STAMP
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else None


def check(dest):
    lock = read_lock()
    stamp = read_stamp(dest)
    if not stamp:
        print(f"Dolphin isn't installed in {dest}.")
        return 1
    if stamp.get("commit") != lock["commit"]:
        print(f"The installed Dolphin ({stamp.get('tag')}, {stamp.get('commit', '')[:12]}) isn't "
              f"this checkout's ({lock['tag']}, {lock['commit'][:12]}): run "
              "tools/install-dolphin.py again.")
        return 1
    for path in (Path(CORE_FILE), SYS_FONT):
        if not (dest / path).is_file():
            print(f"Dolphin is incomplete in {dest}. Reinstall it to restore {path}.")
            return 1
    expected_hash = stamp.get("core_sha256")
    if expected_hash and file_sha256(dest / CORE_FILE) != expected_hash:
        print(f"{dest / CORE_FILE} has changed since installation. Reinstall Dolphin.")
        return 1
    print(f"Dolphin {lock['tag']} is installed in {dest} and matches this checkout.")
    return 0


def uninstall(dest):
    stamp = read_stamp(dest)
    if not stamp:
        print(f"Nothing to remove: {dest / STAMP} isn't there.")
        return
    for name in stamp.get("files", []):
        # Only the files the stamp lists, and only inside the folder.
        path = (dest / name).resolve()
        if dest.resolve() not in path.parents:
            continue
        if path.is_dir():
            shutil.rmtree(path)
        elif path.exists():
            path.unlink()
    parent = dest / "dolphin-emu"
    if parent.is_dir() and not any(parent.iterdir()):
        parent.rmdir()
    print(f"Removed Dolphin {stamp.get('tag')} from {dest}.")


def main():
    parser = argparse.ArgumentParser(
        description="Install GameCube and Wii support (Dolphin) for retroZ from a checkout.",
        epilog="See docs/dolphin-plan.md (E12.3).")
    parser.add_argument("--install-to", metavar="DIR", type=Path,
                        help=f"install here instead of {user_cores_dir()}")
    parser.add_argument("--build-type", default="Release",
                        choices=["Release", "RelWithDebInfo", "Debug"])
    parser.add_argument("--jobs", type=int, help="parallel build jobs (default: all cores)")
    parser.add_argument("--arch", choices=["arm64", "x86_64"],
                        help="macOS: the architecture to build (default: this machine's)")
    parser.add_argument("--build-dir", type=Path,
                        help="where to build (default: build/dolphin/<build type>)")
    parser.add_argument("--check", action="store_true",
                        help="say whether the installed core matches this checkout")
    parser.add_argument("--uninstall", action="store_true", help="remove what was installed")
    parser.add_argument("--fetch-only", action="store_true",
                        help="fetch the pinned source and stop")
    parser.add_argument("--no-fetch", action="store_true",
                        help="build from source fetched earlier, without writing to the checkout")
    parser.add_argument("--ninja", action="store_true",
                        help="Windows: build with Ninja in an x64 MSVC developer shell")
    args = parser.parse_args()
    dest = args.install_to or user_cores_dir()
    try:
        if args.check:
            return check(dest)
        if args.uninstall:
            uninstall(dest)
            return 0
        if args.fetch_only:
            if not shutil.which("git"):
                raise Failure("git is needed")
            fetch(read_lock())
            return 0
        build_dir = args.build_dir or ROOT / "build" / "dolphin" / (
            args.build_type + (f"-{args.arch}" if args.arch else ""))
        generator = "Visual Studio 18 2026" if WINDOWS and not args.ninja else "Ninja"
        check_tools(generator)
        lock = read_lock()
        if args.no_fetch:
            verify_fetched(lock)
        else:
            fetch(lock)
        configure(build_dir, args.build_type, args.arch, generator)
        core = build(build_dir, args.build_type, args.jobs)
        install(core, dest, lock, args.build_type)
        print("Open a GameCube or Wii game in retroZ to play it.")
    except Failure as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130
    return 0


if __name__ == "__main__":
    sys.exit(main())
