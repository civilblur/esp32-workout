# Logging on the web (plan 5b): design

Status: written 2026-12-25 for plan 5b, unattended (OWNER-NOTES "Working mode"). Calls marked *(my call)* are
proposals the owner can overrule; the open questions are at the end. Requirements: `docs/REQUIREMENTS.md` P1, S1–S9,
S4/S4a, S5/S5a/S5b, E15, H4, Y3, Y11, Y12, Y14. Terms: `docs/GLOSSARY.md` (new: Session page, OTHER ROUTINE, Session
detail, Set correction, Screen wake lock, Uploaded picture, Picture id, Web outbox, Pending write, Refused write,
Repeated write, Replica cache). Plan: `docs/superpowers/plans/2026-12-25-web-session.md`.

A word first: RESUME calls this plan "web session", but in the glossary a **web session** is the login cookie. These
docs say **session page** for the web's session screen and "logging on the web" for the plan.

## Intent

The owner trains away from home with only a phone, over Tailscale (OWNER-NOTES "The web app is a full stand-in";
REQUIREMENTS Y11). The web app can already plan and graph; it cannot log a set. Plan 5b gives it the device's session
screen: log a set with the carried weight, the rest timer with its alarm and `+1 MIN`, undo, the dumbbell and how-to
layers, and a way in (START, OTHER ROUTINE, the session pill). A gym has bad signal, so a set logged on the phone must
survive no network, a reload and a closed tab until the server has it (P1): a **web outbox** in the browser. Two
things plan 5 left out come too: correcting a logged set, and uploading an exercise picture (E15).

## Scope

In: the session page (wide and phone), its rules ported from the device, the rest timer, alarm sound and screen wake
lock, the web outbox and the replica cache in IndexedDB, set corrections on a session detail page, picture upload,
the dashboard's START and OTHER ROUTINE, the session pill, the web REORDER's plain DONE (RESUME follow-up), and the
server changes these need: server time on every reply, the rest end in the session record, set corrections and
repeated writes on `POST /records`, a pictures route. *(Ruling made in the build: also `expires_at_ms` in the replies
of `/setup`, `/login` and `/me`, which bounds how long the app opens offline, and a login or setup ends the session it
replaces; `protocol/README.md`.)*

Out (and where it goes): the changes channel and the device's synced rest end (plan 6d); the media bar and trigger
buttons on the session page (plan 6e); the board showing an uploaded picture (a firmware plan); the board's HOME storage
notice naming the web app (a firmware copy change, RESUME "Next plans").

## Order with plan 6d

Plan 6d (`docs/superpowers/plans/2026-12-25-home-assistant.md`, spec `2026-12-25-home-assistant-design.md` "6d")
plans server time, the changes channel and the rest end counted against server time. Plan 5b builds on that design and
does not repeat it. **5b goes first and takes over three 6d pieces** *(my call)*:

| 6d task | In 5b | Why |
| --- | --- | --- |
| 6d-1 server time on every reply | **taken over** (5b Task 1), as written | The phone's countdown and its sets' times must agree with the board's clock, which 6d sets from the server; the web needs the header to count against |
| 6d-3 the rest end in the session record | **taken over and widened** (5b Task 2): `rest` as written, plus `variant` and set corrections on a stored record | The web's `+1 MIN` is the first writer of `rest.ends_at_ms`; fixing the format now means 6d-6 reads what the web already writes |
| 6d-7 the web's channel and server clock | **half**: `serverClock.ts` and the client reading the header (5b Task 4); the stream stays in 6d | The clock has no dependency; the stream needs 6d-2 |
| 6d-2, 6d-4, 6d-5, 6d-6, 6d-8 | stay in 6d | They need the device's WebSocket (6a Tasks 2 and 5) or the server stream |

Reasons for 5b first: 6d needs 6a's device WebSocket, which is not started, while 5b needs nothing new on the device;
the owner's need (log away from home, Y11) is unmet until 5b, real time is a step on top; and when the phone is the
only one logging (away from home, the usual case) nothing needs the channel. Until 6d: while the session page is
shown, the replica refreshes every 15 s instead of 60 s, so a set logged on the board shows on the phone within 15 s;
6d's channel replaces that. Until 6d-6 the board ignores `rest.ends_at_ms`: a `+1 MIN` on the phone doesn't move the
board's countdown, and the board's `+1 MIN` (NVS `rest_extra`) doesn't reach the phone. Plan 6d's text gets a note
on each task taken over (done in this commit).

## The way in: START, OTHER ROUTINE, the session pill

As on the device (`docs/features/home.md`, DESIGN-LANGUAGE "Home screen"), mockup `WebDashboard.dc.html`:

- **The split bar.** The dashboard's foot bar becomes the device's split bar. Its main part (NEXT, the routine, its
  variant, the reason) opens the session page for that routine and variant: START. The web's forward chevron goes (it
  meant "a page opens", and the bar now starts something, as on the device). After a divider, a 56 px part with the
  down chevron opens **OTHER ROUTINE**. With a session running the bar reads IN PROGRESS, opens `/session`, and has no
  chevron part (the device's rule). A running session whose routine is gone opens the session page with the exercises
  it logged; with none of those left the bar takes no tap.
- **OTHER ROUTINE** (look or quick-choice layer, DESIGN-LANGUAGE "Close or back"): a row per other startable routine
  (`isStartable`), never the bar's own, each with its next variant in the accent (`nextVariant`); a row opens that
  routine's session page. Without another startable routine the chevron part isn't there.
- **The session pill** (GLOSSARY): while a session runs, `● ROUTINE B · B1` in the accent on every page: the side
  menu's first item on a wide page (marked current on the session page), the top bar's end below 900 px. On the phone
  session page its header shows it with the variant instead. A tap opens `/session`. *(Ruling R16, made in the build: a
  phone's top bar that also holds a back link or an action shows the short form `● B1`, read out in full; the full
  words cut titles at 390 px.)*
- **ROUTINES** stays an editor; it gets no START *(my call: one way in, as on the device)*.

## The session page

Mockups `WebSession.dc.html` (wide) with `WebSessionPhone`, `WebSessionRest(Phone)`, `WebSessionOverPhone`; states
`log`, `rest`, `over`, `menu`, `howto`, `dumbbell`, `start`, `waiting`, `variant`.

### Addresses

- `/session`: the running session. With none running it goes to the dashboard (the device: "When the session ends …
  HOME comes back").
- `/session?routine=<id>&variant=<n>` (`n` 1-based, absent without variants): that routine, not started yet unless it
  is the running session's routine (then it is the running session, on the session's own variant). Opening it starts
  nothing (S7): the header says NOT STARTED instead of IN PROGRESS (one word on both widths), the selected exercise is the first with sets left, no pill shows for it (the pill shows only a session that runs, another routine's included) and ‹ HOME is
  read out as "Home" only; the variant switch picks the variant, and the first LOG SET makes the session. A routine that is not the running one starts a new session at its first set, as on the device
  (`plan_log_set`: a set joins the running session only when the routines match).
- Leaving (‹ HOME on the phone, any menu item) ends nothing; nothing on the page is a draft, so no leave guard.

### Wide (≥ 900 px) and phone (< 600 px)

Wide: the side menu (the pill on top), a header (IN PROGRESS, the device's and the dashboard's word, or NOT STARTED, over
the routine's name; the variant's segmented switch at its end), then two columns: EXERCISES (64 px
rows: muscle icon, name, set bars, variant tag) and the form (the exercise title with the how-to button, SET 2 OF 3
with its bars, WEIGHT and REPS steppers, the rest block, the split LOG button). Phone: a 56 px header (‹ HOME, the
routine's name, the same segmented variant switch at its end; no pill here, the header names the session), the
exercise list (48 px rows) scrolling in the space left, the form fixed under it, the tab bar with HOME marked. One
variant control on both widths; the pill only goes back to the session. Medium (600–899) is the phone's layout with
the room it has (RESPONSIVE.md).

### What the form does (the device's rules, ported)

The web model ports `firmware/components/session/src/model/session_rules.cpp` and `rest_timer.cpp` function by
function, with the device's host tests' values as its tests:

- **The list:** the routine's session items on the chosen variant (`sessionItems`), the variant's exercises tagged
  (`B1`); a running session whose routine is gone or shows nothing lists the exercises it logged, in first-logged
  order, at each exercise's own sets, reps and rest (`get_logged_exercise_ids`). Each row shows sets done of planned
  (`count_sets_done`); past the plan the label reads `SET 4`, without "of 3".
- **Selected exercise:** the one tapped, else the first with sets left (`find_selected`).
- **Prefill (S4, S4a):** set N of the newest other session with this exercise (its last set when it had fewer), else
  this session's previous set of it, else the exercise's weight with the routine's reps (`get_prefill`). Values typed
  on the form stay per exercise while the page is open.
- **Steps:** weight 0–500 kg in 250 g steps, reps 0–100 (`kMaxWeightG`, `kMaxReps`, `kWeightStepG`).
- **LOG SET N** writes the set, and its session when it starts one (`plan_log_set`: the session's `day` is the local
  date, `started_at_ms` and `logged_at_ms` are server time, below). It goes through the web outbox; the set shows as
  logged once IndexedDB has it. LOG is inert for 1 s after a set (a double tap logs one set), and while a write is
  still on its way to IndexedDB.
- **Undo:** the split button's menu has `UNDO SET N` (with `8 kg × 10`): the exercise's last visible set in this
  session is hidden, never deleted.
- **Variant:** before the first set the switch picks the new session's variant; on a running session it writes the
  session's `variant` (a pending write), as the device's `set_session_variant`. An exercise of the other variant that
  already has sets in this session stays in the list, after the others, with its sets and its tag (`B1`), so no
  logged set drops out of view *(my call, from the UX review; the board drops it: a firmware carry)*.
- **How-to layer** (look layer, GLOSSARY "How-to layer"): HOW TO · the exercise's name; the picture (uploaded or
  built-in, 120 px) with NOTE beside it, then STEPS at full width, a numbered step a line; without a note STEPS stands
  beside the picture; without steps it says "No steps yet." with EDIT STEPS, a link to the exercise's editor. The
  mockup's older note-only layer is replaced (state `howto`).
- **Dumbbell layer:** WEIGHT's dumbbell button opens DUMBBELL LOAD (`planDumbbell`, `DumbbellDrawing`, as the
  Equipment page's LOAD A DUMBBELL); USE takes the other load it offers.
- **The session ends** when the settings' session gap passes after its newest set (2 h): `/session` goes to the
  dashboard; `/session?routine=` shows the routine not started.

## Server time

Every reply carries `X-Server-Time-Ms` (6d-1, as written). The web keeps a **server clock offset** (GLOSSARY): server
ms + half the round trip − the local time the reply arrived, the median of the last 5 (6d-7's `serverNow()`). The
newest median is kept in the replica cache, so a phone that opens offline still corrects its clock. Every time the
session page writes or counts with is `serverNow()`: `logged_at_ms`, `started_at_ms`, the running session's gap, the
rest countdown. Days stay the browser's local dates (W11) of that time.

## The rest timer and its alarm

- **The rest end** (GLOSSARY "Rest end", 6d's format): `rest.ends_at_ms` of the session record when `rest.set_id` is
  the session's last counted set, else that set's `logged_at_ms` + its rest × 1000 (the rest of its routine entry,
  whichever variant, else the exercise's own, as `get_rest_s`). The block shows the countdown over a progress line with
  `+1 MIN`; at the end it counts up in the accent (`+0:08`) and `+1 MIN` goes; past 9:59 over it is gone
  (`kMaxOverS`). Logging the next set ends it (S5b).
- **`+1 MIN`** writes the session record (a pending write) with `rest` = `{"set_id":<last set>,
  "ends_at_ms":<current end + 60 000>}`. Logging a set writes nothing new for the rest.
- **The alarm sound** (`rest_alarm`, W12's Web Audio recipes): scheduled on the page's audio clock the moment a rest
  starts or its end moves (`at = ctx.currentTime + (end − serverNow()) / 1000`), and cancelled when the next set is
  logged, the end moves or the page closes. The audio clock keeps time when a tab is hidden and its timers are
  throttled, so the sound comes on time on a desktop tab in the background and on a phone whose screen is kept on. A
  browser plays sound only after a tap: the first tap anywhere on the page (the first LOG SET is one) makes and
  resumes the audio context. A page opened during a rest with no tap yet shows "Tap anywhere to hear the rest alarm."
  under the countdown. If the audio context was suspended at the end (a locked phone) the sound is not played late;
  the readout says the rest is over. `Off` schedules nothing.
- **Screen wake lock** (GLOSSARY): requested while the session page is shown and visible, again each time it becomes
  visible (browsers drop it when hidden), released when the page goes. Browsers grant it only over HTTPS or on
  `localhost`: over plain HTTP to a LAN address it can't be had, and the form's foot says, dim: "The screen may sleep.
  Open the app at its https:// address to keep it on." Away from home the owner opens the app through `tailscale serve` (HTTPS), which also
  lets the service worker cache the app for offline loads.
- **No notification** *(my call; open question 2)*: a page can't schedule one for later. A notification at the end
  needs the page's code to run then, which on a locked phone it doesn't; the only way round is Web Push through the
  browser maker's push service on the internet (a VAPID key, the server calling out), which this LAN-only server
  doesn't do. Keeping the screen on is the answer instead.

## Logging and corrections on the server

`POST /api/v1/records` (W6) changes in three ways:

1. **Repeated write.** A write whose kind, `hidden` and `data` equal the stored version's is answered with the stored
   version and writes nothing, whatever its `base_change_no`. So a pending write sent again after a lost reply (it was
   stored, the reply never came) is confirmed instead of refused `stale`, and two tabs sending the same entry store it
   once. Checked first, before `stale`.
2. **Logged records widened** (W41 lifted as little as it can be, 6d-3 widened): a stored `set` may change only
   `hidden` (its `data` must equal the stored `data`, as a session's today). A stored `session` may change `hidden`,
   `variant` and `rest`; `routine_id`, `started_at_ms`, `day` and every other key must equal. Anything else stays
   422 `invalid_record` `logged_record`. A set's weight and reps never change in place: a correction is a new set
   (below).
3. **A new set's numbers are checked** on a web write: `weight_g` an integer 0–500 000, `reps` an integer 0–100; else
   422 `invalid_record` `bad_set`. (Device pushes stay unchecked, R8.)

P1 holds literally: nothing is removed or overwritten. A delete is `hidden`; a correction hides the old set and adds a
new one, so the old weight and reps stay on the server and the board as a hidden record.

### Set corrections: the session detail page

Mockup `WebSessionDetail.dc.html` (+ `WebSessionDetailPhone`). Stats → SESSIONS: a session's date becomes a link to
`/sessions/<id>`. The page: ‹ STATS, the date as its title, ROUTINE (routine · variant), STARTED (time), SETS (count),
HIDE SESSION / UNHIDE SESSION; then the sets by exercise in first-logged order, a row per set (`SET 2`, `8 kg × 10`, on
the phone the forward chevron, and HIDE, or for a hidden one: dim, HIDDEN, UNHIDE). HIDE and UNHIDE act at once, as the Stats log's HIDE does (W31;
UNHIDE undoes it, so nothing asks). A tap on a visible row opens its editor: beside the list on a wide page (as the
routine editor's panel), a sub-view on the phone whose ‹ names the session's date, with WEIGHT and REPS steppers (the form's steps) and
LOGGED (what was logged and when), and SAVE with "Unsaved changes" beside it (DESIGN-LANGUAGE "Saving edits"); leaving with unsaved changes asks (W34).

**A correction** is one batch of two pending writes: the old set hidden (its `data` untouched), and a new `set` with
the same `session_id`, `exercise_id`, `set_no` and `logged_at_ms`, the new `weight_g` and `reps`, and
`"corrects":"<the old set's id>"`. So every rule that reads sets (counted, prefill, stats, the board) sees the new
values, and the old ones stay as a hidden record. The detail page leaves out a hidden set while a visible set
`corrects` it (hide the new one and the old one shows again, hidden, to UNHIDE). The board keeps `corrects` as an
unknown key and needs no change. Every change is a pending write, so it works offline like logging. The session page
keeps only UNDO *(my call; open question 5)*.

## The web outbox and the replica cache

### Where (IndexedDB)

One IndexedDB database `sibyl-workout`, version 1, four stores *(my call)*:

| Store | Key | Holds |
| --- | --- | --- |
| `records` | record id | the replica's records as pulled (`PulledRecord`) |
| `meta` | `"replica"` | `{cursor, db_id, server_offset_ms}` |
| `outbox` | record id | one pending write per record: `{id, kind, patch, hidden?, rev, queued_at_ms}` |
| `refused` | auto | refused writes: the pending write with the server's `error`, `detail` and the time |

Writes use `durability: "strict"` where the browser has it, so "stored" means on disk. The first pending write asks
`navigator.storage.persist()` (secure contexts only), so the browser keeps the data under storage pressure. Records
are small (≈ 0.5 MB a year, W7).

### The write path

1. The page builds the write (a new set and session, an undo, `+1 MIN`, a variant, a correction, a hide) as a
   **pending write**: the data keys it sets (`patch`) and perhaps `hidden`. A new record's patch is its whole data.
2. It goes into `outbox` in one IndexedDB transaction; a newer write to the same record before it was sent merges into
   it (patch over patch, `rev` + 1). Only when the transaction completes does the page show it: the replica's
   snapshot puts pending writes over the held versions.
3. It is sent at once, then on the browser's `online` event, when the tab becomes visible, after a login and after a
   refresh; after a failure again at 2, 4, 8, 16, then every 30 s.
4. At each send, per pending write: base = the held record's `change_no` (0 when none), data = the held `data` with
   the patch over it, `hidden` = the patch's or the held one. So a hide sends the stored `data` untouched (W9), and a
   record the board changed meanwhile is written over field by field, not refused.
5. The reply's stored versions go into the replica (and its cache); an entry leaves the outbox only when its `rev` is
   still the one sent.

### Replies

| Reply | What happens |
| --- | --- |
| 200 | the sent entries leave the outbox |
| no answer, 5xx | kept; the next try after the backoff |
| 401 | kept; the app goes to LOG IN, and the login sends them |
| 409 `stale` | the replica refreshes and the batch goes again at once, once; then after the backoff |
| 422 at `index` i | entries before i go alone first; entry i becomes a **refused write** (kept in `refused`, counted, never sent again by itself); the rest go on |
| 413 | the batch is halved |

### On screen

- The offline banner (W-plan 5's "Can't reach the server.") adds the count: "Can't reach the server. 3 waiting on this
  browser." (the device's word, WAITING).
- Refused writes: "1 refused by the server, kept on this browser." in the same banner until the owner looks into it
  (no tool to resend in 5b; open as a follow-up).
- LOG OUT with writes waiting asks first: "Log out with 3 waiting?", "They stay on this browser and are sent when you
  log in again.", CANCEL / LOG OUT. Logging out erases `records` and `meta` (the replica cache: what a shared computer
  should not keep) and keeps `outbox` and `refused` (P1). Any account's next login sends them: all accounts share the
  data (Y10).
- Pages that read the replica (the dashboard's IN PROGRESS and LAST SESSION, the suggestion, the session page, the
  session detail page) count waiting writes, as the snapshot holds them. Stats and the training-days map come from the
  server's routes (H1a) and count a set once it is sent; the banner says what still waits.
- A browser without IndexedDB (an old private mode) keeps the outbox in memory, sends at once, and the session page
  says "This browser can't keep sets while offline."

### The replica cache

At start the replica reads `records` and `meta` and shows them at once (the app counts as loaded), then pulls from
the cursor; each pulled page goes into the cache with the new cursor in one transaction. A new `db_id` (a restored
backup) empties the cache and pulls from 0, as now. The pending writes survive that: they are new records or patches,
sent against whatever is held then. With the server down the app opens (over HTTPS, the service worker serves the app,
W18) with its data, and the session page logs.

### Conflicts with the board

- The later change wins (R9) as everywhere. A web write is stamped by the server when it arrives, so a set logged on
  the phone offline at 10:00 and sent at 12:00 has `logged_at_ms` 10:00 (the form's time) and `changed_at_ms` 12:00.
- Sets never conflict: each is a new record with a random id (W10).
- Two sessions at once: a phone that hasn't seen the board's newest set starts its own session for the same routine.
  Both count; it is one training day (days count, not sessions). Rare: the phone is for away from home.
- The session record: the board writes it for a variant change, the web for a variant, `+1 MIN` or a hide. A pending
  write's patch goes over whatever is held when it is sent; whole versions meet by R9 on the board.
- The board keeps unknown keys of a session (`other_keys`), so a web `rest` survives a board rewrite of the session.

### Several tabs

Each tab has its own replica and reads the same outbox. A tab that changes the outbox says so on a `BroadcastChannel`
(`sibyl-outbox`), and the others read it again. Two tabs may send the same entry at once: the repeated-write rule
stores it once. No lock is needed (the Web Locks API is secure-context only).

## Picture upload

Mockup `WebExercises.dc.html` (`screen`: `uploaded`). E15: "the web app can replace one with an uploaded image".

- **In the browser** *(my call)*: CHOOSE PICTURE (not UPLOAD: nothing is applied until SAVE; PICTURE, the group's own word) opens the file picker
  (`accept="image/*"`; the help line before it: "A photo or image up to 20 MB, cut to a square."). The browser decodes
  it (`createImageBitmap`), takes the centred square, scales it to 480 × 480 (a smaller square stays its size; under
  120 px is refused), and encodes a JPEG at quality 0.85, then 0.7 and 0.5 until it is at most 256 KiB. It uploads
  that and shows it as the draft's picture; SAVE writes the exercise with it. The status line says "New picture,
  not saved yet" until SAVE, then "Uploaded picture", else "Built-in picture" or "No picture yet". With an upload,
  USE BUILT-IN goes back to the built-in picture, or REMOVE PICTURE to the muscle icon for an exercise without one. Under the picture: "The display keeps its own picture." (the board
  doesn't show uploads yet, so there is no board preview).
- **On the server:** `POST /api/v1/pictures` (web auth), body `image/jpeg` (415 `not_jpeg` for any other type, which
  also guards against another site's form: it can't send that type without a preflight), at most 256 KiB (413
  `too_large`), starting `FF D8 FF` and ending `FF D9` (422 `bad_picture`); stored at most 64 MiB in all (507
  `pictures_full`). The picture id is the first 32 hex of its SHA-256, so the same bytes are stored once (201 new, 200
  known): `{"picture_id"}`. `GET /api/v1/pictures/{id}` (either auth): the bytes, `image/jpeg`,
  `Cache-Control: private, max-age=31536000, immutable`; 404 `not_found`.
- **Where stored:** a `pictures` table in the SQLite database (migration 2: `id`, `bytes`, `created_at_ms`), so the
  nightly backup carries them and a restore brings them back. Not a file folder (backups copy only the database), not
  a data URL in the record (a record's data is at most 16 KiB and would fill the board's journal).
- **In the record:** the exercise gains `picture_upload` (a picture id or null); `picture` stays the built-in slug,
  so the board, which reads only `picture`, keeps its drawing. The web shows the upload wherever it shows an exercise
  picture, the built-in one if it fails to load. Old pictures are never deleted (small; a restore may need them).
- **On the board:** later, in a firmware plan: it could fetch `GET /api/v1/pictures/{id}` and decode the JPEG with
  LVGL's TJPGD at 120 px (open question 3). Until then the board shows its drawing or the muscle icon.

## Copy

Every word in `server/web/src/app/copy.ts`; the mockups' words win. New words *(my call, reviewed with the mockups)*:
IN PROGRESS, NOT STARTED, VARIANT, EXERCISES, `SET {n} OF {m}`, `SET {n}`, WEIGHT, REPS, `LOG SET {n}`,
`UNDO SET {n}`, `{kg} kg × {reps}`, +1 MIN, HOME, HOW TO, NOTE, STEPS, "No steps yet.", EDIT STEPS, DUMBBELL LOAD, OTHER ROUTINE,
"Tap anywhere to hear the rest alarm.", "The screen may sleep. Open the app at its https:// address to keep it on.", "This browser can't keep
sets while offline.", "Can't reach the server. {n} waiting on this browser.", "{n} refused by the server, kept on this
browser.", "Log out with {n} waiting?", "They stay on this browser and are sent when you log in again.", ROUTINE,
STARTED, SETS, LOGGED, `{kg} kg × {reps} at {time}`, HIDE SESSION, UNHIDE SESSION, HIDE, UNHIDE, HIDDEN, SAVE, "Unsaved changes", CHOOSE PICTURE, USE BUILT-IN, REMOVE PICTURE, "A photo or image up to 20 MB,
cut to a square.", "New picture, not saved yet", "Uploaded picture", "Built-in picture", "No picture yet", "The display keeps its own picture.", "Can't read this picture.", "Too small: at least 120 px.", "Too large:
20 MB at most.", "Not uploaded. Try again.". Read-out names follow the mockups' `aria-label`s ("Wait 1 minute longer
before set 3", "52 seconds until set 3, of a 1 minute 30 rest", "Rest over 8 seconds ago, set 3 is up", "Home. The
session keeps running" (only "Home" before the first set), "Variant", "Other routine", "Correct set 3 of Bench press, 55 kg × 7", "Hide set 3 of Bench press", "Hide the
session of Tue 22 Dec").
*(Ruling R18, made in the build: also "Back to session", the board's words, on the dashboard bar's second line while a
session runs.)*

## Approaches considered

| Decision | Options | Chosen |
| --- | --- | --- |
| Outbox storage | **IndexedDB** (async, transactions, flushed to disk, room); `localStorage` (synchronous, strings, ~5 MB, written to disk lazily so a crash can lose the last set); a service worker's Background Sync (Chromium only, secure context only) | IndexedDB |
| A resend after a lost reply | **The server answers a repeated write** (one comparison on the server, no new column); the client compares on `stale` (a second round trip and logic on every client); client idempotency keys (a new column and rule) | repeated write |
| A record changed while a write waited | **patch over the held version at each send** (offline edits never fail `stale`); the editors' W8 rule (show a message: there is no page to show it on when the send happens later) | patch at send |
| Testing IndexedDB | **an in-memory store behind the same interface in jsdom, the real one in Playwright** (no new package); `fake-indexeddb` (a new package; ruling needed) | memory + Playwright |
| Alarm timing | **Web Audio scheduled on the audio clock** (on time in a throttled background tab); `setTimeout` then play (late by up to a minute in a hidden tab); an `<audio>` file (W12 has no files) | audio clock |
| Rest end notice when locked | notification (can't be scheduled; needs the page running); Web Push (internet push service, VAPID, the server calling out); **keep the screen on** (wake lock) | wake lock |
| Real time while both log | 6d's channel now (takes 6d-2 into 5b: axum `ws`, a dev dependency, the bigger half of 6d); **a 15 s refresh on the session page until 6d** | 15 s refresh |
| Where to correct a set | **session detail page from Stats** (room for an editor, a page with SAVE per "Close or back"); on the session page (crowds the form, which stays the device's); a layer (an edit is a page, not a layer) | session detail |
| What a correction is | changing `weight_g` and `reps` in place (simpler; the old values are gone from the server); **hide the old set and add a new one** (`corrects`; nothing overwritten, the server only lets a set's `hidden` change) | hide + new |
| Picture conversion | **in the browser** (no new crate, the server only checks bytes; the browser decodes what the phone's camera makes); on the server with the `image` crate (a new crate, decoding untrusted files on the server) | browser |
| Picture storage | **SQLite table** (in the backups); files in the data folder (not in the backups); a data URL in the record (16 KiB cap; fills the board's journal) | SQLite |
| START | **the dashboard's split bar and OTHER ROUTINE** (the device's way in); a START per routine on ROUTINES too (two ways, and ROUTINES is an editor) | split bar |

## Failure modes

| What fails | The session page |
| --- | --- |
| No signal at the gym | Logs, undoes, `+1 MIN`, rest and alarm work; the banner counts waiting writes; they go when the signal is back |
| A reload or a closed tab while offline | Over HTTPS the app opens from the service worker with the replica cache and the outbox; over plain HTTP the page needs the server to load (no service worker), the outbox waits in IndexedDB |
| The server's reply lost | The resend is a repeated write: confirmed, stored once |
| The session expired (401) | Writes wait; LOG IN, then they go |
| The server refuses a write | Kept as a refused write, counted in the banner |
| The browser clears storage | `persist()` asked; an installed or often-used site keeps it. Safari may clear a site's storage after 7 days without a visit: the outbox empties in seconds online, so only a set logged and never sent for a week is at risk |
| The phone's clock is off | Times are server time (median offset); a phone that has never reached the server uses its own clock |
| Two tabs | Both show the outbox; a double send is stored once |
| No sound | No tap yet: the line says to tap; locked phone: not played late; Off: none |

## Mockups

Written for this plan in `docs/mockups/project/` (as the existing `.dc.html`), reviewed with `caw-ux-review`:

| File | Change |
| --- | --- |
| `WebDashboard.dc.html`, `WebDashboardPhone.dc.html` | the split bar with its chevron part; `reason` `other` (the OTHER ROUTINE layer open) and `running` (IN PROGRESS, no chevron part, the session pill on the side menu and the phone's top bar) |
| `WebSession.dc.html` (+ `WebSessionPhone`, `WebSessionRest`, `WebSessionRestPhone`, `WebSessionOverPhone`) | IN PROGRESS for SESSION RUNNING, one segmented variant switch on both widths (the phone's pill button goes); states `howto` (picture, NOTE, STEPS; replaces `note`), `start` (NOT STARTED, the first exercise with sets left, no pill, the wake-lock line), `waiting` (offline: the banner with the count, the tap-for-alarm line), `variant` (B2 picked after Skull crushers (B1) had sets: it stays last with its tag) |
| `WebSessionDetail.dc.html` (new) + `WebSessionDetailPhone.dc.html` (new) | the session detail page with the session pill on the side menu and the phone's top bar (a session runs): `list` (HIDE and UNHIDE rows; on the phone a visible row ends in the forward chevron), `edit` (a set's editor, unsaved; wide marks the selected row) |
| `WebExercises.dc.html` | `screen` `uploaded`: the chosen picture as the draft's, "New picture, not saved yet", CHOOSE PICTURE, USE BUILT-IN, the help line and the board line |

## Rulings (WS1–WS22)

Decided unattended. Each: decision — why — cost if wrong.

- **WS1 Order.** 5b before 6d; 5b takes 6d-1, 6d-3 (widened) and 6d-7's server clock. — Above. — If 6d went first,
  5b would drop Tasks 1, 2's `rest` part and 4.
- **WS2 Addresses.** `/session`, `/session?routine=<id>&variant=<n>`, `/sessions/<id>`. — The router's pattern (W13).
- **WS3 The device's session rules,** ported with the device's constants and host-test values (250 g, 0–500 kg, reps
  0–100, `+1 MIN` 60 s, over shown to 9:59, LOG inert 1 s). — One history, one behaviour (Y11).
- **WS4 Server time** for every time the session page writes or counts; the local date of it for `day`; the offset
  kept in the cache. — The board's clock is the server's (6d).
- **WS5 The web outbox holds only `set` and `session` writes** (logging, undo, `+1 MIN`, variant, corrections, hides,
  the Stats page's HIDE too); editors keep W6/W8 (straight to the server, stale shown). — P1 is about logged sets;
  editors have a page to show `stale` on.
- **WS6 Patch at send,** one pending write per record, merged while unsent; `rev` decides what a reply confirms.
- **WS7 Repeated write** on the server, checked before `stale`.
- **WS8 Logged records widened** as little as possible: a set only `hidden`; a session `hidden`, `variant`, `rest`;
  `bad_set` on a new set's numbers.
- **WS9 Sends:** batches of at most 100 in queue order; backoff 2, 4, 8, 16, 30 s; the triggers above; 409 once again
  at once; 422 → refused; 413 → halve.
- **WS10 IndexedDB** `sibyl-workout` v1, stores `records`, `meta`, `outbox`, `refused`; strict durability;
  `persist()` on the first pending write; none → memory and a warning.
- **WS11 The replica cache** loads first and counts as loaded; LOG OUT erases `records` and `meta` only, and asks first
  while writes wait.
- **WS12 No new package:** IndexedDB is tested through an in-memory store in jsdom and for real in Playwright.
- **WS13 The rest end** is 6d's `rest {set_id, ends_at_ms}`; the board reads it from 6d-6 on.
- **WS14 The alarm** is scheduled on the audio clock, turned on by the first tap, never played late (more than 2 s
  after the end), and there is no notification and no vibration.
- **WS15 Wake lock** while the page is shown and visible; the dim line when it can't be had.
- **WS16 A 15 s refresh** of the replica while the session page is visible, until 6d's channel.
- **WS17 The split bar** as the device's: main part opens the session page, chevron part OTHER ROUTINE (not while a
  session runs, not without another startable routine), no forward chevron.
- **WS18 The session pill** is part of `SbAppShell`: the side menu's first item, the phone top bar's end.
- **WS19 Set corrections** on the session detail page: a correction hides the old set and adds a new one with
  `corrects` (SAVE with "Unsaved changes"); HIDE and UNHIDE per set at once; through the outbox.
- **WS20 Pictures:** made in the browser (480 px square JPEG ≤ 256 KiB), `POST`/`GET /api/v1/pictures`, a SQLite table,
  64 MiB in all, `picture_upload` in the exercise record, never deleted; the board later.
- **WS21 REORDER's DONE** is a plain button on the web, SAVE the one filled (the board's ruling of 2026-12-25).
- **WS22 Plan 6e's media bar** goes on the session page (the mockup's `music` slot), not on the dashboard: by 6e the
  session page exists (6e's pick 2 was "until plan 5b's session page takes it"). A note goes on 6e-7.

## Open questions for the owner

Each has the answer built unless the owner says otherwise.

1. **5b before 6d,** with 5b taking server time, the rest end format and the web server clock from 6d? Recommended:
   yes (above).
2. **No notification at the end of a rest;** the screen stays on instead (a locked phone can't be told without an
   internet push service). Recommended: yes.
3. **Uploaded pictures on the board:** later, in a firmware plan (fetch the JPEG, decode at 120 px), not in 5b.
   Recommended: yes, later.
4. **The line "The screen may sleep. Open the app at its https:// address to keep it on."** on the session page over plain HTTP. Recommended:
   show it.
5. **Correcting a set only on the session detail page** (Stats → SESSIONS → the date); the session page keeps only UNDO.
   Recommended: yes.
6. **LOG OUT with sets waiting** keeps them on that browser and sends them at the next login of any account.
   Recommended: yes.
