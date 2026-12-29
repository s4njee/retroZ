"""Windowless CLI coverage for Switch dispatch and explicit libretro overrides."""

from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def main(retroz, core):
    with TemporaryDirectory() as scratch:
        root = Path(scratch)
        game = root / "Switch game.NRO"
        game.write_bytes(b"Test ROM")

        def run(*args):
            return subprocess.run([retroz, "--data-dir", str(root / "data"), *args, str(game)], text=True,
                                  capture_output=True, timeout=15)

        for flags in (["--headless", "--frames", "1"], ["--frames", "1"], ["--hash"]):
            result = run(*flags)
            assert result.returncode == 1 and "Eden runs in its own window" in result.stderr, result
        result = run("--headless", "--frames", "2", "--hash", "--core", core)
        # The explicit core is loaded and gets to decide whether it supports this extension.
        assert result.returncode == 1 and "retroZ Test Core" in result.stderr, result
        assert "This core can't open .nro files" in result.stderr, result


if __name__ == "__main__":
    main(*sys.argv[1:])
