#!/usr/bin/env python3
"""Check the staged release payload and record the source of its executable files."""

import argparse
import os
import re
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
LAYOUTS = {
    "linux": ("usr/bin/retroz", "usr/share/licenses/retroz", "LICENSE", "third-party/SDL3.txt", "cores"),
    "macos": ("Contents/MacOS/retroz", "Contents/Resources", "LICENSE.txt", "SDL-LICENSE.txt", "core-licenses"),
    "windows": ("retroz.exe", "licenses", "retroZ.txt", "third-party/SDL3.txt", "cores"),
}
ROM_SUFFIXES = {
    ".32x", ".3ds", ".3dsx", ".7z", ".a26", ".a78", ".bin", ".bs", ".cdi", ".cci", ".chd",
    ".ciso", ".cso", ".cue", ".d64", ".dol", ".dsi", ".elf", ".fds", ".fig", ".gb", ".gba", ".gbc", ".gcm",
    ".gcz", ".gen", ".gg", ".gdi", ".ids", ".img", ".iso", ".lnx", ".m3u", ".mdf", ".n64",
    ".nds", ".nes", ".ngc", ".ngp", ".nro", ".nsp", ".pbp", ".pce", ".rom", ".rpx", ".rvz",
    ".sfc", ".sgx", ".smc", ".smd", ".sms", ".swc", ".tgc", ".unf", ".unif", ".v64", ".vb",
    ".wad", ".wbfs", ".wia", ".ws", ".wsc", ".wua", ".wud", ".wux", ".xci", ".z64", ".zip",
    ".zso",
}
CORE = re.compile(r"(.+)_libretro\.(?:so|dylib|dll)$", re.IGNORECASE)
MSVC_RUNTIME = re.compile(r"(?:concrt|msvcp|vccorlib|vcomp|vcruntime)\d+[a-z0-9_]*\.dll")
SOURCE_ROW = re.compile(r"^\| ([\w+-]+) \| [^|]+ \| (https://[^\s|]+) \|$", re.MULTILINE)


def require_file(path):
    if not path.is_file() or path.stat().st_size == 0:
        raise ValueError(f"missing or empty file: {path}")


def require_source_notice(path):
    require_file(path)
    if "https://" not in path.read_text(encoding="utf-8"):
        raise ValueError(f"source notice has no HTTPS link: {path}")


def revision(path):
    if not (path / ".git").exists():
        # checkout uses an archive on runners without Git at checkout time.
        sha = os.environ.get("GITHUB_SHA", "")
        if path == ROOT and os.environ.get("GITHUB_ACTIONS") == "true" and re.fullmatch(r"[0-9a-f]{40}", sha):
            return sha
        raise ValueError(f"source checkout is missing its Git revision: {path}")
    return subprocess.check_output(
        ["git", "-C", str(path), "rev-parse", "--verify", "HEAD"], text=True
    ).strip()


def payload_files(payload, core_free):
    if not payload.is_dir():
        raise ValueError(f"payload is not a directory: {payload}")
    files = sorted(path.relative_to(payload) for path in payload.rglob("*") if path.is_file())
    for path in files:
        parts = {part.lower() for part in path.parts[:-1]}
        suffix = path.suffix.lower()
        if suffix in ROM_SUFFIXES or parts & {"bios", "roms", "test-roms"}:
            raise ValueError(f"game, BIOS or archive file in package: {path}")
        if suffix == ".md":
            # Mega Drive cartridges also use .md. Package Markdown is ordinary text.
            with (payload / path).open("rb") as stream:
                if b"\0" in stream.read(4096):
                    raise ValueError(f"binary file with a .md extension in package: {path}")
        if core_free and CORE.fullmatch(path.name):
            raise ValueError(f"core binary in a core-free package: {path}")
    return files


def record_sources(args, files):
    executable, license_dir, license_name, sdl_license, core_license_dir = LAYOUTS[args.layout]
    licenses = args.payload / license_dir
    core_licenses = licenses / core_license_dir
    require_file(args.payload / executable)
    require_file(licenses / license_name)
    require_file(licenses / sdl_license)
    sources = [
        ("retroZ", f"https://github.com/s4njee/retroZ/tree/{revision(ROOT)}", license_name),
        ("SDL3", f"https://github.com/libsdl-org/SDL/tree/{revision(args.sdl_source)}", sdl_license),
    ]
    if args.layout == "linux":
        runtime_license = "third-party/AppImage-runtime.txt"
        require_file(licenses / runtime_license)
        sources.append(("AppImage runtime", args.appimage_source, runtime_license))

    optional_lib_dir = "" if args.layout == "macos" else "third-party/"
    core_sources = None
    for path in files:
        lower = path.name.lower()
        if path.suffix.lower() not in {".dll", ".dylib", ".so", ".exe"} and ".so." not in lower:
            continue
        core = CORE.fullmatch(path.name)
        if core:
            if core_sources is None:
                manifest = core_licenses / "CORES.md"
                require_file(manifest)
                core_sources = dict(SOURCE_ROW.findall(manifest.read_text(encoding="utf-8")))
            name = core[1]
            require_file(core_licenses / f"{name}.txt")
            if name not in core_sources:
                raise ValueError(f"missing source link for {path}")
            sources.append((path.name, core_sources[name], f"{core_license_dir}/{name}.txt"))
        elif lower.startswith(("librashader.", "rashader.")):
            license_file = optional_lib_dir + "librashader-MPL-2.0.txt"
            notice = optional_lib_dir + "librashader-source.md"
            require_file(licenses / license_file)
            require_source_notice(licenses / notice)
            sources.append((path.name, notice, license_file))
        elif lower.startswith(("libretroz-video.", "retroz-video.")):
            license_file = optional_lib_dir + "FFmpeg-LGPL-2.1.txt"
            notice = optional_lib_dir + "FFmpeg-source.md"
            require_file(licenses / license_file)
            require_source_notice(licenses / notice)
            require_file(licenses / (optional_lib_dir + "FFmpeg-build.sh"))
            sources.append((path.name, notice, license_file))
        elif lower not in {"retroz.exe", "retroz launcher.exe", "sdl3.dll"} and not MSVC_RUNTIME.fullmatch(lower):
            raise ValueError(f"unrecorded executable or shared library: {path}")

    lines = ["# Sources", "", "| Component | Source | License file |", "| --- | --- | --- |"]
    lines.extend(f"| {name} | [{source}]({source}) | [{license_file}]({license_file}) |"
                 for name, source, license_file in sources)
    (licenses / "SOURCES.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("payload", type=Path)
    parser.add_argument("--layout", choices=LAYOUTS)
    parser.add_argument("--sdl-source", type=Path)
    parser.add_argument("--appimage-source")
    parser.add_argument("--core-free", action="store_true")
    args = parser.parse_args()
    if args.layout and not args.sdl_source:
        parser.error("--layout requires --sdl-source")
    if args.layout == "linux" and not args.appimage_source:
        parser.error("the Linux layout requires --appimage-source")
    try:
        files = payload_files(args.payload, args.core_free)
        if args.layout:
            record_sources(args, files)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Package audit failed: {error}\n")
    print(f"Package audit passed for {args.payload} ({len(files)} files)")


if __name__ == "__main__":
    main()
