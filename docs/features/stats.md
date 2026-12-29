# Stats

The STATS tab: one exercise's top sets over time, or the sets per muscle group. Terms: GLOSSARY "Stats", "Range", "Top
set", "New best", "Bucket", "Sets per muscle group", "Counted".

## What it does

- Switches: EXERCISE / MUSCLES and 4W / 12W / 1Y / ALL.
- EXERCISE: the picker (the name; the next routine's exercises first, then by name), SESSIONS, TOP SET and CHANGE, and
  a chart of each session's top set with reps above the points and new bests marked.
- MUSCLES: the 12 groups with last week's main and helping sets, LAST and AVG.
- The switches and the picked exercise are remembered (NVS `app`: `stats_view`, `stats_range`, `stats_ex`).

## Files

`firmware/components/history/` (`model/stats.h`, `ui/stats_*`), `ui_kit` (point chart, group bar, picker),
`app/src/ui/stats_controller.{h,cpp}`. Host tests: `tests/host/history/`.

## Rules

- Counted on the device from its own journal, as the server counts (`server/src/slices/stats/`): whole Monday weeks ending
  with today's; ALL at most 520 weeks.
- Past 100 sessions a point is a month. Reps labels only up to 16 points and never on monthly ones.
- A deleted exercise with counted sets stays in the picker, also when none are in the range (the server drops it then).
- An exercise without a counted set is not listed.

## Sim scenarios

`stats`, `stats.picker`, `stats.muscles`, `stats.empty`, `stats.all`, `stats.remembers`. Board timings with real data
are not measured.
