#!/usr/bin/env python3
"""Download the libretro cores listed in cores.lock.json and verify the pinned ones by SHA-256.

Usage:
    python3 tools/fetch-cores.py --out DIR [--licenses DIR] [--platform linux-x86_64]
                                 [--cache DIR] [--lock cores.lock.json]
    python3 tools/fetch-cores.py --print-hashes [--platform linux-x86_64]

Linux and Windows x64 use pinned core archives. Windows x64 and ARM64 build Mesen from
pinned source with a pinned compiler. The installed DLLs are checked against the lock.
macOS uses the latest nightly build of each core, so
those can't be pinned: --licenses writes down which builds were taken, by date and SHA-256.
The archive is cached (by default in ~/.cache/retroz-cores, or $RETROZ_CORE_CACHE)
and checked against its pinned hash before use; each extracted core is checked again. Any
mismatch stops the script with an error, and nothing unverified is written to --out.

--licenses writes each core's license text as <core>.txt plus a README listing the cores,
their licenses and where their source code is.

--print-hashes prints each selected core's SHA-256.

Extracting a .7z archive needs the 7z, 7za or 7zz command (p7zip or 7-Zip).
"""

import argparse
import hashlib
import io
import json
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
USER_AGENT = "retroZ-fetch-cores/1"
BIGGEST = 256 << 20  # more than any core
MACH_O_ARM64 = b"\xcf\xfa\xed\xfe\x0c\x00\x00\x01"
WINDOWS_MACHINE = {"windows-x86_64": (0x8664, "x64"), "windows-arm64": (0xAA64, "ARM64")}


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
    print(f"fetch-cores: downloading {url}", file=sys.stderr)
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    partial = None
    try:
        with tempfile.NamedTemporaryFile(dir=dest.parent, suffix=".part", delete=False) as out:
            partial = Path(out.name)
            with urllib.request.urlopen(request, timeout=60) as response:
                shutil.copyfileobj(response, out, 1 << 20)
        actual = sha256_file(partial)
        if actual != expected_sha256:
            fail(f"{url} has SHA-256 {actual}, expected {expected_sha256}")
        try:
            os.replace(partial, dest)
        except PermissionError:
            # A concurrent fetch may have installed and opened the same verified cache file.
            if not dest.is_file() or sha256_file(dest) != expected_sha256:
                raise
    except OSError as error:
        fail(f"could not cache {url}: {error}")
    finally:
        if partial:
            partial.unlink(missing_ok=True)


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
        fail(f"7z could not extract {archive}: {result.stderr.strip()}")
    return Path(dest) / member_dir


def extract_windows_release(core, filename, cache, dest, license_folder):
    release = core["windows_archive"]
    tag = release["release_tag"]
    source = core["source"].rstrip("/")
    revision = core.get("windows_revision") or ""
    if (not tag or not release["url"].startswith(f"{source}/releases/download/{tag}/")
            or not re.fullmatch(r"[a-f0-9]{40}", revision)):
        fail(f"{filename} has an invalid upstream release reference")
    archive = cache / f"{release['sha256']}.zip"
    download(release["url"], archive, release["sha256"])
    members = [(filename, dest / filename)]
    if license_folder:
        license_info = release["license"]
        license_path = license_folder / f"{core['name']}.txt"
        members.append((license_info["member"], license_path))

    try:
        with zipfile.ZipFile(archive) as source_zip:
            for name, target in members:
                entry = source_zip.getinfo(f"{release['member_dir']}/{name}")
                if entry.file_size > BIGGEST:
                    fail(f"{entry.filename} is larger than a core should be")
                with source_zip.open(entry) as member, target.open("wb") as out:
                    shutil.copyfileobj(member, out)
    except (OSError, KeyError, zipfile.BadZipFile) as error:
        fail(f"could not get {filename} from {release['url']}: {error}")
    if license_folder and sha256_file(license_path) != license_info["sha256"]:
        fail(f"{filename} upstream license SHA-256 differs from the lock")


def unpack_build_archive(info, cache, work):
    archive = cache / f"{info['sha256']}.zip"
    download(info["url"], archive, info["sha256"])
    return extract(archive, info["member_dir"], [], work)


def build_windows_mesen(core, cache, work, toolchain_work, dest, license_folder, platform_name):
    if host_platform() not in WINDOWS_MACHINE:
        fail("Building Windows Mesen needs Windows x64 or Windows 11 ARM64")
    if not shutil.which("cmake") or not shutil.which("ninja"):
        fail("Building Windows Mesen needs CMake and Ninja on PATH")
    locked = core["windows_source"]
    revision = core.get("windows_revision") or ""
    if (not re.fullmatch(r"[a-f0-9]{40}", revision)
            or not locked["url"].endswith(f"/zip/{revision}")):
        fail("Mesen's Windows source archive does not match its locked commit")

    source = unpack_build_archive(locked, cache, work)
    toolchain = locked["toolchain"]
    llvm = unpack_build_archive(toolchain, cache, toolchain_work) / "bin"
    output = work / "mesen-build"
    arm64 = platform_name == "windows-arm64"
    target = "aarch64" if arm64 else "x86_64"
    compiler = llvm / f"{target}-w64-mingw32-clang.exe"
    cpp_compiler = llvm / f"{target}-w64-mingw32-clang++.exe"
    cmake = ["cmake", "-S", str(ROOT / "tools/windows-mesen"), "-B", str(output),
             "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
             "-DCMAKE_C_FLAGS=", "-DCMAKE_CXX_FLAGS=", "-DCMAKE_SHARED_LINKER_FLAGS=",
             f"-DMESEN_SOURCE={source.as_posix()}",
             f"-DCMAKE_C_COMPILER={compiler.as_posix()}",
             f"-DCMAKE_CXX_COMPILER={cpp_compiler.as_posix()}",
             f"-DCMAKE_RC_COMPILER={(llvm / 'llvm-rc.exe').as_posix()}"]
    if arm64:
        cmake.extend(("-DCMAKE_SYSTEM_NAME=Windows", "-DCMAKE_SYSTEM_PROCESSOR=ARM64"))
    try:
        subprocess.run(cmake, check=True, stdout=sys.stderr)
        subprocess.run(["cmake", "--build", str(output)], check=True, stdout=sys.stderr)
    except (OSError, subprocess.CalledProcessError) as error:
        fail(f"could not build Windows Mesen: {error}")

    library = output / "mesen_libretro.dll"
    verify_windows_dll(library, platform_name)
    if license_folder:
        runtime_notice = toolchain["license"]
        for path, digest, name in (
            (source / "LICENSE", core["license_file"]["sha256"], "mesen.txt"),
            (llvm.parent / runtime_notice["member"], runtime_notice["sha256"], "mesen-toolchain.txt"),
        ):
            if not path.is_file() or sha256_file(path) != digest:
                fail(f"{name} is missing or differs from the lock")
            shutil.copyfile(path, license_folder / name)
    shutil.copyfile(library, dest / "mesen_libretro.dll")


def verify_windows_dll(path, platform_name):
    machine, arch = WINDOWS_MACHINE[platform_name]
    with path.open("rb") as dll:
        header = dll.read(64)
        if len(header) == 64 and header[:2] == b"MZ":
            dll.seek(struct.unpack_from("<I", header, 60)[0])
            pe = dll.read(24)
            if (len(pe) == 24 and pe[:4] == b"PE\0\0"
                    and struct.unpack_from("<H", pe, 4)[0] == machine
                    and struct.unpack_from("<H", pe, 22)[0] & 0x2000):
                return
    fail(f"{path.name} is not a Windows {arch} DLL")


def fetch_latest(base, filenames, dest):
    """Puts the latest build of each core in dest; returns a line about each."""
    built = []
    for filename in filenames:
        url = f"{base}/{filename}.zip"
        print(f"fetch-cores: downloading {url}", file=sys.stderr)
        request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        try:
            with urllib.request.urlopen(request, timeout=60) as response:
                data = response.read(BIGGEST + 1)
                date = response.headers.get("Last-Modified", "date unknown")
            with zipfile.ZipFile(io.BytesIO(data)) as archive:
                entry = archive.getinfo(filename)
                if len(data) > BIGGEST or entry.file_size > BIGGEST:
                    fail(f"{url} is larger than a core should be")
                core = archive.read(entry)
        except (OSError, KeyError, zipfile.BadZipFile) as error:
            fail(f"could not get {filename} from {url}: {error}")
        if not core.startswith(MACH_O_ARM64) or b"retro_load_game" not in core:
            fail(f"{url} doesn't hold a libretro core for Apple Silicon")
        (Path(dest) / filename).write_bytes(core)
        built.append(f"- `{filename}`: {date}, SHA-256 `{hashlib.sha256(core).hexdigest()}`")
    return built


def load_lock(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError) as error:
        fail(f"could not read {path}: {error}")
    return {}


def write_licenses(origin, cores, cache, licenses_dir, release_notices=None):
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
        name = core["name"]
        license_name = core.get("license", "").strip()
        source = core.get("source", "").strip()
        if not source:
            fail(f"{name} has no source reference in the core lock")
        if not license_name:
            fail(f"{name} has no license name in the core lock")
        notice = release_notices / f"{name}.txt" if release_notices else None
        if not notice or not notice.is_file():
            info = core.get("license_file", {})
            if not info.get("url") or not info.get("sha256"):
                fail(f"{name} has no pinned license in the core lock")
            notice = cache / "licenses" / info["sha256"]
            download(info["url"], notice, info["sha256"])
        shutil.copyfile(notice, licenses_dir / f"{name}.txt")
        lines.append(f"| {name} | {license_name} | {source} |")
    lines += ["", *origin, ""]
    (licenses_dir / "CORES.md").write_text("\n".join(lines), encoding="utf-8")


def install(folder, filenames, out):
    out.mkdir(parents=True, exist_ok=True)
    for filename in filenames:
        # Not over an old copy: macOS stops programs whose signed file changed in place.
        (out / filename).unlink(missing_ok=True)
        shutil.copyfile(folder / filename, out / filename)
        (out / filename).chmod(0o755)
        print(f"fetch-cores: {out / filename}", file=sys.stderr)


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
                        help="print the SHA-256 of each selected core")
    args = parser.parse_args()
    if not args.out and not args.print_hashes:
        parser.error("--out or --print-hashes is required")

    lock = load_lock(args.lock)
    source = lock.get("sources", {}).get(args.platform)
    if not source:
        fail(f"cores.lock.json has no cores for platform '{args.platform}'")
    ext = library_extension(args.platform)
    latest = source.get("latest")
    build_names = source.get("build")
    cores = [c for c in lock.get("cores", [])
             if (not build_names or c["name"] in build_names)
             and (latest or args.print_hashes or args.platform in c["files"])]
    if not cores:
        fail(f"cores.lock.json has no verified cores for platform '{args.platform}'")
    filenames = [f"{c['name']}_libretro{ext}" for c in cores]

    if latest:
        if args.print_hashes:
            fail(f"the cores for {args.platform} aren't pinned")
        with tempfile.TemporaryDirectory(prefix="retroz-cores-") as temp:
            built = fetch_latest(latest, filenames, temp)
            install(Path(temp), filenames, args.out)
        if args.licenses:
            write_licenses([f"The binaries are libretro's builds from {latest}. Only their "
                            "signatures were replaced, to go into the app:", "", *built],
                           cores, args.cache, args.licenses)
        return

    with tempfile.TemporaryDirectory(prefix="retroz-cores-") as temp:
        windows = args.platform in WINDOWS_MACHINE
        custom = {filename: core for core, filename in zip(cores, filenames)
                  if windows and core.get("windows_archive")}
        mesen = next((core for core in cores if windows and core["name"] == "mesen"
                      and core.get("windows_source")), None)
        common = [filename for filename in filenames
                  if filename not in custom and not (mesen and filename == "mesen_libretro.dll")]
        if common and build_names:
            fail(f"no source build is defined for {', '.join(common)}")
        extracted = Path(temp) / "cores"
        if common:
            archive = args.cache / f"{source['sha256']}{Path(source['url']).suffix}"
            download(source["url"], archive, source["sha256"])
            extracted = extract(archive, source["member_dir"], common, temp)
        extracted.mkdir(parents=True, exist_ok=True)
        release_notices = None
        if args.licenses and (custom or mesen) and not args.print_hashes:
            release_notices = Path(temp) / "release-notices"
            release_notices.mkdir()
        for filename, core in custom.items():
            extract_windows_release(core, filename, args.cache, extracted, release_notices)
        if mesen:
            # Windows on ARM can keep an emulated compiler's DLL mapped after it exits.
            # Only the toolchain's temporary files may be left behind in that case.
            emulated_compiler = host_platform() == "windows-arm64"
            with tempfile.TemporaryDirectory(prefix="retroz-llvm-",
                                             ignore_cleanup_errors=emulated_compiler) as llvm_temp:
                build_windows_mesen(mesen, args.cache, Path(temp), Path(llvm_temp), extracted,
                                    release_notices, args.platform)
            if Path(llvm_temp).exists():
                print(f"fetch-cores: could not remove all temporary compiler files in {llvm_temp}",
                      file=sys.stderr)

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
                fail(f"{filename} is missing for {args.platform}")
            actual = sha256_file(path)
            expected = core["files"][args.platform]
            if actual != expected:
                fail(f"{filename} has SHA-256 {actual}, expected {expected}")

            if windows:
                verify_windows_dll(path, args.platform)

        if args.licenses:
            origin = []
            if common:
                origin.append(f"The default core archive is {source['url']}.")
            if windows:
                origin.extend(["", "Core build identifiers and DLL hashes", ""])
                for core, filename in zip(cores, filenames):
                    build = core["windows_build"]
                    digest = core["files"][args.platform]
                    origin.append(f"- `{filename}` {build}, SHA-256 `{digest}`")
                    release = core.get("windows_archive")
                    source_build = core.get("windows_source")
                    if release:
                        origin.append(f"  [Upstream release archive]({release['url']})")
                    if source_build:
                        toolchain = source_build["toolchain"]
                        origin.append(f"  [Source archive]({source_build['url']})")
                        origin.append(f"  [Build toolchain]({toolchain['url']}), "
                                      f"SHA-256 `{toolchain['sha256']}`")
                    revision = core.get("windows_revision") or ""
                    if (not re.fullmatch(r"[a-f0-9]{40}", revision)
                            or (not release and not source_build and not build.endswith(revision[:7]))):
                        fail(f"{filename} has a source revision inconsistent with its build identifier")
                    source_repo = core.get("source", "").strip()
                    if not source_repo:
                        fail(f"{core['name']} has no source reference in the core lock")
                    url = f"{source_repo.rstrip('/')}/commit/{revision}"
                    origin.append(f"  [Source commit]({url})")
            staged_licenses = Path(temp) / "licenses"
            write_licenses(origin, cores, args.cache, staged_licenses, release_notices)
            if mesen:
                shutil.copyfile(release_notices / "mesen-toolchain.txt",
                                staged_licenses / "mesen-toolchain.txt")
            shutil.copytree(staged_licenses, args.licenses, dirs_exist_ok=True)
        install(extracted, filenames, args.out)


if __name__ == "__main__":
    main()
