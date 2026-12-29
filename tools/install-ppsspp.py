#!/usr/bin/env python3
"""Build and install the checkout's pinned PPSSPP libretro core with its assets."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
SUBMODULE = "cores/ppsspp/source"
SOURCE = ROOT / SUBMODULE
MACOS = sys.platform == "darwin"
WINDOWS = sys.platform == "win32"
CORE = "ppsspp_libretro" + (".dll" if WINDOWS else ".dylib" if MACOS else ".so")


def run(*args, capture=False):
    return subprocess.run(args, cwd=ROOT, check=True, text=True,
                          stdout=subprocess.PIPE if capture else None).stdout


def user_cores():
    if WINDOWS:
        base = Path(os.environ.get("APPDATA") or Path.home() / "AppData/Roaming")
    elif MACOS:
        base = Path.home() / "Library/Application Support"
    else:
        base = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    return base / "retroZ" / "retroZ" / "cores"


def install(build, destination, commit):
    core = build / "lib" / CORE
    if not core.is_file():
        raise ValueError(f"could not find the built core at {core}")
    assets = SOURCE / "assets"
    if not (assets / "compat.ini").is_file() or not (assets / "flash0/font").is_dir():
        raise ValueError(f"PPSSPP assets are incomplete at {assets}")
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".ppsspp-install-", dir=destination) as scratch:
        stage = Path(scratch) / "stage"
        backup = Path(scratch) / "backup"
        stage.mkdir()
        backup.mkdir()
        shutil.copy2(core, stage / CORE)
        shutil.copytree(assets, stage / "PPSSPP", ignore=shutil.ignore_patterns(".git", "debugger"))
        stamp = "ppsspp_libretro.json"
        (stage / stamp).write_text(json.dumps({"commit": commit}, indent=2) + "\n", encoding="utf-8")
        old = []
        installed = []
        try:
            for name in ("PPSSPP", stamp, CORE):
                target = destination / name
                if target.is_symlink() or (target.exists() and
                                           (target.is_dir() != (name == "PPSSPP"))):
                    raise ValueError(f"not replacing unexpected filesystem entry {target}")
                if target.exists():
                    target.rename(backup / name)
                    old.append(name)
                (stage / name).rename(target)
                installed.append(name)
        except (OSError, ValueError):
            for name in reversed(installed):
                (destination / name).rename(stage / name)
            for name in reversed(old):
                (backup / name).rename(destination / name)
            raise
    return destination / CORE


def positive_int(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fetch-only", action="store_true", help="fetch the pinned source and stop")
    parser.add_argument("--jobs", type=positive_int, help="maximum parallel build jobs")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/ppsspp-core")
    parser.add_argument("--install-to", type=Path, default=user_cores(), metavar="CORE_DIR")
    args = parser.parse_args()
    if not args.fetch_only and not (sys.platform.startswith("linux") or MACOS or WINDOWS):
        parser.error("source builds are supported on Linux, macOS and Windows")
    try:
        for tool in (("git",) if args.fetch_only else ("git", "cmake", "ninja")):
            if not shutil.which(tool):
                raise ValueError(f"{tool} is required and was not found on PATH")
        if WINDOWS and not args.fetch_only:
            if not shutil.which("cl") or os.environ.get("VSCMD_ARG_TGT_ARCH", "x64") != "x64":
                raise ValueError("run this command in an x64 Native Tools Command Prompt for Visual Studio")
        run("git", "submodule", "update", "--init", "--checkout", "--depth", "1", "--", SUBMODULE)
        subprocess.run(["git", "-C", SOURCE, "submodule", "update", "--init", "--recursive",
                        "--checkout", "--depth", "1", "--jobs", "8"], check=True)
        commit = run("git", "-C", SOURCE, "rev-parse", "HEAD", capture=True).strip()
        print(f"PPSSPP source is ready ({commit[:12]}).", flush=True)
        if args.fetch_only:
            return 0
        build = args.build_dir.expanduser().resolve()
        options = ["-DLIBRETRO=ON", "-DUSE_DISCORD=OFF", "-DUSE_MINIUPNPC=OFF",
                   "-DUSE_SYSTEM_LIBPNG=OFF"]
        if MACOS:
            # Don't try to discover the bundled SDL framework for a libretro build.
            options.append("-DUSE_SYSTEM_LIBSDL2=ON")
        if WINDOWS:
            options.extend(["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl",
                            "-DCMAKE_DISABLE_FIND_PACKAGE_ZLIB=ON",
                            f"-DCMAKE_PROJECT_PPSSPP_INCLUDE={SOURCE.parent / 'windows.cmake'}",
                            f"-DCMAKE_RUNTIME_OUTPUT_DIRECTORY={build / 'lib'}"])
        run("cmake", "-S", SOURCE, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            *options)
        # Upstream's version generator expects .git to be a directory, but Git submodules
        # have a .git file. Supply the version using the generator's opt-out macro.
        version = run("git", "-C", SOURCE, "describe", "--tags", "--always", capture=True).strip()
        generated = build / "git-version.cpp"
        version_source = (f"const char *PPSSPP_GIT_VERSION = {json.dumps(version)};\n"
                          "#define PPSSPP_GIT_VERSION_NO_UPDATE 1\n")
        if not generated.exists() or generated.read_text(encoding="utf-8") != version_source:
            generated.write_text(version_source, encoding="utf-8")
        jobs = ["--parallel", str(args.jobs)] if args.jobs else []
        run("cmake", "--build", build, "--target", "ppsspp_libretro", *jobs)
        core = install(build, args.install_to.expanduser().resolve(), commit)
        print(f"Installed {core} and matching assets.")
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"PPSSPP installer: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
