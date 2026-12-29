"""Test tools/install-dolphin-nightly.py with stand-in downloads: no network, no real core."""

import contextlib
import importlib.util
import io
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest import mock
import urllib.error
import zipfile

FIRST, SECOND = "a1" * 20, "b2" * 20


def zipped(files):
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w") as archive:
        for name, text in files.items():
            archive.writestr(name, text)
    return data.getvalue()


def source(label, **extra):
    return zipped({"dolphin/CMake/ScmRevGen.cmake": 'set(DOLPHIN_VERSION_MAJOR "2612")',
                   "dolphin/Data/Sys/codehandler.bin": label,
                   f"dolphin/Data/Sys/GameSettings/{label}.ini": label,
                   "dolphin/Data/User/other.txt": "not Sys", **extra})


def main(script):
    spec = importlib.util.spec_from_file_location("nightly", script)
    nightly = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(nightly)

    assert nightly.target("linux", "x86_64") == ("linux/x86_64", "dolphin_libretro.so")
    assert nightly.target("darwin", "arm64") == ("apple/osx/arm64", "dolphin_libretro.dylib")
    assert nightly.target("win32", "AMD64") == ("windows/x86_64", "dolphin_libretro.dll")
    try:
        nightly.target("win32", "ARM64")
        raise AssertionError("there is no Windows on Arm build")
    except ValueError:
        pass

    real_core_version = nightly.core_version
    try:
        build = nightly.target()
    except ValueError:  # none for this machine, so go through the steps as one that has it
        build = nightly.target("win32", "AMD64")
    folder, name = build
    core_url = f"{nightly.BUILDBOT}/{folder}/latest/{name}.zip"
    web = {}

    def publish(commit, date):
        core = f"retro_load_game\0dolphin-emu\0{commit}"
        web[core_url] = zipped({name: core}), date

    def download(url, have=None):
        if url not in web:
            raise urllib.error.HTTPError(url, 404, "Not Found", None, None)
        data, date = web[url]
        return (None if have and have == date else data), date

    def core_version(path):  # the stand-in core ends with its commit
        return f"2612.0.1+{path.read_text()[-40:][:10]}"

    def publish_source(commit, archive):
        data = io.BytesIO(archive)
        with zipfile.ZipFile(data, "a") as commented:
            commented.comment = commit.encode()
        web[f"{nightly.ARCHIVE}/{commit[:10]}"] = data.getvalue(), ""

    with TemporaryDirectory() as scratch, mock.patch.object(nightly, "download", download), \
            mock.patch.object(nightly, "core_version", core_version), \
            mock.patch.object(nightly, "target", lambda: build):
        cores = Path(scratch) / "cores"

        def run(*options):
            output = io.StringIO()
            with mock.patch.object(sys, "argv", ["nightly", "--install-to", str(cores), *options]), \
                    contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
                return nightly.main(), output.getvalue()

        def contents():
            return {path.relative_to(cores).as_posix(): path.read_bytes()
                    for path in cores.rglob("*") if path.is_file()}

        # A first install: the core, the data of the commit it was built from, and the stamp.
        publish_source(FIRST, source("first"))
        publish(FIRST, "Monday")
        code, output = run()
        assert code == 0, output
        assert set(contents()) == {name, "dolphin_libretro.json", "dolphin-emu/Sys/codehandler.bin",
                                   "dolphin-emu/Sys/GameSettings/first.ini"}
        stamp = json.loads(contents()["dolphin_libretro.json"])
        assert stamp["commit"] == FIRST and stamp["tag"] == "2612 nightly" and stamp["nightly"]

        # Nothing newer: nothing changes.
        before = contents()
        code, output = run()
        assert code == 0 and "already installed" in output and contents() == before, output

        # A newer build whose data can't be used leaves the working one alone.
        publish(SECOND, "Tuesday")
        publish_source(SECOND, source("bad", **{"dolphin/Data/Sys/../../x": "x"}))
        code, output = run()
        assert code == 1 and "unexpected file" in output and contents() == before, output

        # So does a failure halfway through the swap.
        publish_source(SECOND, source("second"))
        rename = Path.rename

        def failing(path, to):
            if path.name == name and ".dolphin-new-" in str(path):
                raise OSError("in use")
            return rename(path, to)

        with mock.patch.object(Path, "rename", failing):
            code, output = run()
        assert code == 1 and "in use" in output and contents() == before, output

        # So does a core that this system can't load.
        with mock.patch.object(nightly, "core_version", real_core_version):
            code, output = run()
        assert code == 1 and "doesn't load" in output and contents() == before, output

        # The update replaces the data entirely and warns about save states.
        code, output = run()
        assert code == 0 and "Save states" in output, output
        assert "dolphin-emu/Sys/GameSettings/first.ini" not in contents()
        assert contents()["dolphin-emu/Sys/codehandler.bin"] == b"second"

        # A core from a commit GitHub doesn't know gets the newest data.
        publish("d4" * 20, "Wednesday")
        web[f"{nightly.ARCHIVE}/refs/heads/master"] = source("newest"), ""
        code, output = run()
        assert code == 0 and "newest data" in output, output
        assert contents()["dolphin-emu/Sys/codehandler.bin"] == b"newest"

        # Uninstalling leaves other cores, and a Dolphin built from source, alone.
        (cores / "snes9x_libretro.so").write_text("other")
        code, output = run("--uninstall")
        assert code == 0 and set(contents()) == {"snes9x_libretro.so"}, output
        assert not (cores / "dolphin-emu").exists()
        (cores / name).write_text("built")
        (cores / "dolphin_libretro.json").write_text('{"tag": "2609b", "commit": "x"}')
        code, output = run("--uninstall")
        assert code == 0 and (cores / name).exists(), output
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
