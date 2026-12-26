#!/usr/bin/env python3
"""The layout system's sizes-per-layout check (docs/superpowers/specs/2026-12-03-layout-system.md, section 4, check 3).

Every scenario's simulator run appends one JSON object per laid-out card or row to build/sim-shots/layout.json
(JSON Lines: {scenario, layout, index, x, y, width, height, line_tops, value_top}; sim/sim_layout_check.cpp). Within
one family (the scenario's area) and one layout key, every record must have the same height, line tops and value top,
in every state: a card never changes its shape with its state. The UI kit's gallery (ui_kit.*) is left out.

The base's scenarios (smoke, ui_kit, start_up, app_states, setup, app) lay out no cards or rows, so the file is empty
and the tables below hold no rule yet. A feature that adds a card adds its layout key here, with its height made of
the layout tokens (FIXED), or states that it has no one height (AT_LEAST, FREE_HEIGHT); a key with no rule fails.

Usage: python3 tools/check_layout.py [layout.json]   (exit 1 and one line per difference; tools/sim.sh shots runs it)
"""
import json
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TOPS_ONLY = set()  # keys that compare their line tops only

# Keys whose height is one fixed number from the layout tokens (Gap::*, Inset::*, the type roles' line boxes).
FIXED = {"row_trailing": 22,  # a list row's trailing text ("Joining…"): the body role's line box
         "muscle_picture": 120,  # the box standing in for an exercise picture: Size::picture square
         "boot_heading": 16,  # the boot screen's status line heading: the label role's line box
         "boot_reticle": 232,  # the boot screen's reticle box (Boot.dc.html)
         "labelled_value": 22,  # a labelled row's value, under its label: the body role's line box
         "labelled_state": 22,  # a labelled row's state before the chevron: the body role's line box
         "slider_column": 42}  # a slider column: the label role's 16 + Gap::tight 4 + the body value's 22
# Keys with no one height: a minimum.
AT_LEAST = {}
# Keys whose records are square.
SQUARE = set()
# Keys whose records must also share one place on the screen within a family.
FIXED_PLACE = {"boot_reticle"}  # one key per family: the place check pools a family's records
# Keys whose content is centred on its ink: only the height is compared.
INK_CENTRED = set()
# Keys whose records have no one height (a text's own): only their line tops are compared.
FREE_HEIGHT = set()


def get_allowed_heights(layout):
    """The heights a layout key may have, from the tokens: a set; None for a key with no rule (a failure)."""
    if layout in FIXED:
        return {FIXED[layout]}
    if layout in FREE_HEIGHT or layout in AT_LEAST:
        return set()
    return None


def main() -> int:
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "build/sim-shots/layout.json"
    if not path.exists():
        print(f"check_layout: {path} not found (run tools/sim.sh shots)")
        return 2
    groups = defaultdict(list)
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        record = json.loads(line)
        family = record["scenario"].split(".", 1)[0]
        if family in ("ui_kit", "sim"):
            continue
        groups[(family, record["layout"])].append(record)
    problems = []
    for (family, layout), records in sorted(groups.items()):
        def shape(record):
            if layout in AT_LEAST:
                return {}
            if layout in TOPS_ONLY or layout in FREE_HEIGHT:
                return {"line_tops": record["line_tops"][:1]}
            if layout in INK_CENTRED:
                return {"height": record["height"]}
            return {"height": record["height"], "line_tops": record["line_tops"], "value_top": record["value_top"]}
        first = records[0]
        allowed = get_allowed_heights(layout)
        if allowed is None and layout not in FREE_HEIGHT and layout not in TOPS_ONLY:
            problems.append(f"{family} {layout}: no rule for this layout key in check_layout.py (add one from the tokens)")
        if layout in AT_LEAST:
            for record in records:
                if record["height"] < AT_LEAST[layout]:
                    problems.append(f"{family} {layout}: {record['scenario']} #{record['index']} is {record['height']} px, "
                                    f"less than {AT_LEAST[layout]}")
        elif allowed:
            for record in records:
                if layout in SQUARE and record["width"] != record["height"]:
                    problems.append(f"{family} {layout}: {record['scenario']} #{record['index']} is "
                                    f"{record['width']}x{record['height']} px, not square")
                if record["height"] not in allowed:
                    problems.append(f"{family} {layout}: {record['scenario']} #{record['index']} is {record['height']} px, "
                                    f"the tokens give {sorted(allowed)}")
        for record in records[1:]:
            if shape(record) != shape(first):
                problems.append(f"{family} {layout}: {record['scenario']} #{record['index']} {shape(record)} differs "
                                f"from {first['scenario']} #{first['index']} {shape(first)}")
        print(f"check_layout: {family} {layout}: {len(records)} records, {shape(first)}")
    places = defaultdict(list)
    for (family, layout), records in groups.items():
        if layout in FIXED_PLACE:
            places[family].extend(records)
    for family, records in sorted(places.items()):
        first = records[0]
        for record in records[1:]:
            if (record["x"], record["y"], record["width"], record["height"]) != (first["x"], first["y"], first["width"], first["height"]):
                problems.append(f"{family} {layout} place: {record['scenario']} at x {record['x']} y {record['y']} "
                                f"{record['width']}x{record['height']}, {first['scenario']} at x {first['x']} y {first['y']} "
                                f"{first['width']}x{first['height']}: it moved")
        print(f"check_layout: {family} fixed place: {len(records)} records")
    for problem in problems:
        print(problem)
    print(f"check_layout: {'ok' if not problems else str(len(problems)) + ' differences'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
