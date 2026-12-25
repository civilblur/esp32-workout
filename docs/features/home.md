# HOME

The first tab: this week's training days against the target, days since the last session, the 16-week heat map, and
the next routine or the running session.

## What it does

- The card shows the suggested routine and variant with its muscle groups and reason (rotation, else the most rested;
  core due), with OPEN and OTHER ROUTINE. With a session running it is IN PROGRESS, and the status bar shows the
  session pill; both lead back to the session screen.
- A running session whose routine is missing or has no exercise to show: the card says IN PROGRESS with its sets and
  no button, and the pill takes no tap.
- A routine without a visible exercise is never suggested, listed under OTHER ROUTINE or shown in the rotation line.
- One notice at most: a storage problem first, else the reminder or its heads-up.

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
