"""Raise an unhandled exception in a test core and check retroZ's local report."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile


def main():
    exe, core, rom, arch = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="retroz-crash-test-") as profile:
        result = subprocess.run([exe, "--headless", "--frames", "1", "--core", core,
                                 "--data-dir", profile, rom],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20)
        reports = list((Path(profile) / "crashes").glob("retroz-*.txt"))
        if result.returncode == 0 or len(reports) != 1:
            sys.stderr.buffer.write(result.stdout)
            raise SystemExit(f"Expected a failed process and one local report, got {result.returncode} and {reports}")
        report = reports[0].read_text(encoding="utf-8")
        print(report, end="")
        for text in (rf"\bon Windows {re.escape(arch)}\b", "Exception code 0xe0525a01",
                     r"retroz_crashcore\.dll\+0x[0-9a-f]+",
                     r"retroz\.exe\+0x[0-9a-f]+"):
            if not re.search(text, report, re.IGNORECASE):
                raise SystemExit(f"Crash report is missing {text}")
        if profile in report:
            raise SystemExit("Crash report includes a full profile path")


if __name__ == "__main__":
    main()
