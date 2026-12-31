# HOME

The first tab: this week's training days against the target (the big figure), days since the last session, the
heat map (as many weeks as reach the right margin), and the split bar with the next routine or the running session (DESIGN-LANGUAGE "Home screen").

## What it does

- The split bar shows the suggested routine and variant and, when it says more than NEXT, its reason (rotation with
  core added, else the most rested; core due). A tap on it opens the session; its chevron part opens OTHER ROUTINE.
  With a session running it is IN PROGRESS with the session's sets (no chevron part), and the status bar shows the
  session pill; both lead back to the session screen. The running session is the shown live state's
  (`docs/features/sync.md`, "What the screens show"): online, the server's, another device's included before the board
  pulled it, and the pill opens its routine and variant; its set count is the board's sets of it and its twins, plus
  the shown last set when not pulled yet.
- A running session whose routine is missing (deleted elsewhere, not synced yet) or has no exercise to show: the bar
  says IN PROGRESS with its sets over BACK TO SESSION, and the bar and the pill open the session screen with the
  exercises the session logged (at each exercise's own sets, reps and rest), so sets can still be added and undone;
  they join that session. With none of those left either (all deleted), neither takes a tap.
- A journal that can't take a set (unreadable, newer version): the bar's main part is dim and takes no tap; its
  chevron part still opens OTHER ROUTINE, to look at the session screen (it refuses to log there).
- OTHER ROUTINE lists the other startable routines with their next variant, never the bar's own; without one the
  chevron part isn't there.
- A reason too long for the bar's label line gives its one-group form ("Abs / core rested 100 days"), else none.
- A routine without a visible exercise is never suggested, listed under OTHER ROUTINE or shown in the rotation line.
- One notice at most, under LAST SESSION: a storage problem first, else the reminder or its heads-up. A due reminder
  also turns LAST SESSION's figure warn; its notice says what to do (REMINDER / "Train today"), not the days again.
  A storage notice says what holds today: the log's fill from 80 % ("Sets stop when full"), a full log ("New sets
  can't be saved"), one that can't be read ("Nothing was erased"), and for a newer log what to do ("Update the
  firmware"). Nothing frees room on the device: nothing is deleted and a sync frees none (journal.md). It names no web
  app yet, though the web logs sets since plan 5b (`web-session.md`): that copy change is a follow-up (RESUME).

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
`home.notices`, `home.long_reason`.
