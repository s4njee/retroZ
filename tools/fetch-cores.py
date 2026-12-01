#!/usr/bin/env python3
"""Download the libretro cores pinned in cores.lock.json and verify them by SHA-256.

Usage:
    python3 tools/fetch-cores.py --out DIR [--licenses DIR] [--platform linux-x86_64]
                                 [--cache DIR] [--lock cores.lock.json]
    python3 tools/fetch-cores.py --print-hashes [--platform linux-x86_64]

The cores come from a fixed libretro buildbot release archive, so every run produces the
same files. The archive is cached (by default in ~/.cache/retroz-cores, or $RETROZ_CORE_CACHE)
and checked against its pinned hash before use; each extracted core is checked again. Any
mismatch stops the script with an error, and nothing unverified is written to --out.

--licenses writes each core's license text as <core>.txt plus a README listing the cores,
their licenses and where their source code is.

--print-hashes downloads the pinned archive and prints the SHA-256 of every core it lists,
for updating cores.lock.json after changing the archive URL and its hash.

Extracting a .7z archive needs the 7z, 7za or 7zz command (p7zip or 7-Zip).
"""

import argparse
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
USER_AGENT = "retroZ-fetch-cores/1"


def fail(message):
    print(f"fetch-cores: {message}", file=sys.stderr)
    sys.exit(1)


def host_platform():
    system = {"Linux": "linux", "Windows": "windows", "Darwin": "macos"}.get(platform.system())
    machine = platform.machine().lower()
    arch = {"amd64": "x86_64", "x86_64": "x86_64", "arm64": "arm64", "aarch64": "arm64"}.get(machine)
    return f"{system}-{arch}" if system and arch else ""


def library_extension(platform_name):
    if platform_name.startswith("windows"):
        return ".dll"
    if platform_name.startswith("macos"):
        return ".dylib"
    return ".so"


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def download(url, dest, expected_sha256):
    """Downloads url to dest unless a verified copy is already there."""
    if dest.is_file() and sha256_file(dest) == expected_sha256:
        return
    dest.parent.mkdir(parents=True, exist_ok=True)
    partial = dest.with_name(dest.name + ".part")
    print(f"fetch-cores: downloading {url}", file=sys.stderr)
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    try:
        with urllib.request.urlopen(request, timeout=60) as response, open(partial, "wb") as out:
            shutil.copyfileobj(response, out, 1 << 20)
    except OSError as error:
        partial.unlink(missing_ok=True)
        fail(f"could not download {url}: {error}")
    actual = sha256_file(partial)
    if actual != expected_sha256:
        partial.unlink(missing_ok=True)
        fail(f"{url} has SHA-256 {actual}, expected {expected_sha256}")
    os.replace(partial, dest)


def find_7z():
    for name in ("7z", "7za", "7zz"):
        tool = shutil.which(name)
        if tool:
            return tool
    fail("extracting the core archive needs 7z, 7za or 7zz (install p7zip or 7-Zip)")
    return ""


def extract(archive, member_dir, filenames, dest):
    members = [f"{member_dir}/{name}" for name in filenames]
    result = subprocess.run([find_7z(), "x", "-y", f"-o{dest}", str(archive), *members],
                            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    if result.returncode != 0:
        fail(f"7z could not extract the cores from {archive}: {result.stderr.strip()}")
    return Path(dest) / member_dir


def load_lock(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError) as error:
        fail(f"could not read {path}: {error}")
    return {}


def write_licenses(lock, cores, cache, licenses_dir):
    licenses_dir.mkdir(parents=True, exist_ok=True)
    lines = [
        "# Bundled libretro cores",
        "",
        "These cores are separate programs that retroZ loads at run time. Each is distributed",
        "under its own license, included here as <core>.txt. Source code for each core is",
        "available from its repository:",
        "",
        "| Core | License | Source |",
        "| --- | --- | --- |",
    ]
    for core in cores:
        info = core["license_file"]
        cached = cache / "licenses" / info["sha256"]
        download(info["url"], cached, info["sha256"])
        shutil.copyfile(cached, licenses_dir / f"{core['name']}.txt")
        lines.append(f"| {core['name']} | {core['license']} | {core['source']} |")
    lines += ["", f"The binaries are taken unmodified from {lock['_source_url']}.", ""]
    (licenses_dir / "CORES.md").write_text("\n".join(lines), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--out", type=Path, help="directory to put the verified cores in")
    parser.add_argument("--licenses", type=Path, help="directory to put the core licenses in")
    parser.add_argument("--platform", default=host_platform(),
                        help="target platform, e.g. linux-x86_64 (default: this machine)")
    parser.add_argument("--cache", type=Path,
                        default=Path(os.environ.get("RETROZ_CORE_CACHE",
                                                    Path.home() / ".cache" / "retroz-cores")))
    parser.add_argument("--lock", type=Path, default=ROOT / "cores.lock.json")
    parser.add_argument("--print-hashes", action="store_true",
                        help="print the SHA-256 of each listed core in the pinned archive")
    args = parser.parse_args()
    if not args.out and not args.print_hashes:
        parser.error("--out or --print-hashes is required")

    lock = load_lock(args.lock)
    source = lock.get("sources", {}).get(args.platform)
    if not source:
        fail(f"cores.lock.json has no cores for platform '{args.platform}'")
    lock["_source_url"] = source["url"]
    ext = library_extension(args.platform)
    cores = [c for c in lock.get("cores", []) if args.print_hashes or args.platform in c["files"]]
    filenames = [f"{c['name']}_libretro{ext}" for c in cores]

    archive = args.cache / f"{source['sha256']}{Path(source['url']).suffix}"
    download(source["url"], archive, source["sha256"])

    with tempfile.TemporaryDirectory(prefix="retroz-cores-") as temp:
        extracted = extract(archive, source["member_dir"], filenames, temp)
        if args.print_hashes:
            for core, filename in zip(cores, filenames):
                path = extracted / filename
                digest = sha256_file(path) if path.is_file() else "(missing)"
                print(f"{core['name']}: {digest}")
            return

        # Verify everything before writing anything.
        for core, filename in zip(cores, filenames):
            path = extracted / filename
            if not path.is_file():
                fail(f"{filename} is not in {source['url']}")
            actual = sha256_file(path)
            expected = core["files"][args.platform]
            if actual != expected:
                fail(f"{filename} has SHA-256 {actual}, expected {expected}")

        args.out.mkdir(parents=True, exist_ok=True)
        for filename in filenames:
            shutil.copyfile(extracted / filename, args.out / filename)
            (args.out / filename).chmod(0o755)
            print(f"fetch-cores: {args.out / filename}", file=sys.stderr)

    if args.licenses:
        write_licenses(lock, cores, args.cache, args.licenses)


if __name__ == "__main__":
    main()
