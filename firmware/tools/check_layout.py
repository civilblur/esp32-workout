#!/usr/bin/env python3
"""The layout system's sizes-per-layout check (docs/superpowers/specs/2026-12-03-layout-system.md, section 4, check 3).

Every scenario's simulator run appends one JSON object per laid-out card, row or ring to build/sim-shots/layout.json
(JSON Lines: {scenario, layout, index, x, y, width, height, line_tops, value_top}; sim/sim_layout_check.cpp). Within
one family (the scenario's area: commute, big_countdown, favourites, day_off …) and one layout key, every record must
have the same height, line tops and value top, in every state and both languages: a card never changes its shape with
its state. notice_sl_all compares its line tops only (the big countdown's notice with SL's whole text: its height is the text's). The UI kit's
gallery (ui_kit.*) is left out.

Usage: python3 tools/check_layout.py [layout.json]   (exit 1 and one line per difference; tools/sim.sh shots runs it)
"""
import json
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TOPS_ONLY = {"notice_sl_all"}  # SL's whole text: its height is its text's

# The layout tokens the expected heights are made of (spec 2026-12-03 and its 2026-12-07 appendix).
LINE = 26          # the quiet / body line box
IN_GROUP = 8       # Gap::in_group, between a card's lines
# The Resväg card (spec §5): Inset::commute_card_ver top and bottom (16, owner 2026-12-13), L1 heading, L2, L3: 134
CARD = 16 + 34 + IN_GROUP + LINE + IN_GROUP + LINE + 16


# Keys whose height is one fixed number from the tokens.
FIXED = {
    # The Resväg card (spec §5, the approved look): one chip line; two (the chips wrapped between rides, Gap::in_line +
    # one line box more); each with the notice line under L3 (Gap::in_group + one line box more).
    "route_card": CARD,
    "route_card_2": CARD + 8 + LINE,
    "route_card_n": CARD + IN_GROUP + LINE,
    "route_card_2_n": CARD + 8 + LINE + IN_GROUP + LINE,
    # A stopped route's warning (owner 2026-12-13): a card of the chips line and its words, Gap::in_line apart.
    "stopped_route": 20 + LINE + 8 + LINE + 20,
    "commute_compact": 78,        # the compact row (the UI kit's gallery): 26 + 26 + insets
    "event_art": 112,             # the day's picture: Size::event_art on every screen, whatever its name and the cards
                                  # (owner 2026-12-10: "the picture never shrinks"; checked square and centred, below)
    # The Tidtabell row (owner 2026-12-10, mockup v3): the value block (caption 22, tight 4, row_value 46, tight 4,
    # caption 22 = 98), the left column (two heading lines, 68) centred on it, Gap::in_group 8 above and below
    "favourite_row": 8 + 98 + 8,
    "favourite_stop_row": 34 + 34 + 4,  # a stop status row: two heading line boxes, Gap::tight under them
    "notice": 88,                 # the two-line notice card
    # The weather card (a variant, owner 2026-12-13; v2 the same evening: less padding, the same height): the 48 px
    # icon's line with Inset::weather_card_ver (9) above and below; with a second line (the umbrella line or SMHI's
    # warning, one line box) under or over it, Gap::paragraph apart
    "weather_row": 9 + 48 + 9,
    "weather_row_2": 9 + 48 + LINE + 9,
    # The big countdown's ring (Resväg spec §8): the screen less the top bar (40 + 8), the room (L1 and two timeline
    # lines: 26 + 8 + 26 + 8 + 26), three Gap::in_group and the bottom line: 480 - 48 - 94 - 24 - 26 = 288, in every
    # state; a value on two lines ("立即" / "出門") the same ring; a third timeline line takes 26 + 8 from it: 254.
    "ring": 480 - 48 - (26 + 8 + 2 * LINE + 8) - 3 * IN_GROUP - LINE,
    "ring_two_lines": 480 - 48 - (26 + 8 + 2 * LINE + 8) - 3 * IN_GROUP - LINE,
    "ring_3": 480 - 48 - (26 + 8 + 3 * LINE + 2 * 8) - 3 * IN_GROUP - LINE,
    "warning_row": LINE,          # the big countdown's one warning row (owner 2026-12-09)
}
# Keys with no one height: the event band (the picture and its name, no card) grows with a name taller than the
# picture (owner 2026-12-10: a long name wraps onto more lines, the picture keeps its size); its picture is checked
# centred in it instead (check_event_bands).
AT_LEAST = {"event_band": 112}
# Keys whose records are square (the picture: its width is held as its height).
SQUARE = {"event_art"}
# Keys whose records must also share one place on the screen within a family, across these keys together: the big
# countdown's ring never moves, whether the route takes one line or two, with or without a warning (owner 2026-12-09).
FIXED_PLACE = {"ring", "ring_two_lines"}
# The ring's keys whose content is centred on its ink (spec §8): the block moves with what is drawn ("13", "1", "Gå
# nu"), so its line tops and value top are not compared; its height is (and FIXED_PLACE its place).
INK_CENTRED = {"ring", "ring_two_lines", "ring_3"}
# Keys whose records have no one height (a text's own): only their line tops are compared.
FREE_HEIGHT = {"notice_sl_all"}


def get_allowed_heights(layout):
    """The heights a layout key may have, from the tokens: a set; None for a key with no rule (a failure)."""
    if layout in FIXED:
        return {FIXED[layout]}
    if layout in FREE_HEIGHT or layout in AT_LEAST:
        return set()
    return None


GAP_BETWEEN_CARDS = 16  # Gap::between_cards: under the event band, and above its picture's row


def check_event_bands(path_records):
    """The event band (owner 2026-12-10): its picture centred vertically in its band, with equal space above and below.
    Above: from the band's top edge (the content's top, or the item before it) to the picture. Below: from the picture
    to the next item laid out under the band (next_top, measured by the simulator), or with nothing under it, to the
    band's bottom plus between_cards."""
    problems = []
    by_scenario = defaultdict(list)
    for record in path_records:
        if record["layout"] in ("event_band", "event_art"):
            by_scenario[record["scenario"]].append(record)
    for scenario, records in sorted(by_scenario.items()):
        bands = [r for r in records if r["layout"] == "event_band"]
        arts = [r for r in records if r["layout"] == "event_art"]
        if len(bands) != 1 or len(arts) != 1:
            problems.append(f"{scenario}: {len(bands)} event_band and {len(arts)} event_art records, one each expected")
            continue
        band, art = bands[0], arts[0]
        band_bottom = band["y"] + band["height"]
        next_top = band.get("next_top", -1)
        if next_top < 0:
            next_top = band_bottom + GAP_BETWEEN_CARDS
        above_space = art["y"] - band["y"]
        below_space = next_top - (art["y"] + art["height"])
        if abs(above_space - below_space) > 1:
            problems.append(f"{scenario}: the picture is not centred in its band: {above_space} px above it, "
                            f"{below_space} px below it (to the next item at y {next_top})")
    print(f"check_layout: event band centred: {len(by_scenario)} scenarios")
    return problems

def main() -> int:
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "build/sim-shots/layout.json"
    if not path.exists():
        print(f"check_layout: {path} not found (run tools/sim.sh shots)")
        return 2
    groups = defaultdict(list)
    all_records = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        record = json.loads(line)
        family = record["scenario"].split(".", 1)[0]
        if family in ("ui_kit", "sim"):
            continue
        groups[(family, record["layout"])].append(record)
        all_records.append(record)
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
                problems.append(f"{family} ring: {record['scenario']} at x {record['x']} y {record['y']} "
                                f"{record['width']}x{record['height']}, {first['scenario']} at x {first['x']} y {first['y']} "
                                f"{first['width']}x{first['height']}: the ring moved")
        print(f"check_layout: {family} ring place: {len(records)} records")
    problems.extend(check_event_bands(all_records))
    for problem in problems:
        print(problem)
    print(f"check_layout: {'ok' if not problems else str(len(problems)) + ' differences'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
