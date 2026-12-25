# HOME

The first tab: this week's training days against the target (the big figure), days since the last session, the
20-week heat map, and the split bar with the next routine or the running session (DESIGN-LANGUAGE "Home screen").

## What it does

- The split bar shows the suggested routine and variant and, when it says more than NEXT, its reason (rotation with
  core added, else the most rested; core due). A tap on it opens the session; its chevron part opens OTHER ROUTINE.
  With a session running it is IN PROGRESS with the session's sets (no chevron part), and the status bar shows the
  session pill; both lead back to the session screen.
- A running session whose routine is missing or has no exercise to show: the bar says IN PROGRESS with its sets and
  takes no tap, and the pill takes no tap.
- A journal that can't take a set (unreadable, newer version): neither part of the bar takes a tap.
- A routine without a visible exercise is never suggested, listed under OTHER ROUTINE or shown in the rotation line.
- One notice at most, under LAST SESSION: a storage problem first, else the heads-up. A due reminder turns LAST
  SESSION's days warn instead.

## Files

`firmware/components/history/` (heat map, home summary, `ui/home_screen.h`), `suggestion/`, `reminder/`,
`app/src/ui/home_controller.{h,cpp}` and `home_view_copy.cpp`. Host tests: `tests/host/history/`, `suggestion/`,
`reminder/`, `app/`.

## Rules

- A training day has at least one counted set. Days are Stockholm days, weeks start on Monday.
- Without a set clock HOME still opens, from the approximate day.
- HOME is rebuilt only when it would say something else (at most once a minute by itself).
- Measured on the board (empty history): a full redraw takes 54 ms.

## Sim scenarios

`home`, `home.running`, `home.reminder`, `home.empty`, `home.no_clock`, `home.journal_full`,
`home.journal_unavailable`, `home.other_routine`, `home.long_name`, `home.no_routine_session`, `home.empty_routine`,
`home.notices`.
