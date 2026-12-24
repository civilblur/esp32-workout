#!/usr/bin/env python3
"""The contact sheets (docs/superpowers/specs/2026-12-03-layout-system.md, "Contact sheet"): one card in every state,
side by side, so a drift in size or line position shows at a glance.

From build/sim-shots/layout.json (sim/sim_layout_check.cpp) and the scenarios' screenshots it crops the first card of
each scenario of a family, in the states table's order, then the width proofs, and labels each crop with its scenario
name (a sheet label, not copy). 1 px magenta guides mark the line tops (L1, L2, L3), the value box's top and the card's
middle. Writes, per language (sv, then zh_hk and en with ".zh_hk" or ".en" before ".png"):
  (no sheet is defined yet: SHEETS below is empty until the workout screens have families to compare)
And contact-art.png: every picture of the artwork set (the art.* scenarios, sim_scenarios_art.cpp), each at
202 px (enlarged, to look at) and the 112 px every screen shows (Size::event_art), labelled with its scenario name.

Usage: python3 tools/contact_sheet.py [shots dir]   (tools/sim.sh shots runs it)
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parent.parent
MAGENTA = (255, 0, 255)
LABEL_PX = 18
GAP_PX = 8
COLUMNS = 4
# (family scenario prefix, layout keys, state order) per sheet; the workout screens' sheets are added with their scenarios.
SHEETS = []


def get_state(scenario: str) -> str:
    return scenario.split(".")[1]


def order_key(order):
    def key(record):
        state = get_state(record["scenario"])
        if state in order:
            return (0, order.index(state), "")
        return (1 if not state.startswith("width_") else 2, 0, state)
    return key


def make_sheet(shots: Path, records, name: str, family: str, layouts, order, language: str) -> Path | None:
    chosen = {}
    for record in records:
        scenario = record["scenario"]
        if not scenario.startswith(family + ".") or not scenario.endswith("." + language):
            continue
        is_layout = any(record["layout"] == key or (key.endswith("*") and record["layout"].startswith(key[:-1]))
                        for key in layouts)
        if not is_layout or scenario in chosen:
            continue
        chosen[scenario] = record
    if not chosen:
        return None
    crops = []
    for record in sorted(chosen.values(), key=order_key(order)):
        picture = shots / (record["scenario"] + ".png")
        if not picture.exists():
            continue
        x, y, width, height = record["x"], record["y"], record["width"], record["height"]
        crop = Image.open(picture).convert("RGB").crop((x, y, x + width, y + height))
        draw = ImageDraw.Draw(crop)
        guides = list(record["line_tops"]) + ([record["value_top"]] if record["value_top"] >= 0 else [])
        for top in guides:
            draw.line([(0, top), (width - 1, top)], fill=MAGENTA)
        draw.line([(0, height // 2), (8, height // 2)], fill=MAGENTA)  # the middle: a short tick at each side
        draw.line([(width - 9, height // 2), (width - 1, height // 2)], fill=MAGENTA)
        crops.append((record, crop))
    cell_width = max(crop.width for _, crop in crops)
    cell_height = max(crop.height for _, crop in crops) + LABEL_PX
    rows = (len(crops) + COLUMNS - 1) // COLUMNS
    sheet = Image.new("RGB", (COLUMNS * (cell_width + GAP_PX) + GAP_PX, rows * (cell_height + GAP_PX) + GAP_PX),
                      (40, 40, 40))
    draw = ImageDraw.Draw(sheet)
    for index, (record, crop) in enumerate(crops):
        left = GAP_PX + (index % COLUMNS) * (cell_width + GAP_PX)
        top = GAP_PX + (index // COLUMNS) * (cell_height + GAP_PX)
        draw.text((left, top), f"{record['scenario']} ({record['layout']}, {record['height']} px)", fill=(230, 230, 230))
        sheet.paste(crop, (left, top + LABEL_PX))
    out = shots / (name + ("" if language == "sv" else "." + language) + ".png")
    sheet.save(out)
    return out


# An art.* screen: the row of the two pictures at Inset::screen (16), the 202 px one, Gap::columns (16), the 112 px one.
ART_CROP = (16, 16, 16 + 202 + 16 + 112, 16 + 202)
ART_COLUMNS = 3


def make_art_sheet(shots: Path) -> Path | None:
    pictures = sorted(shots.glob("art.*.png"))
    if not pictures:
        return None
    cell_width = ART_CROP[2] - ART_CROP[0]
    cell_height = ART_CROP[3] - ART_CROP[1] + LABEL_PX
    rows = (len(pictures) + ART_COLUMNS - 1) // ART_COLUMNS
    sheet = Image.new("RGB", (ART_COLUMNS * (cell_width + GAP_PX) + GAP_PX, rows * (cell_height + GAP_PX) + GAP_PX),
                      (40, 40, 40))
    draw = ImageDraw.Draw(sheet)
    for index, picture in enumerate(pictures):
        left = GAP_PX + (index % ART_COLUMNS) * (cell_width + GAP_PX)
        top = GAP_PX + (index // ART_COLUMNS) * (cell_height + GAP_PX)
        draw.text((left, top), picture.stem, fill=(230, 230, 230))
        sheet.paste(Image.open(picture).convert("RGB").crop(ART_CROP), (left, top + LABEL_PX))
    out = shots / "contact-art.png"
    sheet.save(out)
    return out


def main() -> int:
    shots = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "build/sim-shots"
    layout = shots / "layout.json"
    if not layout.exists():
        print(f"contact_sheet: {layout} not found")
        return 2
    records = [json.loads(line) for line in layout.read_text(encoding="utf-8").splitlines() if line.strip()]
    records = [record for record in records if record["index"] == 0]
    for name, family, layouts, order in SHEETS:
        for language in ("sv", "zh_hk", "en"):
            out = make_sheet(shots, records, name, family, layouts, order, language)
            if out is not None:
                print(f"contact_sheet: wrote {out}")
    for out in (make_art_sheet(shots),):
        if out is not None:
            print(f"contact_sheet: wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
