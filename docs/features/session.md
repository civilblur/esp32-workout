# Session screen

Doing a routine: the exercise list, the form (weight and reps), the split LOG button, the rest timer, and the dumbbell
and how-to layers. Terms: GLOSSARY "Session screen", "Running session", "Rest timer", "Dumbbell view", "How-to layer".
The web app's port of this screen and its rules: `web-session.md`.

## What it does

- Opens from HOME's card, OTHER ROUTINE or the session pill, on the first exercise with sets left.
- The running session's routine gone or with nothing to show: the list is the exercises that session logged, in the
  order first logged, at each exercise's own sets, reps and rest, with no variant switch; a set logged there joins it.
  An exercise whose only set was undone stays in the list. When the session ends (the gap passes), HOME comes back.
- The form starts at the same set of the last session with this exercise, else this session's previous set, else the
  exercise's weight with the routine's reps. Weight steps are 250 g.
- LOG writes the set (and its session, when it starts one). The split button's menu undoes the exercise's last set
  (the record is hidden, not deleted). A variant change is saved on the running session.
- The rest timer counts from the last set's record time, so it survives a restart. It ends at that time plus the
  exercise's rest plus 60 s for every shown rest change for that set (GLOSSARY "Rest end", "Rest change"; rule L3 of
  `docs/superpowers/specs/2026-12-30-shared-live-state-design.md`); an older app's session `rest.ends_at_ms` for that
  set counts only when it is later. +1 MIN writes one new `rest_change` record for the rest on screen (the session
  record is no longer written for it); the web app writes the same records, so every tap on every device counts, two
  at once too. The rest on screen is the shown live state's (`docs/features/sync.md`, "What the screens show"): the
  readout shows its end and total (the server's while online, also before the set it names is pulled), +1 MIN names
  its set, and LOG SET joins its session when the routine matches, so a tap right after another device's set acts
  on that set even before its pull lands. The readout uses the wall clock to the ms and redraws 15 ms after its turn of
  the second.
- The open screen follows the shown live state (`app::SessionFollow`; spec "Following what was done on another
  device"): its running session is the shown session when that is this routine's (its twins' sets count with it, and it
  ends at the shown `ends_at_ms`); it redraws on every store change and every `live` message; it takes the shown
  variant unless its own variant write is in flight; and after another device's later set (pulled, or not here yet) the
  selection moves to the shown next exercise. Opening, an undo here and an own set move nothing; typed values stay with
  their exercise (sim `session.follow`). A +1 MIN tapped while another write is in flight (a sync pull's) is written when that
  write has ended: one minute is kept, so further taps during the same write add nothing, and it is dropped if another
  set is logged or undone first, or the screen is left. While the journal refuses writes +1 MIN adds nothing and the
  rest stays as it was: a read-only or unavailable journal already shows the storage line, a full one says so on the
  error line when tapped.
  (NVS `rest_extra`, the earlier store, is no longer read or written, and is left where it is.)
- A rest running out (at the rest end above, so +1 MIN on the device or the web moves it) wakes the screen for
  Settings → TRAINING's `Alarm stops after` (5, 10 or 30 s; `display.md`) and can send the rest alarm on Home
  Assistant (`home_assistant.md`). The device has no speaker.
- WEIGHT's dumbbell layer shows the plates to load on one dumbbell and what is short; USE takes the other load it
  offers. Its ENTERED is a stepper: - and + go to the next load the owned plates make for every dumbbell,
  lighter or heavier than ENTERED (`session::find_next_load`), and make it the form's weight; + is grey at the heaviest
  load they make. The plates slide on and off (`ui_kit/dumbbell_motion.h`, mockup `docs/mockups/dumbbell-motion.html`):
  what both loads share from the grip stays, the rest come off at the sleeve's end (slide out, fade) in the first
  150 ms, the new ones go on there in the last 150 ms; 300 ms, ease-out. The end collar never stands over a plate: it
  steps out ahead of plates going on and comes back in after the ones coming off. A tap while they move starts from
  what is shown (nothing queues), and the end is exact. Figures and words change at once. Each frame redraws only the drawing (405 × 116 px).
  Under the grip the handle bracket says the owned handle's weight (`Handle {0} kg`, HANDLE 1.25 KG), between the
  sides' plates and above their weights; it stands still and shows on a bare handle too. The how-to layer (HOW TO · the exercise's name) shows the exercise picture (120 px) with the owner's note
  beside it (NOTE), then the exercise's how-to (STEPS, GLOSSARY "Exercise how-to") at full width, as written; without a
  note the steps stand beside the picture, without steps it says "No steps yet. Add them in the web app." The body
  scrolls. The seeded exercises come with their steps (seed revision 1, `protocol/README.md` "Seed data").
- The media bar at the foot controls the music (`docs/features/music.md`).

## Files

`firmware/components/session/` (`model/`, `ui/`), `app/src/ui/session_controller.{h,cpp}`, `ui_kit` (split button,
stepper, dumbbell drawing). Host tests: `tests/host/session/`.

## Rules

- A set counts on screen only after the journal confirmed it. A refused set keeps the form as it was.
- A journal that can't be read or written: LOG and the menu are off from the start and the form says why in one line
  (HOME's card has the longer words); a rest still counts down. The screen still opens (OTHER ROUTINE, the pill), to
  look.
- While another screen's write is in flight (SETTINGS, just left) LOG is off; the screen looks again until it ends.
- After a saved set LOG is inert for 1 s, so a double tap logs one set, also across ‹ HOME and back. While it is, the
  variant tags are off too.
- A session runs until 2 h after its last set. Past the planned sets the label reads "Set 4", without "of 3".
- Every word comes from the copy table.
- Opening the how-to layer logs `app: how to drawn in <n> ms`. Measured on the board with the earlier layer (232 px picture, no steps): 126 ms. The layer with the steps (a row per step, up to 600 bytes): to measure on the board after the flash (the simulator's tick does not move while it draws, so it cannot time it).

## Sim scenarios

`session`, `session.rest`, `session.rest_synced`, `session.follow`, `session.rest_over`, `session.menu`, `session.double_tap`,
`session.busy_variant`,
`session.journal_unavailable`, `session.journal_read_only`, `session.other_write`, `session.other_write_tap`, `session.full`, `session.ended`, `session.hidden_exercise`,
`session.long_name`, `session.dumbbell`, `session.dumbbell_short`, `session.dumbbell_heavy`,
`session.dumbbell_no_handle`, `session.dumbbell_more`, `session.dumbbell_more_mid`, `session.dumbbell_less`,
`session.dumbbell_less_mid`, `session.dumbbell_swap_mid`, `session.dumbbell_swap_on_mid`,
`session.dumbbell_close_mid` (the other `_mid` ones are shot during the motion), `session.howto`,
`session.howto_no_note`, `session.howto_scroll`, `session.howto_no_steps`,
`session.howto_long_name`, `session.howto_no_picture`, `session.media`,
`session.media_unavailable`.
