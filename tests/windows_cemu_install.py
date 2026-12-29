"""Check that Windows sharing violations preserve the installed Cemu core and receipt."""

import json
import msvcrt
from pathlib import Path
import runpy
import tempfile


ROOT = Path(__file__).resolve().parents[1]
INSTALLER = runpy.run_path(str(ROOT / "tools/install-cemu.py"))
NAME = "cemu_libretro.dll"
STAMP = INSTALLER["STAMP"]
install = INSTALLER["install"]


def main():
    with tempfile.TemporaryDirectory(prefix="retroz-cemu-test-") as scratch:
        destination = Path(scratch)
        core = install(b"original", NAME, destination, {"sha256": "original"})
        receipt = destination / STAMP
        old_receipt = receipt.read_bytes()

        for busy in (core, receipt):
            with busy.open("rb"):
                try:
                    install(b"replacement", NAME, destination, {"sha256": "replacement"})
                except PermissionError:
                    pass
                else:
                    raise AssertionError(f"installer succeeded despite a sharing violation on {busy}")
            assert core.read_bytes() == b"original"
            assert receipt.read_bytes() == old_receipt

        with (destination / ".cemu-install.lock").open("rb") as lock:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            try:
                install(b"replacement", NAME, destination, {"sha256": "replacement"})
            except ValueError as error:
                assert "another Cemu installation" in str(error)
            else:
                raise AssertionError("installer succeeded while another writer held the lock")

        install(b"replacement", NAME, destination, {"sha256": "replacement"})
        assert core.read_bytes() == b"replacement"
        assert json.loads(receipt.read_bytes()) == {"sha256": "replacement"}


if __name__ == "__main__":
    main()
