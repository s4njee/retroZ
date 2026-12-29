#!/usr/bin/env python3
"""Verify the Windows ZIP outside the build tree with a fresh profile."""

import argparse
from contextlib import contextmanager
import ctypes
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import winreg
import zipfile

ROOT = Path(__file__).resolve().parents[2]
RELEASE_VERSION = r"[0-9]+\.[0-9]+\.[0-9]+(?:-rc\.[0-9]+)?"
TAGGED_ARCHIVE = re.compile(rf"retroZ-({RELEASE_VERSION})-windows-x64\.zip", re.IGNORECASE)

GAMES = {
    "loop.sfc": "snes9x",
    "32k-lorom.sfc": "snes9x",
    "loop.nes": "mesen",
    "loop.gb": "gambatte",
    "loop.gba": "mgba",
    "loop.nds": "melondsds",
    "loop.md": "genesis_plus_gx",
    "loop.sms": "genesis_plus_gx",
    "loop.gg": "genesis_plus_gx",
    "loop.32x": "picodrive",
    "sega-cd.cue": "genesis_plus_gx",
}


def verify_versions(package, archive_name, cli, system32, environ):
    reported = re.fullmatch(rf"retroZ ({RELEASE_VERSION})", cli.stdout.strip())
    if cli.returncode or not reported:
        raise ValueError("The packaged --version output is invalid")
    version = reported[1]
    named = TAGGED_ARCHIVE.fullmatch(archive_name)
    if named and named[1] != version:
        raise ValueError(f"The ZIP name says {named[1]}, but --version reports {version}")

    powershell = system32 / "WindowsPowerShell/v1.0/powershell.exe"
    script = """
        $ErrorActionPreference = 'Stop'
        'retroz.exe', 'retroZ Launcher.exe' | ForEach-Object {
            $info = (Get-Item -LiteralPath $_).VersionInfo
            [PSCustomObject]@{ Name = $_; File = $info.FileVersion;
                Product = $info.ProductVersion; Prerelease = $info.IsPreRelease }
        } | ConvertTo-Json -Compress
    """
    result = subprocess.run([str(powershell), "-NoProfile", "-NonInteractive", "-Command", script],
                            cwd=package, env=environ, check=True, capture_output=True, timeout=30)
    for executable in json.loads(result.stdout):
        if executable["File"] != version or executable["Product"] != version:
            raise ValueError(f"{executable['Name']} file and product versions must both be {version}")
        if executable["Prerelease"] != ("-rc." in version):
            raise ValueError(f"{executable['Name']} prerelease flag does not match {version}")
    return version


def verify_signatures(package, system32):
    powershell = system32 / "WindowsPowerShell/v1.0/powershell.exe"
    script = """
        $ErrorActionPreference = 'Stop'
        Import-Module (Join-Path $PSHOME 'Modules/Microsoft.PowerShell.Security/Microsoft.PowerShell.Security.psd1')
        $signatures = Get-AuthenticodeSignature -LiteralPath 'retroz.exe', 'retroZ Launcher.exe'
        if (@($signatures).Count -ne 2) { throw 'Both Windows executables require signatures.' }
        foreach ($signature in $signatures) {
            if ($signature.Status -ne 'Valid' -or $signature.SignatureType -ne 'Authenticode' -or
                !$signature.TimeStamperCertificate) {
                throw "Expected a valid timestamped Authenticode signature on $($signature.Path): $($signature.Status)"
            }
        }
        if (@($signatures | ForEach-Object { $_.SignerCertificate.Thumbprint } |
                Select-Object -Unique).Count -ne 1) {
            throw 'The Windows executables must use the same signing certificate.'
        }
    """
    environ = {name: value for name, value in os.environ.items() if name.upper() != "PSMODULEPATH"}
    result = subprocess.run([str(powershell), "-NoProfile", "-NonInteractive", "-Command", script],
                            cwd=package, env=environ, capture_output=True, text=True, errors="replace", timeout=60)
    if result.returncode:
        raise ValueError(f"Could not verify the stable ZIP's Windows signatures: {result.stderr.strip()}")


def matches_licenses(text, pinned):
    """Whether text is the pinned license, or the two of them that fetch-cores.py joined."""
    def digest(part):
        return hashlib.sha256(part).hexdigest()

    if len(pinned) == 1:
        return digest(text) == pinned[0]["sha256"]
    breaks = [match.start() for match in re.finditer(rb"(?=\n\n)", text)]
    return any(digest(text[:at]) == pinned[0]["sha256"] and
               digest(text[at + 2:]) == pinned[1]["sha256"] for at in breaks)


def verify_dlls(bundle, package):
    lock = json.loads((ROOT / "cores.lock.json").read_text(encoding="utf-8"))
    platform = "windows-x86_64"
    expected = {
        f"{core['name']}_libretro.dll": core
        for core in lock["cores"] if platform in core["files"]
    }
    cores = bundle / "cores"
    actual = {dll.name for dll in cores.glob("*.dll")}
    if actual != expected.keys():
        raise ValueError(f"Core DLLs differ from the lock: {actual ^ expected.keys()}")

    notices = bundle / "licenses/cores"
    inventory = (notices / "CORES.md").read_text(encoding="utf-8").splitlines()
    if (any(not (entry.get("windows_archive") or entry.get("windows_source"))
            for entry in expected.values())
            and not any(lock["sources"][platform]["url"] in line for line in inventory)):
        raise ValueError("Core inventory is missing the Windows source archive reference")
    free_library = ctypes.WinDLL("kernel32").FreeLibrary
    free_library.argtypes = [ctypes.c_void_p]
    free_library.restype = ctypes.c_int
    with os.add_dll_directory(str(package)):
        for name, entry in expected.items():
            expected_hash = entry["files"][platform]
            core_name = entry["name"]
            row = f"| {core_name} | {entry['license']} | {entry['source']} |"
            version = f"- `{name}` {entry.get('windows_build', 'libretro buildbot build')}, SHA-256 `{expected_hash}`"
            if row not in inventory or version not in inventory:
                raise ValueError(f"Core inventory is missing the license, source or build for {core_name}")
            release = entry.get("windows_archive")
            if release and f"  [Upstream release archive]({release['url']})" not in inventory:
                raise ValueError(f"Core inventory is missing the upstream release archive for {core_name}")
            source_build = entry.get("windows_source")
            if source_build:
                toolchain = source_build["toolchain"]
                record = f"  [Build toolchain]({toolchain['url']}), SHA-256 `{toolchain['sha256']}`"
                if f"  [Source archive]({source_build['url']})" not in inventory or record not in inventory:
                    raise ValueError(f"Core inventory is missing the source archive or compiler for {core_name}")
                with (notices / f"{core_name}-toolchain.txt").open("rb") as notice_file:
                    digest = hashlib.file_digest(notice_file, "sha256").hexdigest()
                if digest != toolchain["license"]["sha256"]:
                    raise ValueError(f"Toolchain notice for {core_name} differs from the lock")
            revision = entry.get("windows_revision")
            source = f"{entry['source'].rstrip('/')}/commit/{revision}"
            if "windows_build" in entry and (not revision or f"  [Source commit]({source})" not in inventory):
                raise ValueError(f"Core inventory is missing the exact source commit for {core_name}")
            pinned = [release["license"] if release else entry["license_file"]]
            if not release and "license_text" in entry:
                pinned.append(entry["license_text"])
            if not matches_licenses((notices / f"{core_name}.txt").read_bytes(), pinned):
                raise ValueError(f"License for {core_name} differs from the lock")
            with (cores / name).open("rb") as source:
                digest = hashlib.file_digest(source, "sha256").hexdigest()
            if digest != expected_hash:
                raise ValueError(f"{name} differs from the lock")
            core = ctypes.CDLL(str(cores / name))
            try:
                if core.retro_api_version() != 1:
                    raise ValueError(f"{name} has an unsupported libretro API")
                for export in ("retro_get_system_info", "retro_load_game", "retro_run"):
                    getattr(core, export)
            finally:
                free_library(core._handle)
    return len(expected)


@contextmanager
def drive_alias(path, system32):
    """Expose the temporary test tree under an unused drive letter."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetLogicalDrives.restype = ctypes.c_uint32
    drives = kernel.GetLogicalDrives()
    if not drives:
        raise ctypes.WinError(ctypes.get_last_error())
    letter = next((f"{chr(ord('A') + index)}:" for index in range(25, 4, -1)
                   if not drives & (1 << index)), None)
    if letter is None:
        raise ValueError("No free Windows drive letter for the portable relocation test")
    subst = str(system32 / "subst.exe")
    subprocess.run([subst, letter, str(path)], check=True, timeout=20)
    try:
        yield Path(letter + "\\")
    finally:
        subprocess.run([subst, letter, "/D"], check=True, timeout=20)


def legacy_shader_override(data, shader):
    # Earlier retroZ used the absolute preset path as the FNV-1a key.
    digest = 0xCBF29CE484222325
    for byte in str(shader).encode("utf-8"):
        digest = ((digest ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    tuned = data / "shaders/tuned"
    tuned.mkdir(parents=True)
    old = tuned / f"{shader.stem}-{digest:016x}.slangp"
    old.write_text('#reference "../../../shaders/handheld/lcd3x.slangp"\nbrighten_lcd = 5.0\n',
                   encoding="utf-8")
    return old


def user_profile_files():
    roaming = ctypes.create_unicode_buffer(260)
    # Use the same Windows folder as SDL_GetPrefPath, without creating it.
    csidl_appdata, dont_verify = 0x001A, 0x4000
    result = ctypes.windll.shell32.SHGetFolderPathW(None, csidl_appdata | dont_verify,
                                                  None, 0, roaming)
    if result != 0 or not roaming.value:
        raise ValueError(f"Cannot resolve the Windows roaming profile (0x{result & 0xffffffff:08x})")
    directory = Path(roaming.value) / "retroZ/retroZ"
    return {path.relative_to(directory): path.stat().st_mtime_ns
            for path in directory.rglob("*") if path.is_file()}


def test_archive(archive, logs, windowed, work, cross_drive, relocation_root, previous_exe,
                 check_default_profile, software_gl, test_core_bundle, report):
    release = TAGGED_ARCHIVE.fullmatch(archive.name)
    tagged = release is not None
    package = work / "retroZ package ñ"
    with zipfile.ZipFile(archive) as zipped:
        zipped.extractall(package)
    exe = package / "retroz.exe"
    if not exe.is_file():
        raise ValueError("ZIP is missing retroz.exe at its root")
    forbidden = {".sfc", ".nes", ".gba", ".bin", ".bios", ".cfg", ".srm", ".pdb"}
    excluded_dlls = {"opengl32.dll", "libgallium_wgl.dll", "retroz-video.dll", "libretroz-video.dll"}
    unexpected = [path for path in package.rglob("*")
                  if path.is_file() and (path.name.lower() in excluded_dlls
                                         or (path.suffix.lower() in forbidden
                                             and "shaders" not in path.relative_to(package).parts))]
    if unexpected:
        raise ValueError(f"ZIP contains unexpected files: {unexpected}")
    report(f"Passed package-contents: checked the release layout in {package.name}")
    system32 = Path(os.environ["SystemRoot"]) / "System32"
    if release and "-rc." not in release[1].lower():
        verify_signatures(package, system32)
        report("Passed authenticode: both executables have valid timestamped signatures from the same signer")
    roms = work / "test ROMs"
    profile = work / "player data"
    if tagged:
        bundled = [path for path in package.rglob("*.dll") if path.name.lower().endswith("_libretro.dll")
                   or any(part.lower() == "cores" for part in path.relative_to(package).parts[:-1])]
        if bundled:
            raise ValueError(f"Tagged ZIP contains libretro core DLLs: {bundled}")
        report("Passed core-free: tagged ZIP contains no libretro core DLLs")
        if test_core_bundle is None:
            raise ValueError("Pass --test-core-bundle to test a tagged ZIP with separately installed cores")
        count = verify_dlls(test_core_bundle, package)
        verified_cores = test_core_bundle / "cores"
        core_dir = profile / "cores"
        core_source = "separately installed"
    else:
        if test_core_bundle is not None:
            raise ValueError("Development ZIPs must be tested with their bundled cores")
        count = verify_dlls(package, package)
        core_dir = package / "cores"
        verified_cores = core_dir
        core_source = "bundled"
    report(f"Passed core-inventory: {count} {core_source} x64 core DLLs, licenses and source references")
    with (verified_cores / "mesen_libretro.dll").open("rb") as source:
        report(f"Mesen SHA-256 {hashlib.file_digest(source, 'sha256').hexdigest()}")

    subprocess.run([sys.executable, str(ROOT / "tools/make-test-roms.py"), str(roms)],
                   cwd=work, check=True, timeout=45)
    # These cases should run with the package and the system DLLs available on a normal desktop.
    environ = os.environ.copy()
    environ["PATH"] = str(system32)
    environ["SDL_AUDIO_DRIVER"] = "dummy"
    environ.pop("RETROZ_VIDEO_LIBRARY", None)
    if software_gl is not None:
        for name in ("opengl32.dll", "libgallium_wgl.dll"):
            if not (software_gl / name).is_file():
                raise ValueError(f"Software OpenGL is missing {software_gl / name}")
        environ["PATH"] += os.pathsep + str(software_gl)
        environ["SDL_OPENGL_LIBRARY"] = str(software_gl / "opengl32.dll")
        environ["GALLIUM_DRIVER"] = "llvmpipe"
        environ["LP_NUM_THREADS"] = "4"

    def run(label, *args, program=exe, data_dir=profile, overrides=None):
        profile_args = ["--data-dir", str(data_dir)] if data_dir else []
        result = subprocess.run(
            [str(program), *profile_args, "--verbose", *args],
            cwd=work, env=environ | (overrides or {}), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            encoding="utf-8", errors="replace", timeout=60,
        )
        (logs / f"{label}.log").write_text(result.stdout, encoding="utf-8")
        return result

    version = verify_versions(package, archive.name, run("version", "--version"), system32, environ)
    report(f"Version {version}")
    report(f"Passed executable-version: Windows properties and CLI report {version}")

    if tagged:
        result = run("uninstalled-core", "--headless", "--frames", "1", str(roms / "loop.nes"))
        if not result.returncode or "mesen_libretro.dll" not in result.stdout or str(core_dir) not in result.stdout:
            raise ValueError(f"Expected core installation instructions, see {logs / 'uninstalled-core.log'}")
        report("Passed uninstalled-core: the tagged app told the player where to install Mesen")
        shutil.copytree(verified_cores, core_dir)

    invalid_dll = work / "invalid core.dll"
    invalid_dll.write_text("This file is not a libretro DLL.", encoding="ascii")
    loader_cases = [
        ("missing-core", work / "missing core.dll", "The core file does not exist"),
        ("invalid-core", invalid_dll, "is not a valid Windows DLL"),
    ]
    x86_dll = system32.parent / "SysWOW64/version.dll"
    if x86_dll.is_file():
        loader_cases.append(("wrong-architecture", x86_dll, "uses a different Windows CPU architecture"))
    else:
        report("Unavailable wrong-architecture: the Windows x86 system DLL is absent")
    for label, dll, message in loader_cases:
        result = run(label, "--headless", "--frames", "1", "--core", str(dll),
                     str(roms / "loop.nes"))
        if result.returncode == 0 or str(dll) not in result.stdout or message not in result.stdout:
            raise ValueError(f"Expected an actionable core error, see {logs / (label + '.log')}")
        report(f"Passed {label}: actionable core diagnostic")

    result = run("opengl-unavailable", "--frames", "1", overrides={"SDL_VIDEO_DRIVER": "dummy"})
    if result.returncode != 1 or "OpenGL 3.3-capable graphics driver" not in result.stdout:
        raise ValueError(f"Expected a graphics driver diagnostic, see {logs / 'opengl-unavailable.log'}")
    report("Passed opengl-diagnostic: actionable error when graphics initialization fails")

    missing_bios = run("sega-cd-missing-bios", "--headless", "--frames", "1",
                       str(roms / "sega-cd.cue"))
    if missing_bios.returncode == 0 or "bios_CD_U.bin" not in missing_bios.stdout:
        raise ValueError("Expected a missing BIOS error for Sega CD")
    system = profile / "system"
    system.mkdir(exist_ok=True)
    (system / "bios_CD_U.bin").write_bytes((roms / "sega-cd-system/bios_CD_U.bin").read_bytes())
    report("Passed sega-cd-missing-bios: expected firmware error")

    for game, core in GAMES.items():
        result = run(game, "--headless", "--frames", "120", "--hash", str(roms / game))
        core_path = core_dir / f"{core}_libretro.dll"
        if (result.returncode != 0 or "frames: 120" not in result.stdout
                or not any("Core: " in line and f"({core_path})" in line
                           for line in result.stdout.splitlines())
                or "Error screen initialized" in result.stdout):
            raise ValueError(f"{game} failed, see {logs / (game + '.log')}")
        report(f"Passed {game}: 120 frames using {core_source} {core}")
    report(f"Passed headless-games: all {len(GAMES)} generated game cases completed")

    battery = profile / "saves/genesis/loop.srm"
    expected_battery = battery.read_bytes()
    previous_battery = bytearray(expected_battery)
    # The generated Genesis ROM changes this byte as soon as it boots.
    previous_battery[expected_battery.index(0x5A)] = 0x11
    battery.write_bytes(previous_battery)
    game_args = ("--headless", "--frames", "120", str(roms / "loop.md"))
    with battery.open("rb"):
        locked = run("battery-locked", *game_args)
        if (locked.returncode != 1 or "Could not save SRAM: cannot replace" not in locked.stdout
                or battery.read_bytes() != previous_battery):
            raise ValueError(f"Locked battery save was not preserved and reported, see {logs / 'battery-locked.log'}")
    recovered = run("battery-recovered", *game_args)
    if recovered.returncode or battery.read_bytes() != expected_battery:
        raise ValueError(f"Battery save could not be written after unlock, see {logs / 'battery-recovered.log'}")
    report("Passed battery-recovery: locked save preserved and updated after unlock")

    blocked_profile = work / "blocked profile"
    blocked_profile.mkdir()
    (blocked_profile / "retroz.log").mkdir()
    result = run("unwritable-profile", "--headless", "--frames", "1", str(roms / "loop.nes"),
                 data_dir=blocked_profile)
    if (not result.returncode or f"Cannot write to data folder {blocked_profile}" not in result.stdout
            or "Choose a writable folder with --data-dir" not in result.stdout):
        raise ValueError(f"Unwritable profile was not reported, see {logs / 'unwritable-profile.log'}")
    report("Passed unwritable-profile: actionable data-folder error")

    nest = profile / "cores"
    configured = work / "configured cores"
    for directory in (nest, configured):
        if directory != core_dir:
            directory.mkdir()
            shutil.copyfile(core_dir / "mesen_libretro.dll", directory / "mesen_libretro.dll")
    config_path = profile / "retroz.cfg"
    config_path.write_text(f"[paths]\ncores={configured}\n", encoding="utf-8")
    for label, directory in (("configured-core", configured), ("user-core", nest)):
        result = run(label, "--headless", "--frames", "120", str(roms / "loop.nes"))
        if result.returncode or f"({directory / 'mesen_libretro.dll'})" not in result.stdout:
            raise ValueError(f"Core search order changed, see {logs / (label + '.log')}")
        config_path.unlink(missing_ok=True)
    report(f"Passed core-search-order: configured, user and {core_source} core lookups checked")

    if previous_exe:
        old_profile = work / "previous profile"
        upgrade_profile = work / "upgrade profile"
        game = str(roms / "loop.md")
        args = ("--frames", "120", "--hash", game)
        if windowed:
            old_profile.mkdir()
            (old_profile / "retroz.cfg").write_text("[saves]\nauto_state=1\n", encoding="utf-8")
        else:
            args = ("--headless", *args)
        if tagged:
            shutil.copytree(core_dir, old_profile / "cores")
        result = run("upgrade-previous", *args, program=previous_exe, data_dir=old_profile)
        previous_save = old_profile / "saves/genesis/loop.srm"
        if result.returncode or not previous_save.is_file():
            raise ValueError(f"Previous app did not save, see {logs / 'upgrade-previous.log'}")
        previous_state = previous_save.with_suffix(".zss")
        if windowed and not previous_state.is_file():
            raise ValueError(f"Previous app did not save a state, see {logs / 'upgrade-previous.log'}")
        old_bytes = previous_save.read_bytes()
        old_files = {path: path.stat().st_mtime_ns for path in old_profile.rglob("*") if path.is_file()}
        shutil.copytree(old_profile, upgrade_profile)
        result = run("upgrade-current", *args, data_dir=upgrade_profile)
        expected = upgrade_profile / previous_save.relative_to(old_profile)
        if result.returncode or f"Loaded save {expected}" not in result.stdout:
            raise ValueError(f"Current app did not load the copied save, see {logs / 'upgrade-current.log'}")
        if windowed and f"Loaded state {expected.with_suffix('.zss')} (" not in result.stdout:
            raise ValueError(f"Current app did not load the copied state, see {logs / 'upgrade-current.log'}")
        if (old_bytes != previous_save.read_bytes()
                or any(path.stat().st_mtime_ns != stamp for path, stamp in old_files.items())):
            raise ValueError("Current app wrote to the previous profile")
        report("Passed upgrade-sram: battery save loaded from the copied profile")
        if windowed:
            report("Passed upgrade-state: automatic state loaded from the copied profile")
        else:
            report("Skipped upgrade-state: enable --windowed to exercise automatic states")
    else:
        report("Skipped upgrade-sram: specify --previous-exe to exercise an earlier build")
        report("Skipped upgrade-state: specify --previous-exe and --windowed")

    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SYSTEM\CurrentControlSet\Control\FileSystem") as key:
        try:
            long_paths = winreg.QueryValueEx(key, "LongPathsEnabled")[0] == 1
        except FileNotFoundError:
            long_paths = False
    if long_paths:
        nested = roms / ("long path " + "x" * 90) / ("long path " + "y" * 90)
        nested = nested / ("long path " + "z" * 90)
        nested.mkdir(parents=True)
        long_rom = nested / "日本語 café.nes"
        shutil.copyfile(roms / "loop.nes", long_rom)
        result = run("long-path", "--headless", "--frames", "120", "--hash", str(long_rom))
        if result.returncode or "frames: 120" not in result.stdout:
            raise ValueError(f"Long Unicode ROM path failed, see {logs / 'long-path.log'}")
        report("Passed long-path: long Unicode ROM path opened")
    else:
        report("Unavailable long-path: Windows long paths are disabled")

    if windowed:
        result = run("windowed", "--frames", "120", "--hash", str(roms / "loop.sfc"))
        if result.returncode or "OpenGL " not in result.stdout or "Ran 120 frames" not in result.stdout:
            raise ValueError(f"Windowed smoke test failed, see {logs / 'windowed.log'}")
        if software_gl is not None and "(llvmpipe (" not in result.stdout:
            raise ValueError(f"Expected Mesa llvmpipe, see {logs / 'windowed.log'}")
        report("Passed windowed-opengl: Snes9x ran 120 frames with OpenGL")
        shader = package / "shaders/handheld/lcd3x.slangp"
        (profile / "retroz.cfg").write_text(f"[video]\nshader_preset={shader}\n", encoding="utf-8")
        shader_run = run("shader", "--frames", "120", str(roms / "loop.sfc"))
        if shader_run.returncode or "Ran 120 frames" not in shader_run.stdout:
            raise ValueError(f"Shader smoke test failed, see {logs / 'shader.log'}")
        runtime = package / "librashader.dll"
        if runtime.exists():
            if "Loaded shader preset" not in shader_run.stdout or "Shader preset:" in shader_run.stdout:
                raise ValueError(f"Bundled shader did not load, see {logs / 'shader.log'}")
            report("Passed bundled-shader: the extracted shader runtime loaded the preset")
            disabled = runtime.rename(runtime.with_suffix(".disabled"))
            try:
                shader_run = run("shader-fallback", "--frames", "120", str(roms / "loop.sfc"))
            finally:
                disabled.rename(runtime)
        else:
            report("Unavailable bundled-shader: the ZIP does not contain librashader.dll")
        if (shader_run.returncode or "Ran 120 frames" not in shader_run.stdout
                or "Shader preset:" not in shader_run.stdout):
            raise ValueError(f"Expected the missing shader runtime fallback, see logs in {logs}")
        report("Passed shader-fallback: gameplay continued with the shader runtime absent")
    else:
        for check in ("windowed-opengl", "bundled-shader", "shader-fallback"):
            report(f"Skipped {check}: enable --windowed on a graphics-capable desktop")

    before_portable = user_profile_files() if check_default_profile else None
    (package / "portable.txt").touch()
    portable_roms = package / "games"
    portable_roms.mkdir()
    for name in ("loop.md", "sega-cd.cue", "sega-cd.iso"):
        shutil.copyfile(roms / name, portable_roms / name)
    portable_data = package / "data"
    if tagged:
        shutil.copytree(core_dir, portable_data / "cores")
    firmware = portable_data / "firmware"
    firmware.mkdir(parents=True)
    shutil.copyfile(system / "bios_CD_U.bin", firmware / "bios_CD_U.bin")
    portable_config = portable_data / "retroz.cfg"
    config = "[paths]\nsaves=data/battery\nstates=data/states\nbios=data/firmware\n"
    config += f"[library]\nfolder0={portable_roms if windowed else 'games'}\n"
    if windowed:
        config += "[saves]\nauto_state=1\n"
        config += f"[load]\ndir={portable_roms}\n[recent]\ngame0_dir={portable_roms}\ngame0_file=loop.md\n"
    verify_shader = windowed and (package / "librashader.dll").is_file()
    if verify_shader:
        shader = package / "shaders/handheld/lcd3x.slangp"
        old_override = legacy_shader_override(portable_data, shader)
        config += f"[video]\nshader_preset={shader}\n"
    portable_config.write_text(config, encoding="utf-8")
    if windowed:
        result = run("portable-library", "--frames", "120", data_dir=None)
        saved_config = portable_config.read_text(encoding="utf-8")
        if (result.returncode or not (portable_data / "library.idx").is_file()
                or "folder0 = games" not in saved_config):
            raise ValueError(f"Portable library did not keep its folders, see {logs / 'portable-library.log'}")
        if not {"dir = games", "game0_dir = games"} <= set(saved_config.splitlines()):
            raise ValueError("Portable settings did not keep the Classic loader and recent-game paths")
        if "Videos: retroz-video isn't installed; the library shows stills" not in result.stdout:
            raise ValueError(f"Expected the still-image fallback, see {logs / 'portable-library.log'}")
        report("Passed library-stills: the portable library used stills and saved relative paths")
        if verify_shader:
            copies = [preset for preset in old_override.parent.glob("*.slangp") if preset != old_override]
            if len(copies) != 1 or copies[0].read_bytes() != old_override.read_bytes():
                raise ValueError("Portable mode did not migrate the old shader override")
            moved_override = copies[0].relative_to(package)
    portable_args = ("--headless", "--frames", "120", "--hash")
    result = run("portable-first", *portable_args, str(portable_roms / "loop.md"), data_dir=None)
    save = Path("data/battery/genesis/loop.srm")
    if result.returncode or not (package / save).is_file():
        raise ValueError(f"Portable mode did not save to its configured folder, see {logs / 'portable-first.log'}")
    saved_state = Path("data/states/genesis/loop.zss")
    if windowed:
        result = run("portable-first-state", "--frames", "120", str(portable_roms / "loop.md"), data_dir=None)
        if result.returncode or not (package / saved_state).is_file():
            raise ValueError(f"Portable mode did not save a state, see {logs / 'portable-first-state.log'}")
    moved = work / "moved retroZ"
    shutil.move(package, moved)

    def verify_move(location):
        program = location / exe.name
        game = location / "games/loop.md"
        result = run("portable-moved", *portable_args, str(game), program=program, data_dir=None)
        if result.returncode or f"Loaded save {location / save}" not in result.stdout:
            raise ValueError(f"Portable mode did not follow the program, see {logs / 'portable-moved.log'}")
        disc = location / "games/sega-cd.cue"
        result = run("portable-moved-bios", *portable_args, str(disc), program=program, data_dir=None)
        if result.returncode or "frames: 120" not in result.stdout:
            raise ValueError(f"Portable BIOS did not follow the program, see {logs / 'portable-moved-bios.log'}")
        if windowed:
            result = run("portable-moved-library", "--frames", "120", program=program, data_dir=None)
            if result.returncode or "Library: 2 games" not in result.stdout:
                raise ValueError(f"Portable library did not find its games, see {logs / 'portable-moved-library.log'}")
            if verify_shader and f"Loaded shader overrides {location / moved_override}" not in result.stdout:
                raise ValueError(f"Portable shader override did not load, see {logs / 'portable-moved-library.log'}")
            result = run("portable-moved-state", "--frames", "120", str(game), program=program, data_dir=None)
            if result.returncode or f"Loaded state {location / saved_state} (" not in result.stdout:
                raise ValueError(f"Portable state did not follow the program, see {logs / 'portable-moved-state.log'}")
            report("Passed portable-state: the moved install restored the saved state")
            if verify_shader:
                report("Passed portable-shader: the moved install loaded the migrated shader override")

    if cross_drive:
        with drive_alias(work, system32) as drive:
            verify_move(drive / moved.name)
        report("Passed cross-drive: verified through a temporary Windows drive-letter mapping")
    elif relocation_root:
        with tempfile.TemporaryDirectory(prefix="retroz-relocation-", dir=relocation_root) as temp:
            destination = Path(temp).resolve() / moved.name
            shutil.move(moved, destination)
            verify_move(destination)
        report(f"Passed cross-drive: verified portable relocation from {work.drive} to {relocation_root.drive}")
    else:
        verify_move(moved)
        report("Skipped cross-drive: only same-drive relocation was requested")
    if not windowed:
        for check in ("library-stills", "portable-state", "portable-shader"):
            report(f"Skipped {check}: enable --windowed on a graphics-capable desktop")
    elif not verify_shader:
        report("Unavailable portable-shader: the ZIP does not contain librashader.dll")
    if before_portable is not None:
        after_portable = user_profile_files()
        changed = sorted(path for path in before_portable.keys() | after_portable.keys()
                         if before_portable.get(path) != after_portable.get(path))
        if changed:
            raise ValueError(f"Default profile changed during portable runs: {', '.join(map(str, changed))}")
        report("Passed default-profile: portable runs left the default profile unchanged")
    else:
        report("Skipped default-profile: enable --check-default-profile with other retroZ sessions closed")
    report("Passed portable-relocation: battery save and BIOS followed the install")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--logs", type=Path, required=True)
    parser.add_argument("--windowed", action="store_true")
    relocation = parser.add_mutually_exclusive_group()
    relocation.add_argument("--cross-drive", action="store_true",
                            help="test relocation using a temporary Windows drive-letter mapping")
    relocation.add_argument("--relocate-to", type=Path,
                            help="test relocation into a temporary folder on another drive")
    parser.add_argument("--previous-exe", type=Path,
                        help="verify a copied profile populated by an earlier installed retroz.exe")
    parser.add_argument("--check-default-profile", action="store_true",
                        help="verify no default profile files change while portable tests run")
    parser.add_argument("--software-gl", type=Path,
                        help="run windowed tests with the external Mesa x64 driver in this directory")
    parser.add_argument("--test-core-bundle", type=Path,
                        help="verified fixture root with cores and licenses/cores for tagged ZIPs")
    args = parser.parse_args()
    archive = args.archive.resolve()
    logs = args.logs.resolve()
    logs.mkdir(parents=True, exist_ok=True)
    with (logs / "candidate.log").open("w", encoding="utf-8") as receipt:
        def report(line):
            print(line, file=receipt, flush=True)
            print(line, flush=True)

        report(f"Archive {archive.name}")
        report(f"Windows {platform.win32_edition()} {platform.version()} {platform.machine()}")
        try:
            checksum = archive.with_name(archive.name + ".sha256").read_text(encoding="ascii")
            locked = re.fullmatch(rf"([0-9a-f]{{64}})  {re.escape(archive.name)}\n?", checksum)
            if not locked:
                raise ValueError("ZIP checksum file must identify the exact archive name and digest")
            with archive.open("rb") as source:
                digest = hashlib.file_digest(source, "sha256").hexdigest()
            if digest != locked[1]:
                raise ValueError("ZIP checksum does not match")
            report(f"SHA-256 {digest}")
            report("Passed zip-checksum: candidate matches its checksum file")
            with tempfile.TemporaryDirectory(prefix="retroz-windows-") as temp:
                work = Path(temp).resolve()
                previous_exe = args.previous_exe.resolve(strict=True) if args.previous_exe else None
                software_gl = args.software_gl.resolve(strict=True) if args.software_gl else None
                test_core_bundle = args.test_core_bundle.resolve(strict=True) if args.test_core_bundle else None
                relocation_root = args.relocate_to.resolve(strict=True) if args.relocate_to else None
                if relocation_root and relocation_root.drive.casefold() == work.drive.casefold():
                    raise ValueError("--relocate-to must be on a different drive")
                test_archive(archive, logs, args.windowed or software_gl is not None, work,
                             args.cross_drive, relocation_root, previous_exe,
                             args.check_default_profile, software_gl, test_core_bundle, report)
        except (OSError, ValueError, AttributeError, subprocess.SubprocessError, zipfile.BadZipFile) as error:
            report(f"Failed: {' '.join(str(error).splitlines())}")
            report("Result failed")
            return 1
        report("Result passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
