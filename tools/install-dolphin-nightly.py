#!/usr/bin/env python3
"""Install the latest nightly build of Dolphin's libretro core (GameCube and Wii) for retroZ.

    python3 tools/install-dolphin-nightly.py              install it, or update to a newer one
    python3 tools/install-dolphin-nightly.py --uninstall  remove it

Nothing is compiled: libretro's buildbot builds the core every night and keeps only the latest
build at a fixed address. The core also needs Dolphin's data (Data/Sys), which has to match, so
that comes from the source the build was made from. Both go where tools/install-dolphin.py puts
the version retroZ pins and has tested; run that script to go back to it.

It needs only Python, and works without the rest of the checkout.
"""

import argparse
import datetime
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
import zipfile

BUILDBOT = "https://buildbot.libretro.com/nightly"
SOURCE = "https://github.com/libretro/dolphin"
ARCHIVE = "https://codeload.github.com/libretro/dolphin/zip"
BIGGEST = 256 * 1024 * 1024
SYS = "dolphin-emu/Sys"
STAMP = "dolphin_libretro.json"
ASK_VERSION = """
import ctypes, sys
if sys.platform == "win32":  # fail instead of waiting on a "Bad Image" message box
    ctypes.windll.kernel32.SetErrorMode(0x8003)
class Info(ctypes.Structure):
    _fields_ = [("name", ctypes.c_char_p), ("version", ctypes.c_char_p),
                ("extensions", ctypes.c_char_p), ("full_path", ctypes.c_bool),
                ("block_extract", ctypes.c_bool)]
info = Info()
ctypes.CDLL(sys.argv[1]).retro_get_system_info(ctypes.byref(info))
print(info.version.decode())
"""


def target(system=sys.platform, machine=None):
    """The build's folder on the buildbot, and the core's file name."""
    machine = (machine or platform.machine()).lower()
    x86 = machine in ("x86_64", "amd64")
    if system == "darwin":
        return f"apple/osx/{'x86_64' if x86 else 'arm64'}", "dolphin_libretro.dylib"
    if system.startswith("linux") and (x86 or machine in ("aarch64", "arm64")):
        return f"linux/{'x86_64' if x86 else 'aarch64'}", "dolphin_libretro.so"
    if system == "win32" and x86:
        return "windows/x86_64", "dolphin_libretro.dll"
    raise ValueError(f"libretro has no Dolphin build for {system} on {machine}")


def user_cores():
    if sys.platform == "darwin":
        base = Path.home() / "Library/Application Support"
    elif sys.platform == "win32":
        base = Path(os.environ["APPDATA"])
    else:
        base = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    return base / "retroZ" / "retroZ" / "cores"


def download(url, have=None):
    """What's at url and when it changed; no data when that is `have`, the copy already here."""
    request = urllib.request.Request(url, headers={"User-Agent": "install-dolphin-nightly"})
    with urllib.request.urlopen(request, timeout=60) as response:
        modified = response.headers.get("Last-Modified", "")
        if have and modified == have:
            return None, modified
        data = response.read(BIGGEST + 1)
    if len(data) > BIGGEST:
        raise ValueError(f"{url} is larger than expected")
    return data, modified


def unpack_core(archive, name):
    """The core out of the .zip, which holds nothing else."""
    with zipfile.ZipFile(io.BytesIO(archive)) as zipped:
        entries = [entry for entry in zipped.infolist() if not entry.is_dir()]
        if [entry.filename for entry in entries] != [name] or entries[0].file_size > BIGGEST:
            raise ValueError(f"expected only {name} in the download")
        core = zipped.read(entries[0])
    if b"retro_load_game" not in core or b"dolphin-emu" not in core:
        raise ValueError("the download isn't Dolphin's core")
    return core


def core_version(core):
    """The version the core gives, like 2612.0.226+d53ba41be2: it ends with the start of its commit.

    Asked in a process of its own, which also shows that the core loads on this system.
    """
    try:
        result = subprocess.run([sys.executable, "-c", ASK_VERSION, str(core)],
                                capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired as error:
        raise ValueError("the core doesn't load on this system: it stopped responding") from error
    if result.returncode != 0:
        reason = (result.stderr.strip().splitlines() or [f"exit code {result.returncode}"])[-1]
        raise ValueError(f"the core doesn't load on this system: {reason}")
    return result.stdout.strip()


def fetch_source(version):
    """The source the core was built from, and its commit."""
    found = re.search(r"\+([0-9a-f]{7,40})$", version)
    if found:
        try:
            archive = download(f"{ARCHIVE}/{found[1]}")[0]
            with zipfile.ZipFile(io.BytesIO(archive)) as zipped:
                return archive, zipped.comment.decode()  # GitHub puts the full hash there
        except urllib.error.HTTPError as error:
            if error.code != 404:
                raise
    print("Can't tell which source the core was built from: using the newest data.")
    return download(f"{ARCHIVE}/refs/heads/master")[0], None


def unpack_sys(archive, destination):
    """Writes the source's Data/Sys to destination; returns Dolphin's release number."""
    with zipfile.ZipFile(io.BytesIO(archive)) as zipped:
        size = 0
        for entry in zipped.infolist():
            parts = entry.filename.split("/")[1:]  # below the archive's one top folder
            if parts[:2] != ["Data", "Sys"] or entry.is_dir():
                continue
            size += entry.file_size
            if size > BIGGEST or any(p in ("", ".", "..") or set(p) & set('\\:') for p in parts):
                raise ValueError(f"unexpected file in Dolphin's source: {entry.filename}")
            path = destination.joinpath(*parts[2:])
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(zipped.read(entry))
        if not (destination / "codehandler.bin").is_file():
            raise ValueError("Dolphin's data (Data/Sys) isn't in its source")
        version = [zipped.read(entry) for entry in zipped.infolist()
                   if entry.filename.endswith("/CMake/ScmRevGen.cmake")]
    release = re.search(rb'DOLPHIN_VERSION_MAJOR "(\d+)"', version[0]) if version else None
    return release.group(1).decode() if release else ""


def install(stage, name, destination):
    """Swaps the staged files in together, or puts the old ones back."""
    with tempfile.TemporaryDirectory(prefix=".dolphin-old-", dir=destination) as scratch:
        backup = Path(scratch)
        done = []
        try:
            for item in (SYS, name, STAMP):
                path = destination / item
                path.parent.mkdir(exist_ok=True)
                if path.is_symlink() or (path.exists() and path.is_dir() != (item == SYS)):
                    raise ValueError(f"not replacing unexpected filesystem entry {path}")
                old = backup / Path(item).name if path.exists() else None
                if old:
                    path.rename(old)
                done.append((path, old))
                (stage / item).rename(path)
        except (OSError, ValueError):
            for path, old in reversed(done):
                if path.is_dir():
                    shutil.rmtree(path)
                else:
                    path.unlink(missing_ok=True)
                if old:
                    old.rename(path)
            raise


def read_stamp(destination):
    try:
        stamp = json.loads((destination / STAMP).read_text(encoding="utf-8"))
    except (FileNotFoundError, ValueError):
        return {}
    return stamp if isinstance(stamp, dict) else {}


def uninstall(destination, name):
    if not read_stamp(destination).get("nightly"):
        print(f"No nightly Dolphin in {destination}.")
        return
    shutil.rmtree(destination / SYS, ignore_errors=True)
    for item in (name, STAMP):
        (destination / item).unlink(missing_ok=True)
    folder = (destination / SYS).parent
    if folder.is_dir() and not any(folder.iterdir()):
        folder.rmdir()
    print(f"Removed Dolphin from {destination}.")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--install-to", type=Path, default=None, metavar="CORE_DIR")
    parser.add_argument("--from", dest="archive", type=Path, metavar="ZIP",
                        help="install this .zip of the core instead of downloading one")
    parser.add_argument("--force", action="store_true",
                        help="install again even when the latest build is already installed")
    parser.add_argument("--uninstall", action="store_true", help="remove the nightly build")
    args = parser.parse_args()
    try:
        folder, name = target()
        destination = (args.install_to or user_cores()).expanduser().resolve()
        if args.uninstall:
            uninstall(destination, name)
            return 0

        previous = read_stamp(destination)
        url = f"{BUILDBOT}/{folder}/latest/{name}.zip"
        if args.archive:
            archive, modified = args.archive.read_bytes(), ""
            url = args.archive.name
        else:
            whole = (destination / name).is_file() and (destination / SYS).is_dir()
            have = previous.get("last_modified") if whole and not args.force else None
            print(f"Checking {url}", flush=True)
            archive, modified = download(url, have)
            if archive is None:
                print(f"The latest nightly ({modified}) is already installed.")
                return 0
        core = unpack_core(archive, name)

        destination.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".dolphin-new-", dir=destination) as scratch:
            stage = Path(scratch)
            (stage / name).write_bytes(core)
            (stage / name).chmod(0o755)
            version = core_version(stage / name)
            print(f"Downloading the data for {version}", flush=True)
            source, commit = fetch_source(version)
            release = unpack_sys(source, stage / SYS)
            stamp = {
                "comment": "Installed by retroZ's tools/install-dolphin-nightly.py.",
                "nightly": True,
                "tag": f"{release} nightly".strip(),
                "version": version,
                "commit": commit or "",
                "url": url,
                "last_modified": modified,
                "source": SOURCE,
                "sha256": hashlib.sha256(core).hexdigest(),
                "installed": datetime.datetime.now(datetime.timezone.utc)
                                              .isoformat(timespec="seconds"),
                "files": [name, SYS, STAMP],
            }
            (stage / STAMP).write_text(json.dumps(stamp, indent=2) + "\n", encoding="utf-8")
            install(stage, name, destination)

        built = f", built from {commit[:12]}" if commit else ""
        print(f"Installed Dolphin {stamp['tag']}{built} in {destination}")
        if previous and previous.get("commit") != stamp["commit"]:
            print("Save states made with the previous Dolphin may not load. Memory cards and Wii "
                  "saves are unaffected.")
        return 0
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        print(f"Dolphin nightly installer: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
