# ui_kit

Widgets, fonts, colours, the dark and light themes (`docs/DESIGN-LANGUAGE.md`). The commute-only parts (rings, countdown blocks, line chips, art, QR code, search keyboard, the Chinese fonts) were removed in plan 3a, task 1; the look is restyled in the tasks after it.

Copied from esp32-commute-simple (Task 2, firmware base). Host tests: `tests/host/ui_kit/`.

The CJK fallback for the media metadata (`cjk_font.h`, GLOSSARY "CJK fallback"): the glyph table's model
(`model/glyph_table.h`, `model/glyph_scale.h`), its store port and the `fonts` partition's adapter, after
esp32-music-display's Unifont (docs/HANDOFF.md).

`widgets.h` also has the parts of the dumbbell and how-to layers: `make_dumbbell_drawing` (`src/ui/dumbbell_drawing.cpp`),
`make_flow_arrow`, `make_outline_box`.
