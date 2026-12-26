#!/usr/bin/env python3
"""tools/make_seed_records.py refuses a seed.json that lacks a picture key, the handle or a weight plate, or has a wrong
id, and writes nothing then. It runs on a temp copy of the script and seed.json."""
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[4]
OUTPUT = "firmware/components/journal/include/journal/model/seed_records.inc"


def run(change):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        for part in ("firmware/tools", "protocol", str(Path(OUTPUT).parent)):
            (root / part).mkdir(parents=True)
        shutil.copy(REPO / "firmware/tools/make_seed_records.py", root / "firmware/tools")
        records = json.loads((REPO / "protocol/seed.json").read_text(encoding="utf-8"))["records"]
        (root / "protocol/seed.json").write_text(json.dumps({"records": change(records)}), encoding="utf-8")
        done = subprocess.run([sys.executable, "-I", str(root / "firmware/tools/make_seed_records.py")],
                              capture_output=True, text=True)
        written = (root / OUTPUT).read_text() if (root / OUTPUT).exists() else None
        return done.returncode, done.stderr, written


def without(test):
    return lambda records: [r for r in records if not test(r)]


def with_wrong_id(records):
    records[0]["id"] = "0" * 32
    return records


code, errors, written = run(lambda records: records)
assert code == 0, errors
assert written == (REPO / OUTPUT).read_text(), "seed_records.inc is not what seed.json gives"
for change, fault in [
    (without(lambda r: r["data"].get("picture") == "shrugs"), "no exercise shrugs"),
    (without(lambda r: r["kind"] == "handle"), "no handle record"),
    (without(lambda r: r["kind"] == "weight_chip" and r["data"]["weight_g"] == 500), "fewer than two weight_chip"),
    (with_wrong_id, "is not seed_id"),
]:
    code, errors, written = run(change)
    assert code == 1 and fault in errors and written is None, (fault, code, errors)
print("make_seed_records_test ok")
