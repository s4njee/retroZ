#!/usr/bin/env python3
"""Install Cemu's libretro core (Wii U) from libretro's own builds.

libretro's buildbot builds the core every night and keeps only the latest build at a fixed
address, so there is no version to pin: what was installed is written to cemu_libretro.json
beside the core. Run it again to update.
"""

import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import shutil
import sys
import tempfile
import urllib.error
import urllib.request
import zipfile

BUILDBOT = "https://buildbot.libretro.com/nightly"
SOURCE = "https://github.com/WizzardSK/cemu-libretro"
BIGGEST = 256 * 1024 * 1024
STAMP = "cemu_libretro.json"


def target(system=sys.platform, machine=None):
    """The build's folder on the buildbot, and the core's file name."""
    machine = (machine or platform.machine()).lower()
    x86 = machine in ("x86_64", "amd64")
    if system == "darwin":
        return f"apple/osx/{'x86_64' if x86 else 'arm64'}", "cemu_libretro.dylib"
    if system.startswith("linux") and (x86 or machine in ("aarch64", "arm64")):
        return f"linux/{'x86_64' if x86 else 'aarch64'}", "cemu_libretro.so"
    if system == "win32" and x86:
        return "windows/x86_64", "cemu_libretro.dll"
    raise ValueError(f"libretro has no Cemu build for {system} on {machine}")


def user_cores():
    if sys.platform == "darwin":
        base = Path.home() / "Library/Application Support"
    elif sys.platform == "win32":
        base = Path(os.environ["APPDATA"])
    else:
        base = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    return base / "retroZ" / "retroZ" / "cores"


def download(url):
    request = urllib.request.Request(url, headers={"User-Agent": "install-cemu"})
    with urllib.request.urlopen(request, timeout=60) as response:
        data = response.read(BIGGEST + 1)
        modified = response.headers.get("Last-Modified", "")
    if len(data) > BIGGEST:
        raise ValueError(f"{url} is larger than a core should be")
    return data, modified


def unpack(archive, name):
    """The core out of the .zip, which holds nothing else."""
    with zipfile.ZipFile(io.BytesIO(archive)) as zipped:
        entries = [entry for entry in zipped.infolist() if not entry.is_dir()]
        if [entry.filename for entry in entries] != [name] or entries[0].file_size > BIGGEST:
            raise ValueError(f"expected only {name} in the download")
        core = zipped.read(entries[0])
    if b"retro_load_game" not in core or b"Cemu" not in core:
        raise ValueError("the download isn't Cemu's core")
    return core


def install(core, name, destination, stamp):
    destination.mkdir(parents=True, exist_ok=True)
    path = destination / name
    receipt = destination / STAMP
    with (destination / ".cemu-install.lock").open("a+b") as lock:
        try:
            if sys.platform == "win32":
                import msvcrt
                lock.seek(0)
                msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as error:
            raise ValueError(f"another Cemu installation is using {destination}") from error
        for target in (path, receipt):
            if target.is_symlink() or (target.exists() and not target.is_file()):
                raise ValueError(f"not replacing unexpected filesystem entry {target}")
        # Install the receipt first. A locked receipt must leave the old core in place.
        # Use file replacement so macOS does not see a signed file change in place.
        with tempfile.TemporaryDirectory(prefix=".cemu-install-", dir=destination) as scratch:
            stage = Path(scratch)
            staged = stage / name
            staged.write_bytes(core)
            staged.chmod(0o755)
            note = stage / STAMP
            note.write_text(json.dumps(stamp, indent=2) + "\n", encoding="utf-8")
            previous = stage / "previous.json"
            if receipt.is_file():
                shutil.copy2(receipt, previous)
            note.replace(receipt)
            try:
                staged.replace(path)
            except OSError:
                if previous.is_file():
                    previous.replace(receipt)
                else:
                    receipt.unlink()
                raise
    return path


def missing_libraries(system=sys.platform, folders=("/opt/homebrew/lib", "/usr/local/lib")):
    """Homebrew's names for the libraries that the macOS core needs and can't find."""
    if system != "darwin":
        return []
    needed = {"molten-vk": "libMoltenVK.dylib", "libusb": "libusb-1.0.0.dylib"}
    return [formula for formula, library in needed.items()
            if not any((Path(folder) / library).is_file() for folder in folders)]


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--install-to", type=Path, default=None, metavar="CORE_DIR")
    parser.add_argument("--from", dest="archive", type=Path, metavar="ZIP",
                        help="install this .zip instead of downloading one")
    args = parser.parse_args()
    try:
        folder, name = target()
        url = f"{BUILDBOT}/{folder}/latest/{name}.zip"
        if args.archive:
            archive, modified = args.archive.read_bytes(), ""
            url = args.archive.name
        else:
            print(f"Downloading {url}", flush=True)
            archive, modified = download(url)
        core = unpack(archive, name)
        stamp = {"url": url, "last_modified": modified, "source": SOURCE,
                 "sha256": hashlib.sha256(core).hexdigest()}
        destination = (args.install_to or user_cores()).expanduser().resolve()
        print(f"Installed {install(core, name, destination, stamp)}")
        if missing := missing_libraries():
            print(f"The core also needs: brew install {' '.join(missing)}")
        return 0
    except (OSError, ValueError, zipfile.BadZipFile, urllib.error.URLError) as error:
        print(f"Cemu installer: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
