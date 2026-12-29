#!/usr/bin/env python3
"""Install the standalone Eden emulator for a retroZ checkout."""

import argparse
import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "eden"
DEPS = "https://git.eden-emu.dev/eden-emu/eden/src/branch/master/docs/Deps.md"
WINDOWS_ASSET = "Eden-Windows-v0.2.1-amd64-msvc-standard.zip"
WINDOWS_URL = f"https://stable.eden-emu.dev/v0.2.1/{WINDOWS_ASSET}"
WINDOWS_SHA256 = "ff498e5da9630216926ac3cbe9fb493b14930665c728a40a8f5b59507fdd7ebf"


def run(*cmd, capture=False, env=None):
    return subprocess.run(cmd, cwd=ROOT, check=True, text=True, env=env,
                          stdout=subprocess.PIPE if capture else None).stdout


def require_tool(tool, minimum=None):
    if not shutil.which(tool):
        raise ValueError(f"{tool} is required and was not found on PATH")
    if minimum:
        match = re.search(r"(\d+)\.(\d+)", run(tool, "--version", capture=True))
        if not match or tuple(map(int, match.groups())) < minimum:
            version = ".".join(map(str, minimum))
            raise ValueError(f"{tool} {version} or newer is required")


def positive_int(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def macos_build_options():
    require_tool("brew")
    llvm = Path(run("brew", "--prefix", "llvm", capture=True).strip()) / "bin"
    qtbase = Path(run("brew", "--prefix", "qtbase", capture=True).strip())
    qtcharts = Path(run("brew", "--prefix", "qtcharts", capture=True).strip())
    for tool in ("clang", "clang++", "clang-scan-deps"):
        if not (llvm / tool).is_file():
            raise ValueError("Homebrew LLVM is required on macOS (brew install llvm lld)")
    qt_config = qtbase / "lib/cmake/Qt6/Qt6Config.cmake"
    if not qt_config.is_file() or not (qtcharts / "lib/cmake/Qt6Charts/Qt6ChartsConfig.cmake").is_file():
        raise ValueError("Homebrew Qt Charts is required on macOS (brew install qtcharts)")
    sdk = run("/usr/bin/xcrun", "--sdk", "macosx", "--show-sdk-path", capture=True).strip()
    return [f"-DCMAKE_C_COMPILER={llvm / 'clang'}", f"-DCMAKE_CXX_COMPILER={llvm / 'clang++'}",
            # This Eden revision misparses explicit architecture lists. Detect native arm64.
            "-DCMAKE_OSX_ARCHITECTURES=", f"-DCMAKE_OSX_SYSROOT={sdk}",
            f"-DQt6_DIR={qt_config.parent}",
            f"-DQT_ADDITIONAL_PACKAGES_PREFIX_PATH={qtcharts}",
            f"-DCMAKE_PROJECT_sirit_INCLUDE={ROOT / 'cmake/EdenSiritCompatibility.cmake'}",
            # FindZLIB exports the entire SDK include tree ahead of Homebrew libc++.
            "-DZLIB_FORCE_BUNDLED=ON",
            # Homebrew's Vulkan loader installs headers but not the matching utility libs.
            "-DVulkanHeaders_FORCE_BUNDLED=ON"]


def install_macos_bundle(build, prefix):
    # Eden's Linux install target doesn't install its macOS application bundle.
    bundle = build / "bin/eden.app"
    entry = Path("Contents/MacOS/eden")
    if not (bundle / entry).is_file():
        raise ValueError(f"build completed but {bundle / entry} was not found")
    prefix.mkdir(parents=True, exist_ok=True)
    destination = prefix / "eden.app"
    with tempfile.TemporaryDirectory(prefix=".eden-install-", dir=prefix) as scratch:
        pending = Path(scratch) / bundle.name
        previous = Path(scratch) / "previous.app"
        run("/usr/bin/ditto", str(bundle), str(pending))
        # The linker signs the executable, but the app's resources need a bundle seal.
        run("/usr/bin/codesign", "--force", "--sign", "-", str(pending))
        run("/usr/bin/codesign", "--verify", "--deep", "--strict", str(pending))
        if destination.exists() or destination.is_symlink():
            if not destination.is_dir() or destination.is_symlink():
                raise ValueError(f"not replacing {destination}: expected an application bundle")
            destination.rename(previous)
        try:
            pending.rename(destination)
        except OSError:
            if previous.exists():
                previous.rename(destination)
            raise
    return destination / entry


def file_sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def install_windows_release(destination, local_archive):
    if platform.machine().lower() not in ("amd64", "x86_64"):
        raise ValueError("the Windows Eden installer requires x64")
    executable = destination / "eden.exe"
    receipt = destination / "eden-install.json"
    if local_archive is not None and file_sha256(local_archive) != WINDOWS_SHA256:
        raise ValueError(f"SHA-256 mismatch for {local_archive}")
    if destination.is_symlink() or (destination.exists() and not destination.is_dir()):
        raise ValueError(f"expected an installation directory at {destination}")
    if receipt.is_file() and executable.is_file():
        recorded = json.loads(receipt.read_text(encoding="utf-8"))
        if (recorded.get("archive_sha256") == WINDOWS_SHA256 and
                recorded.get("executable_sha256") == file_sha256(executable)):
            return executable
    if destination.exists() and any(destination.iterdir()):
        raise ValueError(f"{destination} already contains files; choose an empty --install-to folder "
                         "or set [paths] eden to your existing eden.exe")
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".eden-install-", dir=destination.parent) as scratch:
        stage = Path(scratch) / "app"
        archive = local_archive
        if archive is None:
            archive = Path(scratch) / WINDOWS_ASSET
            print(f"Downloading {WINDOWS_URL}", flush=True)
            request = urllib.request.Request(WINDOWS_URL, headers={"User-Agent": "install-eden"})
            with urllib.request.urlopen(request, timeout=60) as response, archive.open("wb") as file:
                shutil.copyfileobj(response, file)
            if file_sha256(archive) != WINDOWS_SHA256:
                raise ValueError(f"SHA-256 mismatch for {archive}")
        with zipfile.ZipFile(archive) as release:
            release.extractall(stage)
        candidate = stage / executable.name
        if not candidate.is_file():
            raise ValueError("the Windows release does not contain eden.exe")
        metadata = {"url": WINDOWS_URL, "archive_sha256": WINDOWS_SHA256,
                    "executable_sha256": file_sha256(candidate)}
        (stage / receipt.name).write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
        if destination.is_dir():
            destination.rmdir()  # Never replace a folder that gained files during the install.
        stage.rename(destination)
    return executable


def main():
    macos = sys.platform == "darwin"
    windows = sys.platform == "win32"
    if windows:
        local = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData/Local")
        default_prefix = local / "Programs/Eden"
    else:
        default_prefix = Path.home() / ("Applications" if macos else ".local")
    parser = argparse.ArgumentParser(description=__doc__, epilog=f"Build dependencies: {DEPS}")
    parser.add_argument("--fetch-only", action="store_true", help="fetch the pinned source and stop")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "eden",
                        help="build directory (default: build/eden in the checkout)")
    parser.add_argument("--install-to", type=Path, default=default_prefix, metavar="DIR",
                        help="install prefix on Linux (default: ~/.local) or folder for eden.app "
                             "on macOS (default: ~/Applications) or the Windows release")
    parser.add_argument("--archive", type=Path, help="Windows: use this copy of the pinned release ZIP")
    parser.add_argument("--jobs", type=positive_int, help="limit parallel build jobs")
    args = parser.parse_args()
    if args.archive and (not windows or args.fetch_only):
        parser.error("--archive is for Windows installations")
    if not args.fetch_only and not (sys.platform.startswith("linux") or macos or windows):
        parser.error("this installer supports Linux, Apple Silicon macOS and Windows x64")
    if not args.fetch_only and macos and platform.machine() != "arm64":
        parser.error("macOS builds require Apple Silicon and a native arm64 Python")

    try:
        if windows and not args.fetch_only:
            executable = install_windows_release(args.install_to.expanduser().absolute(), args.archive)
            print(f"Installed Eden at {executable}")
            return 0
        require_tool("git")
        if not args.fetch_only:
            require_tool("cmake", (3, 31))
            require_tool("ninja", (1, 11))
            mac_options = macos_build_options() if macos else []

        run("git", "submodule", "update", "--init", "--recursive", "--checkout", "--", "eden")
        commit = run("git", "-C", str(SOURCE), "rev-parse", "--short=12", "HEAD", capture=True)
        print(f"Eden source is ready ({commit.strip()}).", flush=True)
        if args.fetch_only:
            return 0

        if macos:
            # Dynarmic starts mkdir and the SDK's mig in parallel during CMake configure.
            backend = SOURCE / "src/dynarmic/src/dynarmic/backend"
            for arch in ("arm64", "x64"):
                (backend / arch / "mig").mkdir(exist_ok=True)

        build = args.build_dir.expanduser().resolve()
        prefix = args.install_to.expanduser().resolve()
        run("cmake", "-S", str(SOURCE), "-B", str(build), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_INSTALL_PREFIX={prefix}",
            "-DCMAKE_INSTALL_BINDIR=bin", "-DENABLE_QT=ON", "-DENABLE_WERROR=OFF",
            "-DBUILD_TESTING=OFF", "-DYUZU_TESTS=OFF", "-DYUZU_CMD=OFF",
            "-DYUZU_ROOM_STANDALONE=OFF", *mac_options)
        parallel = ["--parallel", str(args.jobs)] if args.jobs else []
        run("cmake", "--build", str(build), *parallel)
        if macos:
            executable = install_macos_bundle(build, prefix)
        else:
            # Two builds can have identical file timestamps at CMake's install precision.
            # Always replace the installed executable with the build of the current pin.
            run("cmake", "--install", str(build), env=dict(os.environ, CMAKE_INSTALL_ALWAYS="1"))
            executable = prefix / "bin" / "eden"
        if not executable.is_file():
            raise ValueError(f"build completed but {executable} was not installed")
        print(f"Installed Eden. To launch it, run {shlex.quote(str(executable))}")
        return 0
    except subprocess.CalledProcessError as exc:
        print(f"Eden installer: {shlex.join(exc.cmd)} failed (exit {exc.returncode}).", file=sys.stderr)
        if exc.cmd[0] == "cmake":
            print(f"See Eden's build dependencies: {DEPS}", file=sys.stderr)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        print(f"Eden installer: {exc}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
