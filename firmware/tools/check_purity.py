#!/usr/bin/env python3
"""Slice purity check. Reads only #include lines. In components/*/src/{model,port,service}/** and
components/*/include/*/{model,port,service}/** it fails on ESP-IDF, FreeRTOS, LVGL, sdkconfig and NVS includes. In every
file under a feature slice's src/ and include/ (ui/ and adapter/ too) it fails on a demo/ include (the demo provider). Root: the repo, or $PURITY_ROOT (the test uses a temp tree).
Exit 0 prints "check_purity ok"."""
import os
import re
import sys
from pathlib import Path

ROOT = Path(os.environ.get("PURITY_ROOT") or Path(__file__).resolve().parent.parent)
PURE_DIRS = ("model", "port", "service")
FEATURE_SLICES = set("app app_shell calendar copy display exercises history home_assistant journal local_time media network reminder routines session settings setup suggestion sync trigger".split())
FORBIDDEN = re.compile(r'^(esp_.*|freertos/.*|(.*/)?FreeRTOS\.h|(.*/)?lvgl\.h|sdkconfig\.h|nvs.*|driver/.*|soc/.*|hal/.*|lwip/.*)$')
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')


def source_files(all_dirs):
    """(slice, path, pure): pure files are in model/port/service; with all_dirs every file of src/ and include/."""
    for comp in sorted((ROOT / "components").glob("*")):
        pure_roots = [comp / "src" / d for d in PURE_DIRS] + [p for inc in comp.glob("include/*") for p in [inc / d for d in PURE_DIRS]]
        bases = [comp / "src", comp / "include"] if all_dirs else pure_roots
        for base in bases:
            for path in sorted(base.rglob("*")):
                if path.suffix in (".h", ".hpp", ".cpp", ".c", ".inc") and path.is_file():
                    yield comp.name, path, any(r in path.parents for r in pure_roots)


def main():
    failures = []
    for slice_name, path, pure in source_files(True):
        for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
            match = INCLUDE.match(line)
            if not match:
                continue
            header = match.group(1)
            rel = path.relative_to(ROOT)
            if pure and FORBIDDEN.match(header):
                failures.append(f"{rel}:{number}: includes {header} (model/port/service stay free of ESP-IDF, FreeRTOS, LVGL)")
            if slice_name in FEATURE_SLICES and header.split("/")[0] == "demo":
                failures.append(f"{rel}:{number}: feature slice {slice_name} includes {header} (features never include demo/)")
    for failure in failures:
        print(failure, file=sys.stderr)
    if failures:
        return 1
    print("check_purity ok")
    return 0


sys.exit(main())
