# Logging on the web

The web app's session page, the outbox that keeps what it logs until the server has it, set corrections and uploaded
pictures (plan 5b). Terms: GLOSSARY "Session page", "Running session", "Session pill", "OTHER ROUTINE", "Web outbox",
"Pending write", "Refused write", "Replica cache", "Server time", "Rest end", "Session detail", "Set correction",
"Uploaded picture". Why: spec `docs/superpowers/specs/2026-12-25-web-session-design.md`. The board's screen:
`session.md`.

## What it does

### Getting there

- The dashboard's split bar, as the board's HOME: its main part opens the session page for the suggested routine and
  variant, the chevron part OTHER ROUTINE (the other startable routines, each with its next variant). With a session
  running the bar reads IN PROGRESS with "Back to session", opens `/session` and has no chevron part. A running session
  with nothing to show takes no tap. Neither part takes a tap before the outbox's first read.
- The running session, its rest and its end come from the shown live state (GLOSSARY): the server's decision while
  the changes stream is open, so a set or a `+1 MIN` on the board shows here before the pull, with this page's own taps
  on top until a `live` message covers them. LOG SET joins the shown session when it is this routine's (its canonical
  session, L1, which may not be pulled yet), else this routine's running session, else starts one; done counts, UNDO
  and the prefill count the session's twins with it.
- A later set logged elsewhere (the board, another browser, another tab of this one) moves the selection to the shown
  next exercise (spec "Following what was done on another device"). The first load, a reload, an UNDO, this page's own
  sets and a set that arrives while a layer holds the row move nothing; what was typed stays with its exercise.
- The **session pill** shows on every page while a session runs: the side menu's first item on a wide page, the top
  bar's end below 900 px. A phone's top bar that also holds a back link or an action shows the short form "● B1"; it is
  read out in full. The phone's session page for the running session has no pill (its header names it).

### The session page

`/session` is the running session (with none it goes to the dashboard); `/session?routine=<id>&variant=<n>` is a
routine not started yet (NOT STARTED), unless it is the running one. Opening it starts nothing: the first LOG SET does.

- The exercises with their set bars and variant tags, and one form for the selected one: WEIGHT and REPS (the board's
  steps and limits), LOG SET n, and UNDO SET n in the split button's menu (the set is hidden, never deleted). The list,
  prefill, undo and rest rules are the board's, ported to `src/model/session.ts`. LOG is inert for 1 s after a set and
  while a write is on its way to the store.
- The variant switch picks a new session's variant, or writes the running session's. An exercise of the other variant
  with sets in this session stays listed (the board drops it).
- Wide (900 px up): the list and the form side by side. Below: the list scrolls over the form. In a short window the
  two scroll as one, the form first, and LOG SET stays in view.
- Look layers: HOW TO · the exercise (picture, NOTE, STEPS) and DUMBBELL LOAD (the plates, and USE for the other load
  they make). DUMBBELL LOAD's ENTERED is a stepper, as on the board: − and + go to the next load the owned plates make
  for every dumbbell (`findNextLoad` in `src/model/dumbbell.ts`, the board's `find_next_load`) and make it the form's
  weight; each is grey at its end. ENTERED stands over LOADED (the layer is too narrow for both in a row), and the
  drawing shows the middle of the dumbbell at every width, at the mockup's size. The plates slide on and off as the load changes (the board's rules, ported to
  `src/model/dumbbellMotion.ts`, played with the Web Animations API by `src/app/graphics/DumbbellDrawing.tsx`); with
  reduced motion the new load shows at once. Equipment's LOAD A DUMBBELL draws the same drawing, so its plates move
  too; its WEIGHT keeps its 0.25 kg steps.
- A set logged on the board appears through the changes stream (`web-app.md`); while the stream is down or behind the
  page refreshes the replica every 15 s.

### Rest, alarm, screen

- The countdown over a progress line with `+1 MIN` (writes a `rest_change` record: GLOSSARY "Rest change"), then
  counting up past the end; gone past 9:59 over. It redraws 15 ms after each turn of the second. Times are server
  time.
- The rest alarm picked in Settings is set on the Web Audio clock when the rest starts, and never played more than 2 s
  late. A browser plays sound only after a tap: until then the page says "Tap anywhere to hear the rest alarm." There
  is no notification.
- The screen wake lock holds the screen on while the page is shown. Over plain HTTP to a LAN address it cannot be had;
  the page says nothing of it (owner 2026-12-27: "I will primarily run this locally so it will keep nagging me").

### The outbox and the replica cache

- Every write of a set or a session (log, undo, `+1 MIN`, variant, correction, HIDE and UNHIDE, the Stats log's too) is
  stored in IndexedDB (`sibyl-workout`) before the page shows it, merged per record, then sent in batches of at most 100
  when queued, at app start, on `online`, when the tab is visible, after a login and after a refresh; after a failure at
  2, 4, 8, 16, then every 30 s. An entry leaves only when a reply confirms its `rev`.
- A write the server refuses for good (422, or a single entry answered 413) becomes a refused write: kept and counted.
- The offline banner says what waits ("Can't reach the server. 3 waiting on this browser.") and what was refused.
- The replica cache makes the app show its records at once and open without the server, until the login session ends
  (30 days from the login, `expires_at_ms`).
- **LOG OUT** asks first while writes wait, erases the cache and logs out this browser at once, with or without the
  server, which is told when it next answers ("Pending logout"). The outbox and the refused writes are never erased; the
  next login of any account sends them. A cache that cannot be erased is not read again, and the login says so.
- A login or first-account setup ends the session of the cookie sent with it.
- A browser whose IndexedDB cannot be used keeps the outbox in memory, sends at once, and the session page says so.

### Corrections: the session detail page

A date in Stats → SESSIONS opens `/sessions/<id>`: the sets by exercise in first-logged order, HIDE / UNHIDE per set,
HIDE SESSION / UNHIDE SESSION. A set opens its editor (beside the list where it fits, else a panel; a sub-view on a
phone): WEIGHT, REPS, LOGGED and SAVE. A correction hides the old set and writes a new one with `corrects`, at the old
set's `logged_at_ms`, so LOGGED shows the corrected values at the original time.

### Pictures

CHOOSE PICTURE in the exercise editor (and the routine editor's exercise fields) takes an image up to 20 MB and at
least 120 px, cuts the centred square to at most 480 × 480, encodes a JPEG of at most 256 KiB and uploads it
(`protocol/README.md` "Pictures"). SAVE writes it as the exercise's `picture_upload`; USE BUILT-IN or REMOVE PICTURE
drop it. The web shows the upload wherever it shows the exercise's picture; the board keeps its own.

## Files

In `server/web/src/`:

| What | Where |
| --- | --- |
| Session page, form, list, rest block, alarm, wake lock, layers | `app/pages/session/` |
| Session detail page and set editor | `app/pages/sessionDetail/` |
| OTHER ROUTINE, the running session, LOG OUT | `app/pages/OtherRoutineLayer.tsx`, `app/useRunningSession.ts`, `app/AuthGate.tsx` |
| Session rules, outbox, store, replica, server clock | `model/session.ts`, `model/outbox.ts`, `model/localStore.ts`, `model/replica.ts`, `model/serverClock.ts` |
| Picture conversion | `app/pictures/makeJpeg.ts` |

Server: `server/src/api/records.rs` (web writes), `api/pictures.rs`, `store/pictures.rs`,
`migrations/0002_pictures.sql`. Tests: beside each file; `e2e/session.spec.ts` walks logging at both sizes and runs the
store suite on real IndexedDB.

## Known limits

- Deploy order: a board or web app from before the shared live state still writes and reads the session's `rest`; it
  does not see a `+1 MIN` written as a `rest_change`. Update the server first, then every board and browser tab.
- Another open tab does not leave on LOG OUT until it is reloaded, and a pending logout is retried only at the next
  start or login.
- A tab that stays open offline is not closed when the session's end passes.
- A refused write can't be resent or discarded.
- A session hide can be undone by sets of it that are still waiting and go in a later batch (more than 100 waiting, or
  a batch split by a 422 or 413). HIDE then UNHIDE of a set on a hidden session leaves the session counted.
- A store that refuses a write is only logged to the console: the form stays as it was.
- Over plain HTTP there is no service worker (the page needs the server to load) and no wake lock: away from home, use
  `tailscale serve`.
