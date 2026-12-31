# Shared live state: the server decides, every device shows it

Draft, 2026-12-30. Revised after the expert review (`.superpowers/reviews/2026-12-30-shared-live-state-review.md`),
rewritten after the owner's clarification of 2026-12-31 (the server arbitrates the live session state and pushes it),
then revised after the second review (`.superpowers/reviews/2026-12-31-shared-live-state-v2-review.md`: build after
fixes, 0 Critical, 4 Important, 12 Minor; the pattern confirmed as the standard authoritative server with optimistic
clients; every finding is fixed here). Plan: `docs/superpowers/plans/2026-12-30-shared-live-state.md`.

## Why

Owner, 2026-12-30 (OWNER-NOTES): "try to not make the web and the board compete with each other in terms of the state
so that they're synced. For example, if I log a workout set, then the timer might start. So, ideally, the timer would
be the same on both devices If possible."

Owner, 2026-12-31 (OWNER-NOTES), clarified: "if I'm on multiple devices and have the web page open and do activity, the
server need to figure out how to merge the activity and asap push out the current state to the devices so they're in
sync … if the timer I start on the board is running, my other ipad for example should be able to get the same timer
started on their side, and if two started the same time, conflict has to be sorted out by the server and pushed out to
the devices as the arbitrator of truth." Other devices follow what was done on one.

Bounds that hold: REQUIREMENTS Y12 (the board stays fully usable with the server down; nothing on it waits for the
server), P1/Y3 (never lose a logged set), Y13/Y14 (server time; real-time sync over the changes channel), the slice
rules (one owner per table, one entry point; GLOSSARY "Slice owner").

Scope: the running session's live state: the session (started, ended, routine, variant), the rest (start, `+1 MIN`,
end, alarm) and the current exercise and set. Out: the dashboard, stats, editors (record-based, decided by R9).

## Server as the single source of truth

For the owner, in plain words.

- **Everything you do goes to the server.** A logged set, an undo, a `+1 MIN`, a variant switch, from the board or any
  web page (iPad, phone, laptop).
- **The server decides the current state** of the workout: which session is running, which rest is counting and when
  it ends, and which exercise and set come next. It works this out from everything it has received, in one place, by
  fixed rules.
- **It sends that state to every open device at once.** Start a rest on the board and your iPad shows the same timer,
  ending at the same moment, about half a second later. Log a set on the iPad and the board moves on to the next
  exercise too.
- **When two things happen at the same time, the server settles it** and every device shows its answer:
  - two sets logged at once on two devices: both are kept, and the rest follows the one you logged later, by the time
    you tapped (each device's clock is kept within about 50 ms of the server's, so "at once" really is a tie and the
    tie has a fixed winner). Not by which reached the server first: the board sends a moment later than the web, and a
    board that was offline would always lose;
  - two devices starting the same routine at once (two sessions): the server treats them as one session, the one that
    started first, and every next set of that routine joins it (a set of another routine still starts its own);
  - `+1 MIN` on two devices at once: both minutes count (question 2).
- **Your own tap shows at once**, on the device you tapped, on top of the server's last state, before the server has
  answered. When the server's answer comes (normally within a fraction of a second), every device, including yours,
  shows it. A tap always acts on what your screen shows: `+1 MIN` adds to the rest you see.
- **The board still works without the server** (Y12: "the device stays fully usable with the server down"). It then
  works the state out itself from what it has. When the server is back, the board sends what it did, the server
  decides again with everything together, sends the result, and the board takes it.
- **Still per device:** stopping a ringing alarm (it stops by itself after 5, 10 or 30 s; question 3) and the numbers
  you are typing into the form before you log them.

This is the usual pattern for shared live state (game servers, collaborative apps): the server is the authority, a
device shows its own action at once and then takes the server's answer. One difference makes it fit here: the server
works the state out from the stored history instead of keeping a separate copy, so a restart or a restore can never
leave the two disagreeing, and the offline board reaches the same answer from the same history.

Latency target: **from a tap on the board to the iPad's screen, about 0.1–0.3 s on the home network, at most 1 s**;
from the iPad to the board about 0.2–0.5 s (details under "Latency").

## What can differ today

Read in `firmware/components/{app,session,history,sync,local_time}`, `server/web/src/model/session.ts`,
`server/web/src/app/pages/session/*` (branch `fix-session-offline`, the newest web; line references to be checked again
once it is on main), `server/src/slices/records`, and `docs/walks/2026-12-30-web-board-walk.md`.

Today every piece of session state is either derived from synced records (`set`, `session`) or kept on one screen.
After a full sync, derived state agrees. The disagreements are in the window before that, in concurrent writes, and in
what each screen keeps for itself.

| # | State | How it is decided today | Where they disagree |
| --- | --- | --- | --- |
| 1 | Rest end (start, `+1 MIN`) | Derived on each side by the same rule: the session's last counted set's `logged_at_ms` + its rest, or the session record's `rest.ends_at_ms` while `rest.set_id` is that set (board `session::get_rest_end_ms`, web `restEndMs`). `+1 MIN` writes the whole `rest` as an absolute end (current end + 60 s). | (a) `+1 MIN` on two devices within the sync window: both write "E + 60 s", R9 keeps one: a minute is lost. (b) The same with the board offline: the later write wins on reconnect, the other minute is lost. (c) The board's `+1 MIN` rewrites its whole copy of the session record (`TrainingStore::rewrite_session`), so a variant change on the web it has not pulled yet is undone; the web's `+1 MIN` does the same to an offline board's variant change (a web write is the whole `data`, stamped with server time). (d) The rest of a hidden exercise: the web's `restOf` skips hidden rows and falls to the exercise's own rest, the board's `get_rest_s` takes the routine entry's. |
| 2 | The second the readout shows | Board: the system clock, set from server replies only when it is ≥ 1 s off (`kMinOffsetMs`, `clock_service.cpp`), from any one reply; the session screen ticks every 1000 ms from when it opened (`kRestTickMs`), not at the turn of the second. Web: `serverNow()` (median of 5 round-trip-corrected offsets) and a redraw at each turn of the second (`useSecondTick`). | The board can be up to ~1 s off the server and draw up to ~1 s late: the two readouts can differ by up to 2 s. |
| 3 | How soon a change shows elsewhere | Web: writes at once; pulls at once on a stream message. Board: pushes 1 s after its own write (`kOwnWritePushMs`); pulls on a stream message, but the open session screen does not redraw on a pulled change (`AppController::apply_training_change` refreshes only its media bar). | Board → web ≈ 1.3–1.5 s. Web → board: redrawn at the next 1 s tick while a rest shows; with no rest showing, not until a tap or the session's end. |
| 4 | Rest alarm | Each device fires at the end it computes. Web: every open session page rings on its audio clock (after a first tap). Board: alert wake, and the rest alarm on Home Assistant, sent only by the board. A tap stops it only where it was tapped. | Fires at different moments when #1–#3 differ. With the board off, a rest started on the web rings no Home Assistant speaker. Stopping is local. |
| 5 | Skip / end of a rest | No skip (S5a): logging the next set ends the rest; the session's end (newest counted set + gap) ends it too. | Only by #3's delay. |
| 6 | Session started | The first set creates a `session` record on the device that logs it (`planLogSet`, `TrainingStore::log_set`); a set joins the running session of the same routine. | Two devices logging a first set of the same routine within the sync window (or one offline) make two sessions; afterwards each next set joins the session of the newest set. |
| 7 | Session ended | The newest counted set + the settings' gap, the same rule on both. | Only by #3's delay. |
| 8 | Set number | `set_no` = sets done + 1, worked out where it is logged. | Concurrent logs give two "SET 2" (walk F09). The counts (`done`) agree. |
| 9 | Selected exercise | Kept by each screen. Board: always pinned to the exercise shown (`SessionController::make_view` sets `selected_`), so it stays on an exercise whose sets are done. Web: the tapped one, else the first with sets left, so it moves on. A set logged elsewhere moves neither. | After a set logged on one device the other may show another exercise. |
| 10 | Form values being typed | Kept by each screen per exercise; the prefill is derived the same way on both. | Drafts are local, by design. |
| 11 | Running session's variant | The `session` record's `variant`, R9. The board's open session screen keeps the variant it opened with (`variant_index_`); a pulled change does not switch it. | The board keeps listing (and logging with) the old variant after the web switched it; and #1c. |
| 12 | Undo | Each screen hides the selected exercise's last visible set. | Undo on two devices at once hides two sets (each can be shown again with UNHIDE on the web). |
| 13 | Rows of another variant | Web keeps an exercise of the other variant with sets in this session listed; the board drops it (documented in `docs/features/web-session.md`). | Deliberate. |
| 14 | Order of two sets in the same ms | Board: `logged_at_ms`, then `seq` (0 for pulled). Web: `logged_at_ms`, then replica order. | Which one is "last" (the rest's set) can differ. Rare. |

What breaks the owner's "the same timer" is: `+1 MIN` as an absolute value under last-write-wins (#1a–c), the board's
clock and tick (#2), and the delays (#3).

## Approaches

### A. Each device derives the state from synced records (the first draft; rejected on its own)

`+1 MIN` becomes an insert-only `rest_change` record and every device works the rest out from the records it holds.

- For: no new message; Y12 by construction.
- Against: nobody decides; devices agree only once they hold the same records. The owner asked for the server to
  decide and push. A's records, clock and latency fixes stay as the inputs of S.

### S. The server decides the live state from the records and pushes it (chosen)

The authoritative-server / optimistic-client pattern: a device applies its own tap at once on top of the server's last
state; one server slice, `live_session`, decides the live session state from the records by rules it owns (L1–L7),
including the conflict rules, and pushes it to every open stream as a `live` message; a device drops its prediction
once the server's answer covers its write (by change number). Offline, the board decides by the same rules from its
journal (Y12) and takes the server's state when it is back.

- For: one decider, as the owner asked; conflicts settled once; the state is computed from records, never stored, so a
  restart, a restore or the data-safety replay can't make it disagree with the history; the rules are deterministic
  from records (not "first received wins"), so the offline board, the server and the web reach the same answer.
- Against: the rules live in three languages (server Rust decides; board C++ and web TypeScript predict and work
  offline). One fixture, with whole-state cases, run by all three, keeps them equal.

### B. Live state held only on the server, changed by commands (rejected)

A table of live state, changed through commands and pushed. The board offline still needs its own copy (Y12), so
queued commands need a replay rule; the table can disagree with the records after a restore or a crash; a command
outbox on both clients. S gets the same "server decides" from the records alone.

## The design (S)

### Inputs: the records

- `set`, `session` (unchanged), and the new kind `rest_change` (GLOSSARY "Rest change": one `+1 MIN`, kept as its own
  record so every tap counts):

  ```json
  {"kind":"rest_change","data":{"session_id":"<32 hex>","set_id":"<32 hex>","add_ms":60000}}
  ```

  - Written by `+1 MIN` on the board (journal, set reserve) and on the web (one pending write, base 0), naming the set
    and session **of the state on screen** (below). Never changed afterwards; only `hidden` may change. Nothing writes
    `session.rest` any more; it is still read as `legacy`.
  - `set_id` alone decides which rest it moves; `session_id` is information.
  - Records owner: a web or MCP write of a **new** `rest_change` needs `session_id`, `set_id` as 32 lowercase hex and
    `add_ms` a whole number 1000–600000, else 422 `invalid_record` `bad_value` (field named); on a stored one only
    changed keys are checked; a stored one whose `data` would change is 422 `invalid_record` `logged_record`. Board
    pushes keep skipping content checks (OWNER-NOTES 2026-12-30).

### The live session state and the rules that decide it

GLOSSARY "Live session state" (new): the running session as the server decides it.

```
session: null, or
  id            the canonical session (L1)
  twins         other session ids merged into it (L1), at most 8, the most recently started kept
  routine_id, variant
  started_at_ms the canonical session's
  ends_at_ms    when it stops running without another set (last set + the settings' gap)
  last_set      {id, exercise_id, logged_at_ms}
  rest          null, or {set_id, ends_at_ms, total_ms}
  next          null, or {exercise_id, set_no}
```

Rules (decided on the server by `live_session`; predicted and computed offline by the board and the web; pinned by
`protocol/fixtures/live-state.json`):

- **L1 Running session and twins.** Candidate sets are the counted sets (GLOSSARY "Counted") with `logged_at_ms` ≤
  `now + 60 s` (a set stamped further ahead, from a wrong clock, is ignored until its time). The running session is the
  session of the newest candidate set (L2) while `now < that set's logged_at_ms + gap`. Its **twins** are the other
  counted sessions of the same routine (routineless matches routineless) whose spans overlap it (a span: started_at_ms
  to its last candidate set + gap). The group's **canonical** session is the earliest started (tie: the lower id).
  Sets done, the last set and `next` count the whole group. **A set joins `live.session.id` only when it is of the same
  routine** (routineless matches routineless); a set of another routine joins that routine's running session, else
  starts one (unchanged rule). The records stay as they are (P1); grouping twins in the history is question 8.
- **L2 Order of sets.** `logged_at_ms`, then id (higher id later). Two sets logged at once on two devices: both kept;
  the later by this order is the last set. Why the tap's time and not the server's receive order: it is the user's
  action, it can be worked out again offline and after a restore, and receive order would favour the web (the board
  pushes after its journal write) and always put an offline board's sets last. Approximate record times (`approx`:
  last known time + uptime) err early, so they never win by mistake.
- **L3 Rest end.** For the last set `L`, its rest `R` (the routine entry at the canonical session's variant, then any
  variant's entry, then the exercise's own, hidden exercises included):
  `end = max(L.logged_at_ms + R*1000 + Σ add_ms, legacy)`, the sum over the newest version of each `rest_change` id,
  not hidden, with `set_id == L.id`; `legacy` = **`L`'s own session's** `rest.ends_at_ms` only when its
  `rest.set_id == L.id`. `rest` is null unless `end > L.logged_at_ms`. `total_ms = end − L.logged_at_ms`.
- **L4 `+1 MIN`.** Every rest change counts (two at once: two minutes; question 2). One naming an older set counts for
  nothing and stays stored.
- **L5 Next.** The same exercise as `L` while its row is open, else the first open row; a row is open when its exercise
  is not hidden and its sets done (the group's) are fewer than planned; rows are the routine's items at the canonical
  session's variant. `set_no` = that exercise's sets done (the group's) + 1. Without a routine: `L`'s exercise,
  `set_no` done + 1.
- **L6 Variant.** The canonical session record's `variant` (its versions decided by R9).
- **L7 End.** `session` is null once `now ≥ ends_at_ms`. Devices apply `ends_at_ms` themselves, by server time; the
  server also decides again at that moment and pushes the null state.

The readout (whole seconds left rounded up, seconds over rounded down, shown until 9:59 over) and the alarm stay on
each device, counted against server time from `rest.ends_at_ms`.

### The fixture

`protocol/fixtures/live-state.json`, run by `cargo test` (the decider), the board's host tests and the web's vitest.
Part cases pin each rule; **whole-state cases pin how they compose**, which is what can drift between three languages:

- `state_cases` (the whole decision): each a small world (records as pulled, `now_ms`, `gap_min`) and the expected
  whole `session` object exactly as the `live` message carries it (or null). At least: one set (rest, next); twins with
  sets on both sides (`next.set_no` counts both); the canonical session on another variant than the newest set's
  session; routineless; no counted set → null; `now == ends_at_ms` → null and `now == ends_at_ms − 1` → running;
  a hidden last set (L, rest and next move together); two sets in the same ms on two sessions; a set 61 s ahead of now
  ignored, one 59 s ahead taken; legacy on a twin's set (L3 reads `L`'s own session); more than 8 twins (the cap).
- `end_cases` (L3): no change; one; two from two writers; one for an older set; one whose `session_id` differs
  (counts); a hidden one; one id in two versions (counts once, the newest); legacy above, equal to and below the sum;
  legacy naming an older set; rest 0 plus one change (shows); the last set hidden.
- `order_cases` (L2), `next_cases` (L5), `twin_cases` (L1): as their rules.
- `join_cases` (L1's joining): the live session's routine → joins `live.session.id`; another routine with a running
  session of its own → joins it; another routine without → new session; routineless with a routineless live session →
  joins.
- `readout_cases`: 61 000 ms left → 61 s; 60 001 → 61; 1 → 1; 0 → over 0; 999 over → over 0; 1 000 over → over 1;
  599 999 over → over 599, shown; 600 000 over → gone; each with its permille.

### The server: the `live_session` slice

- A new slice `server/src/slices/live_session`: owns no table, writes nothing, the only code that decides the live
  session state. A projection, not an owner; it reads only through `records`' entry points and imports nothing from
  `records`' store (the boundary test checks it). `ARCHITECTURE.md` lists it.
- **Incremental projection.** It keeps an in-memory index of the kinds it needs (sets ordered by (`logged_at_ms`, id),
  sessions, rest changes by `set_id`, routines, exercises, settings), fed by `records.changes(since, 500)` from its own
  cursor: at start from 0, then on each new change number. Each page is **one locked read** that returns the records,
  `next` (the newest change number it scanned) and `db_id` together, so the state is always stamped with the change
  number of exactly the records it was decided from (review I2). A page with another `db_id` (a restore, the
  data-safety replay) drops the index and loads again from 0.
- **Decide only after a whole read.** Nothing is decided or published while a page says `more`: the task pages until
  `more` is false and only then decides, so a record changed between two page reads comes back in a later page with
  its newest version and the stamp (the last page's `next`) is the database's newest change number at that last lock.
  A burst of more than 500 changes is published once, stamped at its end.
- **Nothing before the first load.** The task publishes only once its first full load has ended; until then a stream
  sends no `live` message (a device shows its own decision), never a placeholder `session: null`.
- **The index replaces versions.** `apply` puts a record's newest version over the old one: a set hidden, or changed by
  a board push, moves or leaves the ordered set index and the per-session counts. The counted flags (GLOSSARY
  "Counted") are kept inside the index and updated by `apply`, not rebuilt over every set at each decide.
- **Decide** runs on the index, outside the database lock, so it never holds up a push or a web write. Budget: ≤ 5 ms
  per decide on a seeded 3-year history (about 20 000 sets, 1 000 sessions), checked by a timing test.
- **Publish on every new change number**, even when no field moved, so `live.change_no` always reaches the newest
  number and a device waiting for its write's number is never left waiting (review I2). Also at the running session's
  `ends_at_ms` (L7), and at the earliest ignored future set's `logged_at_ms − 60 s` (L1's guard: that set becomes a
  candidate without any write); each sleep is worked out from `clock.now_ms()` and set again at every decision.
- The counted rule is one function shared by `stats` and `live_session`: moved out of `stats` into a pure module
  `server/src/rules/counted.rs` (no table; the boundary test allows it).
- Each decided state is serialised once (an `Arc<str>`), not per stream.

### The stream: the `live` message

- A stream opened with `?live=1` (`GET /api/v1/stream?live=1`) gets, besides `changes`:
  `{"type":"live","db_id":"…","change_no":N,"server_time_ms":T,"session":…}`, once at open and then for every new
  published state; at most one per 200 ms on one stream (the floor between two messages; the first after a quiet
  spell goes at once), the latest only; at most 1 KiB, guaranteed by the twins cap.
- A stream without `?live=1` (a board or a web tab from before this release) gets no `live` message.
- The push reply (`POST /api/v1/sync`) gains `change_no`: the server's newest change number after the commit. The web
  write reply already carries each record's `change_no`.

### Devices: the server's state plus their own pending taps

Each device holds the last `live` message, its **confirmed change number** (board: the push reply's `change_no`; web:
the newest `change_no` of its write replies, kept in the shared IndexedDB store together with `removePending`, so
every tab of one browser reads the same number) and its **pending writes**, the writes the last `live` message may not
include yet:

- board: its unacknowledged own records, plus the records of each acknowledged push whose reply `change_no` is above
  the last `live` `change_no` (tracked per push as its sequence range and reply `change_no`, dropped once a `live`
  message reaches that number);
- web: the shared outbox's pending writes, plus the replica's records whose `change_no` is above the last `live`
  `change_no` (a write leaves the outbox when confirmed, before the `live` message that covers it arrives; records of
  other devices in that set are harmless, they are a prediction too).

- **Online** (the stream is open and a `live` message from the same `db_id` has come): show the `live` state with the
  device's pending writes applied on top (the prediction):
  - a pending `rest_change` whose `set_id` is the shown `rest.set_id`: `rest.ends_at_ms` and `total_ms` + `add_ms`;
  - a pending own set later (L2) than `last_set`: `last_set`, `rest` and `next` worked out for that set by L3 and L5
    (its rest changes: the pending ones naming it; counts: the device's records plus that set); a pending set that
    starts another routine's session: `session` worked out for it;
  - a pending variant write: `variant`, and `next` again;
  - a pending set earlier than `last_set`, or a pending hide of a set that is not `last_set` (the board's undo hides
    the selected exercise's last set): the group's counts change, so `next` (its `set_no`, or the next exercise) is
    worked out again with that set added or removed;
  - a pending undo of the shown `last_set`: the device's own decision over its records with the undo applied. This is
    the one exception to "never the own records while online", and it lasts only until the undo is confirmed.
  Once the `live` message's `change_no` reaches the confirmed number and nothing is pending, this is just the `live`
  state. A device never falls back to its own records while online, because they may lag the `live` message (the pull
  lands up to ~0.6 s later).
- **Offline** (the stream is down, or no `live` message yet): the device's own decision, L1–L7 over its records,
  unconfirmed ones included.
- **Taps act on the state on screen.** `+1 MIN` names the shown `rest.set_id` and that set's session; LOG SET joins the
  shown `session.id` when the routine matches (L1), else the routine's own running session, else a new one. So a tap
  right after a `live` message and before its pull lands acts on what the screen shows.
- A `live` message from another `db_id` is ignored; on a database change (`change_db`) the confirmed number resets to 0.
- The switch between states is silent. The web's waiting banner and the board's status word already say when a device
  is offline.

What a device takes from the shown state: the rest (countdown, alarm, progress), the session it joins, `next` for the
selection, `ends_at_ms` (the session and the pill end at that moment by server time). The exercise list and its counts
come from the records, which the same notice pulls.

### Following what was done on another device (owner, 2026-12-31: yes)

- **Selection.** A screen moves its selected exercise only when the shown state's `last_set` is **later** (L2) than the
  last one this screen has seen **and** was not logged here (board: a pulled set or one not in its store yet; web: an
  id this page did not enqueue, so a set from another tab of the same browser counts as elsewhere). It moves to the
  shown `next.exercise_id`. "Last seen" is seeded at the first render without moving, so an undo here, a first load or
  a reload moves nothing. Typed values stay; a tap still picks freely.
- **Variant.** The board's open session screen takes the shown variant at each refresh, unless its own variant write
  is in flight.
- **Redraw.** The board's open session screen redraws when the shown state changes (a `live` message, an own write)
  and when a pull ends.

### Offline board: how its state merges when it is back

Nothing on the board waits for the server (Y12). Offline it logs, undoes, adds minutes and shows its own decision.
When it is back: its outbox goes up (at once), the server stores by R9, decides again with everything, and pushes; the
board shows the `live` state with what is still pending on top, then the plain `live` state once confirmed.

| What | Decided by | What is shown |
| --- | --- | --- |
| Sets | All kept (P1); L2 picks the last. | If the board's offline set is the newest, every device's rest jumps to it (maybe over); if not, the board snaps to the newer one. |
| `+1 MIN` | L4: all count. | A minute on a rest that a newer set ended counts for nothing. |
| Two sessions of one routine | L1: one group, the earliest canonical. | Every device shows one session; next sets of that routine join the canonical one. |
| Variant | R9 on the canonical session record (L6). | The board's open screen takes it. A variant the offline board chose on a session that turns out to be a twin is dropped: the group uses the canonical session's variant. |

### Clocks

- Web: unchanged: `serverNow()` = browser clock + the median of the last 5 round-trip-corrected offsets.
- Board: one clock. `ClockService` keeps the last 5 workout-server samples and uses the one with the lowest round trip,
  carried forward by uptime; it steps the clock only when that round trip is ≤ 300 ms and the clock is ≥ 50 ms off.
  Why 50 ms: the best of 5 samples on the LAN has a round trip of ~10–40 ms, so its error is ~5–20 ms; 50 ms stays above
  that noise (no flapping) and keeps the board within ~50 ms of the server; 100 ms would double the time the readouts
  show different digits for no gain. SNTP and the Date header keep 1000 ms.
- Both redraw 15 ms after the turn of the second (`((end − now) mod 1000 || 1000) + 15`).
- Result: the board's and a web page's readouts agree within ~50 ms plus the draw (~33 ms on the board).

### Latency

| Step | Board → iPad | iPad → board |
| --- | --- | --- |
| The tapped device shows it | at once (prediction) | at once (prediction) |
| To the server | board push at once after its journal write (writes made during a push go in the next one), ~30–100 ms | web write at once, ~10–50 ms |
| Server decides and pushes `live` | ≤ 5 ms, then at once (≥ 200 ms between two messages on one stream) | same |
| Other device shows it | iPad: at once on the message | board: Wi-Fi modem sleep ~100–300 ms, then at once on the message (no pull wait) |
| Total | **~0.1–0.3 s, at most ~1 s** | **~0.2–0.5 s** |

Optional later: `WIFI_PS_NONE` on the board (USB power) would take ~0.1–0.3 s off iPad → board. Flash and power: USB-C
5 V, no battery; pushing at once makes a burst (a set and its undo, quick `+1 MIN` taps) two or three pushes, each with
one sync-marks write, negligible for a wear-levelled flash.

### Versions and deploy order

- Additive everywhere: the kind (old clients keep unknown kinds: server R8, board `RecordKind::other`, web null), the
  `live` message (opt-in by `?live=1`), the push reply's `change_no` (old boards ignore it). No version number changes.
- **Deploy order: server and web first, then flash the board** (same sitting). Until the board is flashed it sees no
  web minutes and no `live` state; a web tab opened before the update sees neither until reloaded (reload phone tabs
  after an update; optional later: an older tab reloads itself on a build id).

### Slices and owners

- Server: `records` stays the only writer of the records table (plus `rest_change`'s rules in `check_content` and
  `logged_record_kept`); `live_session` is the only decider and writes nothing; `rules::counted` is shared by `stats`
  and `live_session`; `api/stream.rs` sends what `live_session` publishes. No new table or endpoint.
- Board: `history::TrainingStore` stays the only writer of the journal; `TrainingState::rest_changes` indexed by
  `set_id`; the rules and `LiveState` live in `session/model` (pure); `sync` parses the `live` message; `app` holds the
  shown state.
- Web: the outbox stays the only writer; `records.ts`/`replica.ts` carry `restChanges`; `session.ts` holds the rules;
  the replica provider holds the last `live` message and the shown state.

### Copy and screens

No new words on a screen.

## Open owner questions (recommended defaults, and the reviews' view)

1. ~~Should other devices follow what was done on one?~~ **Answered 2026-12-31: yes**, with the guard (a later set
   only, never on undo or first load).
2. Two `+1 MIN` taps on two devices at about the same time: add two minutes? **Default: yes**, every tap counts.
   Reviews: yes; no cap on the total is fine.
3. Stopping the alarm on one device stops it everywhere? **Default: no**: it stops by itself after 5–30 s; a shared
   stop needs a record per tap. Reviews: agreed; the one thing devices still do on their own.
4. ~~Merge two sessions of one routine?~~ Settled live by L1. What remains is question 8.
5. With the board off, should the server send the rest alarm on Home Assistant? **Default: not in this plan.** Review
   v2: a simple handover exists for later: the server sends it only while no `?live=1` board stream is open; the board
   sends it while connected or offline.
6. Say so when a countdown snaps to the server's state? **Default: no notice.** Reviews: agreed.
7. Number sets by their order when shown (walk F09)? **Default: yes, in a separate fix**, by L2's order. Reviews:
   agreed.
8. Two sessions of one routine started at once stay two sessions in the history (stats, session list) though every
   device shows one live. Group them in the history too? **Default: yes, as a follow-up plan, not in this one**, by
   review v2's approach: one write to the twin's **session** record, a new changeable key `merged_into: <canonical
   id>` (added to `SESSION_CHANGEABLE`); the history, stats and MCP views group by it with the same L1 rule. Sets stay
   as logged; nothing is hidden or re-created; R9 handles the one session write. (Not re-homing sets by corrections:
   that doubles the records, changes set ids and breaks `rest_change` links.)

## Decisions

- **SL1** The server decides the live session state from the records (S); `live_session` is the one decider, an
  incremental projection over `records.changes`.
- **SL2** `+1 MIN` is an insert-only `rest_change`; nothing writes `session.rest`; it is read as `legacy`, from `L`'s
  own session.
- **SL3** Deploy order: server and web, then the board.
- **SL4** Board clock: the lowest round trip of the last 5 server samples; step at ≥ 50 ms off when that round trip is
  ≤ 300 ms.
- **SL5** Both redraw 15 ms after the turn of the second.
- **SL6** The board pushes at once after its own write; the server sends at most one message per 200 ms per stream.
- **SL7** Online, devices show the `live` state plus their pending writes; offline, their own decision; taps act on the
  shown state.
- **SL8** One fixture, `protocol/fixtures/live-state.json`, with whole-state cases, run by the server, the board and the
  web.
- **SL9** Twins (L1): sessions of one routine whose spans overlap are one live session; the earliest is canonical; a
  set joins it only when of the same routine.
- **SL10** Other devices follow a later set logged elsewhere (selection) and the stored variant.
- **SL11** `live` is published on every new change number and stamped with the number of the records it was decided
  from; it carries `db_id`.

## Testing

- The fixture on all three sides; server content, logged-record, projection, timing (≤ 5 ms per decide on a 3-year
  history) and publish tests; stream tests for the opt-in, the cap, every change number and the push reply's
  `change_no` (`cargo test`).
- Board host tests: `+1 MIN` writes one `rest_change` naming the shown set; prediction over `live`; no flash back
  between a `live` message and its pull; offline decision; the session screen follows; clock filter; tick waits.
- Web vitest: one `rest_change` and no session write; prediction and the shared confirmed number across tabs; joining
  only the same routine; selection follows a later set (another tab included), not an undo or a first load.
- After the build, the owner's walk: board and iPad side by side; log on the board (iPad follows), `+1 MIN` on both at
  once, start the same routine on both at once, cut the board's network, log and tap, reconnect.
