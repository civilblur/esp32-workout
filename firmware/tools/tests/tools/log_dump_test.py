#!/usr/bin/env python3
"""tools/log_dump.py on the partition image the host tests wrote (tests/host/logbook/logbook_test.cpp, "the dump
image"): the firmware's own bytes, decoded oldest first, the torn record skipped. Run by tools/test-host.sh after the
host tests:  python3 -I tools/tests/tools/log_dump_test.py <image>"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent.parent  # firmware/


def main(argv):
    image = Path(argv[1])
    env = dict(os.environ, TZ="UTC")
    result = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "log_dump.py"), str(image)],
                            capture_output=True, text=True, env=env, check=False)
    lines = result.stdout.splitlines()
    failures = []

    def check(condition, message):
        if not condition:
            failures.append(message)

    check(result.returncode == 0, f"exit {result.returncode}: {result.stderr}")
    check(len(lines) == 204, f"{len(lines)} lines, not 203 records and the summary")
    if len(lines) == 204:
        check(lines[0] == "up 0d00:00:05            boot         boot reset=power on fw=343804a", f"first: {lines[0]!r}")
        check(lines[1] == "prev 0d00:00:42          crash_line   I wifi: connected to Skarpnäck", f"second: {lines[1]!r}")
        check(lines[2] == "2026-12-07 07:30:00 UTC  clock_set    clock set by date header", f"third: {lines[2]!r}")
        check(lines[3].endswith("crash_line   record 000000"), f"fourth: {lines[3]!r}")
        check(lines[202].endswith("crash_line   record 000199"), f"last record: {lines[202]!r}")
        check(not any("wifi lost" in line for line in lines), "the torn record was shown")
        check(lines[203] == "log_dump: 203 records in 2 of 4 sectors, 1 torn record skipped", f"summary: {lines[203]!r}")
    bad = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "log_dump.py"), str(ROOT / "tools" / "log_dump.py")],
                         capture_output=True, text=True, check=False)
    check(bad.returncode == 1 and "not a whole number" in bad.stderr, "a file that is not a partition image is refused")
    for failure in failures:
        print(f"log_dump_test: {failure}", file=sys.stderr)
    if failures:
        return 1
    print("log_dump_test ok")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
