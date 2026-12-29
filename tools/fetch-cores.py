#!/usr/bin/env python3
"""Download the libretro cores listed in cores.lock.json and verify the pinned ones by SHA-256.

Usage:
    python3 tools/fetch-cores.py --out DIR [--licenses DIR] [--platform linux-x86_64]
                                 [--cache DIR] [--lock cores.lock.json] [--catalog DIR]
    python3 tools/fetch-cores.py --print-hashes [--platform linux-x86_64]

Linux x86-64 and Windows x86-64 use fixed libretro buildbot archives. Windows x86-64 and ARM64
build Mesen from pinned source with a pinned compiler. ARM64 Linux builds on a native ARM64 host
from pinned source archives. macOS uses the latest nightly build of each core.
--licenses records the date and SHA-256 of each nightly. Pinned archives are cached (by default
in ~/.cache/retroz-cores, or $RETROZ_CORE_CACHE) and checked against their hashes before use.
Binary archives also have a pinned hash for each extracted core. Any mismatch stops the script
with an error, and nothing unverified is written to --out.

--licenses writes each core's license text as <core>.txt plus a README listing the cores,
their licenses and where their source code is.

--catalog writes a signed download list, its detached signature, and a DER
verification key for CMake to embed. The transient signing key is removed
after the list is signed. This option needs --licenses and the OpenSSL CLI.

--print-hashes prints each selected core's SHA-256.

Extracting a .7z archive needs the 7z, 7za or 7zz command (p7zip or 7-Zip).
"""

import argparse
import ctypes
import hashlib
import io
import json
import os
import platform
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
USER_AGENT = "retroZ-fetch-cores/1"
BIGGEST = 256 << 20  # more than any core
MACH_O_ARM64 = b"\xcf\xfa\xed\xfe\x0c\x00\x00\x01"
BUILDBOT_BUILD = "libretro buildbot build"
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
    downloads = {}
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
        downloads[filename] = (url, hashlib.sha256(data).hexdigest(), len(data), filename)
    return built, downloads


def load_lock(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError) as error:
        fail(f"could not read {path}: {error}")
    return {}


def write_licenses(origin, cores, cache, licenses_dir, source_key=None, release_notices=None):
    licenses_dir.mkdir(parents=True, exist_ok=True)
    lines = [
        "# Bundled libretro cores",
        "",
        "retroZ loads these cores at run time. Each core's license is included as <core>.txt.",
        "The source column links to the pinned source archive when this package built the core,",
        "or to the upstream repository for a binary from the buildbot.",
        "",
        "| Core | License | Source |",
        "| --- | --- | --- |",
    ]
    for core in cores:
        name = core["name"]
        license_name = core.get("license", "").strip()
        source = (core[source_key]["url"] if source_key else core.get("source", "")).strip()
        if not source:
            fail(f"{name} has no source reference in the core lock")
        if not license_name:
            fail(f"{name} has no license name in the core lock")
        notice = release_notices / f"{name}.txt" if release_notices else None
        if notice and notice.is_file():
            text = notice.read_bytes()
        else:
            texts = []
            for info in (core.get("license_file", {}), core.get("license_text")):
                if info is None:
                    continue
                if not info.get("url") or not info.get("sha256"):
                    fail(f"{name} has no pinned license in the core lock")
                cached = cache / "licenses" / info["sha256"]
                download(info["url"], cached, info["sha256"])
                texts.append(cached.read_bytes())
            text = b"\n\n".join(texts)
        (licenses_dir / f"{name}.txt").write_bytes(text)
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


def install_core_data(cores, cache, out):
    for core in cores:
        dat = core.get("arcade_dat")
        if not dat:
            continue
        cached = cache / "data" / (dat["sha256"] + ".dat")
        download(dat["url"], cached, dat["sha256"])
        names = set()
        try:
            for _, entry in ET.iterparse(cached, events=("end",)):
                if entry.tag in ("game", "machine") and entry.get("isbios") != "yes":
                    names.add(entry.attrib["name"])
                entry.clear()
        except (OSError, ET.ParseError, KeyError) as error:
            fail(f"could not read the FBNeo arcade driver list: {error}")
        (out / "fbneo-arcade.txt").write_text("\n".join(sorted(names)) + "\n", encoding="ascii")


def build_arm_cores(args, cores, filenames):
    """Build native AArch64 libraries from the source pins in the lock file."""
    if host_platform() != "linux-arm64":
        fail("the ARM Linux sources must be built on an AArch64 Linux host")

    jobs = os.environ.get("RETROZ_CORE_BUILD_JOBS", str(min(os.cpu_count() or 1, 6)))
    if not jobs.isdecimal() or not 1 <= int(jobs) <= 64:
        fail("RETROZ_CORE_BUILD_JOBS must be between 1 and 64")

    make_rules = {
        "snes9x": ("libretro", []),
        "mesen": ("Libretro", []),
        "genesis_plus_gx": (".", ["-f", "Makefile.libretro"]),
        "picodrive": (".", ["-f", "Makefile.libretro", "platform=aarch64"]),
        "swanstation": (".", ["-f", "Makefile.libretro"]),
        "mupen64plus_next": (".", ["ARCH=aarch64", "WITH_DYNAREC=aarch64",
                                  "HAVE_PARALLEL_RDP=1", "HAVE_PARALLEL_RSP=1", "LLE=1"]),
        "mednafen_pce": (".", ["SYSTEM_ZLIB=1"]),
        "stella": ("src/os/libretro", []),
        "kronos": ("yabause/src/libretro", ["platform=arm64", "HAVE_CDROM=1"]),
        "fbneo": ("src/burner/libretro", []),
    }
    cmake_rules = {
        "mgba": ["-DBUILD_LIBRETRO=ON", "-DSKIP_LIBRARY=ON", "-DBUILD_QT=OFF",
                 "-DBUILD_SDL=OFF", "-DUSE_FFMPEG=OFF"],
        "melondsds": ["-DENABLE_JIT=ON"],
        "flycast": ["-DLIBRETRO=ON", "-DUSE_VULKAN=OFF", "-DUSE_OPENGL=ON",
                    "-DUSE_HOST_LIBZIP=OFF", "-DUSE_OPENMP=OFF"],
    }

    def unpack(info, dest):
        cached = args.cache / "sources" / (info["sha256"] + ".tar.gz")
        download(info["url"], cached, info["sha256"])
        dest.mkdir(parents=True, exist_ok=True)
        subprocess.run(["tar", "-xzf", str(cached), "--strip-components=1", "-C", str(dest)],
                       check=True)

    with tempfile.TemporaryDirectory(prefix="retroz-arm64-cores-") as folder:
        work = Path(folder)
        built = work / "built"
        built.mkdir()
        env = os.environ.copy()
        # Keep the package usable with the host's C library without requiring GCC's newer
        # C++ runtime. Core Makefiles can still supply their own compiler and linker flags.
        for language, compiler, flags in (("CC", "cc", "-static-libgcc"),
                                          ("CXX", "c++", "-static-libgcc -static-libstdc++")):
            wrapper = work / language
            command = shlex.join(shlex.split(env.get(language, compiler)))
            wrapper.write_text(f'#!/bin/sh\nexec {command} {flags} "$@"\n', encoding="utf-8")
            wrapper.chmod(0o755)
            env[language] = str(wrapper)

        for core, filename in zip(cores, filenames):
            name = core["name"]
            pinned = core["linux_arm64_source"]
            dest = work / name
            unpack(pinned, dest)
            for submodule in pinned.get("submodules", []):
                unpack(submodule, dest / submodule["path"])

            print(f"fetch-cores: building {name} for Linux ARM64", file=sys.stderr)
            if name in cmake_rules:
                build = dest / "build"
                cmake_options = list(cmake_rules[name])
                if name == "flycast":
                    # A source archive has no .git. Use the pinned revision for the core's
                    # version so it can be identified in saved states and support logs.
                    commit = pinned["url"].rsplit("/", 1)[-1]
                    if len(commit) != 40 or any(c not in "0123456789abcdef" for c in commit):
                        fail("Flycast's ARM Linux source URL must end with a full Git commit")
                    cmake_file = dest / "CMakeLists.txt"
                    cmake_text = cmake_file.read_text(encoding="utf-8")
                    unversioned = 'set(GIT_VERSION "v0.0.0-0-g000000000")'
                    if unversioned not in cmake_text:
                        fail("could not find Flycast's source archive version fallback")
                    cmake_file.write_text(cmake_text.replace(unversioned, f'set(GIT_VERSION "{commit[:7]}")'),
                                          encoding="utf-8")
                for dependency in pinned.get("cmake_dependencies", []):
                    dependency_name = dependency["name"]
                    source_path = build / "_deps" / (dependency_name + "-src")
                    unpack(dependency, source_path)
                    cmake_options.append(f"-DFETCHCONTENT_SOURCE_DIR_{dependency_name.upper()}={source_path}")
                subprocess.run(["cmake", "-S", str(dest), "-B", str(build), "-G", "Ninja",
                                "-DCMAKE_BUILD_TYPE=Release", *cmake_options], check=True,
                               env=env)
                subprocess.run(["cmake", "--build", str(build), "--parallel", jobs],
                               check=True, env=env)
            else:
                subdir, flags = make_rules.get(name, (".", []))
                platform_option = [] if any(flag.startswith("platform=") for flag in flags) else ["platform=unix"]
                make = ["make", *platform_option, *flags, f"CC={env['CC']}", f"CXX={env['CXX']}"]
                if name == "kronos":
                    # Kronos's parallel default target expects Musashi's generated files.
                    subprocess.run([*make, "generate-files"], cwd=dest / subdir, check=True, env=env)
                subprocess.run([*make, "-j", jobs],
                               cwd=dest / subdir, check=True, env=env)
            candidates = list(dest.rglob(filename))
            if len(candidates) != 1:
                fail(f"expected one {filename} from the ARM Linux build, found {len(candidates)}")
            binary = candidates[0]
            with binary.open("rb") as stream:
                header = stream.read(20)
            if not header.startswith(b"\x7fELF\x02\x01") or header[18:20] != b"\xb7\x00":
                fail(f"{filename} is not a little-endian AArch64 ELF library")
            shutil.copyfile(binary, built / filename)
            shutil.rmtree(dest)

        install(built, filenames, args.out)
    if args.licenses:
        origins = ["Built natively from the source archives pinned for Linux ARM64:", ""]
        origins += [f"- `{core['name']}`: {core['linux_arm64_source']['url']}" for core in cores]
        write_licenses(origins, cores, args.cache, args.licenses, "linux_arm64_source")


def get_version(path):
    class SystemInfo(ctypes.Structure):
        _fields_ = [
            ("name", ctypes.c_char_p), ("version", ctypes.c_char_p),
            ("extensions", ctypes.c_char_p), ("need_fullpath", ctypes.c_bool),
            ("block_extract", ctypes.c_bool),
        ]

    try:
        library = ctypes.CDLL(str(path.resolve()))
        get_info = library.retro_get_system_info
        get_info.argtypes = [ctypes.POINTER(SystemInfo)]
        get_info.restype = None
        info = SystemInfo()
        get_info(ctypes.byref(info))
        return " ".join((info.version or b"").decode("utf-8", errors="replace").split())
    except (AttributeError, OSError):
        return ""


def write_catalog(args, cores, filenames, downloads):
    """Sign the exact archives and libraries the package was built from."""
    directory = args.catalog
    directory.mkdir(parents=True, exist_ok=True)
    catalog = directory / "core-catalog.ini"
    sections = ["[catalog]", "version = 1", f"platform = {args.platform}"]
    for core, filename in zip(cores, filenames):
        url, digest, size, member = downloads[filename]
        binary = args.out / filename
        # A package can carry a different build of a core than the archive it lists.
        digest_listed = core.get("windows_buildbot_sha256") if args.platform == "windows-x86_64" else None
        version = (get_version(binary)
                   if args.platform == host_platform() and not digest_listed else "")
        sections += [
            "", f"[{core['name']}]", f"url = {url}",
            f"archive_sha256 = {digest}", f"archive_bytes = {size}", f"archive_member = {member}",
            f"binary_sha256 = {digest_listed or sha256_file(binary)}", f"version = {version or 'Buildbot package'}",
            f"license = {core['license']}",
            f"license_sha256 = {sha256_file(args.licenses / (core['name'] + '.txt'))}",
        ]
    catalog.write_bytes(("\n".join(sections) + "\n").encode("utf-8"))

    with tempfile.TemporaryDirectory(prefix="retroz-catalog-key-") as temp:
        key = str(Path(temp) / "private.pem")
        subprocess.run(["openssl", "genpkey", "-algorithm", "RSA", "-pkeyopt",
                        "rsa_keygen_bits:3072", "-out", key], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        command = ["openssl", "rsa" if args.platform.startswith("macos-") else "pkey",
                   "-in", key, "-outform", "DER", "-out", str(directory / "public.der")]
        command.append("-RSAPublicKey_out" if args.platform.startswith("macos-") else "-pubout")
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["openssl", "dgst", "-sha256", "-sign", key, "-out",
                        str(directory / "core-catalog.sig"), str(catalog)], check=True)
    print(f"fetch-cores: signed {catalog}", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--out", type=Path, help="directory to put the verified cores in")
    parser.add_argument("--licenses", type=Path, help="directory to put the core licenses in")
    parser.add_argument("--catalog", type=Path, help="sign a download list into this directory")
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

    if args.catalog and (not args.licenses or not args.out or args.print_hashes):
        parser.error("--catalog needs --out and --licenses")
    lock = load_lock(args.lock)
    source = lock.get("sources", {}).get(args.platform)
    if not source:
        fail(f"cores.lock.json has no cores for platform '{args.platform}'")
    ext = library_extension(args.platform)
    latest = source.get("latest")
    build = source.get("build_from_source")
    build_names = source.get("build")
    cores = [c for c in lock.get("cores", [])
             if (not build_names or c["name"] in build_names)
             and ((latest and c.get("macos_nightly", True)) or args.print_hashes
                  or args.platform in c["files"] or (build and "linux_arm64_source" in c))]
    if not cores:
        fail(f"cores.lock.json has no verified cores for platform '{args.platform}'")
    filenames = [f"{c['name']}_libretro{ext}" for c in cores]

    if build:
        if args.print_hashes or args.catalog:
            fail("there is no fixed buildbot archive for Linux ARM64")
        build_arm_cores(args, cores, filenames)
        install_core_data(cores, args.cache, args.out)
        return

    if latest:
        if args.print_hashes:
            fail(f"the cores for {args.platform} aren't pinned")
        with tempfile.TemporaryDirectory(prefix="retroz-cores-") as temp:
            built, downloads = fetch_latest(latest, filenames, temp)
            install(Path(temp), filenames, args.out)
        install_core_data(cores, args.cache, args.out)
        if args.licenses:
            write_licenses([f"The binaries are libretro's builds from {latest}. Only their "
                            "signatures were replaced, to go into the app:", "", *built],
                           cores, args.cache, args.licenses)
        if args.catalog:
            write_catalog(args, cores, filenames, downloads)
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
                    build = core.get("windows_build") or BUILDBOT_BUILD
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
                    if "windows_build" not in core:
                        continue  # libretro's archive doesn't record this core's commit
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
            write_licenses(origin, cores, args.cache, staged_licenses,
                           release_notices=release_notices)
            if mesen:
                shutil.copyfile(release_notices / "mesen-toolchain.txt",
                                staged_licenses / "mesen-toolchain.txt")
            shutil.copytree(staged_licenses, args.licenses, dirs_exist_ok=True)
        install(extracted, filenames, args.out)
    install_core_data(cores, args.cache, args.out)
    if args.catalog:
        # The list offers libretro's own builds, including of cores this package gets elsewhere.
        downloads = {filename: (source["url"], source["sha256"], source["size"],
                                f"{source['member_dir']}/{filename}") for filename in filenames}
        write_catalog(args, cores, filenames, downloads)


if __name__ == "__main__":
    main()
