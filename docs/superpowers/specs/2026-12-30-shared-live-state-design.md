# Shared live state: the server decides, every device shows it

Draft, 2026-12-30. Revised after the expert review (`.superpowers/reviews/2026-12-30-shared-live-state-review.md`:
build after fixes; every finding is kept here), then rewritten after the owner's clarification of 2026-12-31: the
server arbitrates the live session state and pushes it. Plan: `docs/superpowers/plans/2026-12-30-shared-live-state.md`.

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
  - two sets logged at once on two devices: both are kept, and the rest follows the later one;
  - two devices starting the same routine at once (two sessions): the server treats them as one session, the one that
    started first, and every next set joins it;
  - `+1 MIN` on two devices at once: both minutes count (question 2).
- **Your own tap shows at once**, on the device you tapped, before the server has answered. When the server's answer
  comes (normally within a fraction of a second), every device, including yours, shows the server's state. If someone
  else's action came first, your screen moves to match.
- **The board still works without the server** (Y12: "the device stays fully usable with the server down"). It then
  works the state out itself from what it has. When the server is back, the board sends what it did, the server
  decides again with everything together, sends the result, and the board takes it.
- **Still per device:** stopping a ringing alarm (it stops by itself after 5, 10 or 30 s; question 3) and the numbers
  you are typing into the form before you log them.

Latency target: **from a tap on the board to the iPad's screen, about 0.3–0.5 s on the home network, at most 1 s**;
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
clock and tick (#2), the delays (#3), and that nobody decides: each device works the state out for itself.

## Approaches

### A. Each device derives the state from synced records (the first draft; rejected on its own)

`+1 MIN` becomes an insert-only `rest_change` record and every device works the rest out from the records it holds.
Inserts never conflict, so the result converges after each device has pulled.

- For: no new message; Y12 by construction.
- Against: nobody decides. Each device decides for itself and they agree only once they hold the same records; the
  owner asked for the server to decide and push. A's records, fixture, clock and latency fixes stay as the inputs of S.

### S. The server decides the live state from the records and pushes it (chosen)

A's records are the inputs. One server slice, `live_session`, works out the **live session state** from the records it
holds whenever they change (and when the running session's time runs out), by rules it owns, including the conflict
rules. It pushes the result at once to every open stream as a `live` message. A device shows the server's state while
it is online and caught up; its own tap shows at once as a provisional state until the server's answer comes; offline,
the board works the state out itself from its journal by the same rules (Y12) and takes the server's when it is back.

- For: one decider, as the owner asked; conflicts settled once, on the server; no new table (the state is computed
  from records, so nothing is lost in a restart or a restore); the board's offline merge is the records' union plus
  the server deciding again.
- Against: the rules live in three languages (server Rust decides; board C++ and web TypeScript compute the same for
  their own taps and offline). One fixture, run by all three, keeps them equal.

### B. Live state held only on the server, changed by commands (rejected)

A table of live state, changed through commands (`POST /api/v1/live/rest-minute`) and pushed.

- For: the server decides.
- Against: the board offline still needs its own copy (Y12), so commands queued offline need a replay-and-merge rule;
  a new table that a restore or a crash can make disagree with the records; a command outbox on both clients. S gets
  the same "server decides" from the records alone.

## The design (S)

### Inputs: the records

- `set`, `session` (unchanged), and the new kind `rest_change` (GLOSSARY "Rest change": one `+1 MIN`, kept as its own
  record so every tap counts):

  ```json
  {"kind":"rest_change","data":{"session_id":"<32 hex>","set_id":"<32 hex>","add_ms":60000}}
  ```

  - Written by `+1 MIN` on the board (journal, set reserve, pushed like a set) and on the web (one pending write, base
    0). Never changed afterwards; only `hidden` may change. Nothing writes `session.rest` any more (review I1); it is
    still read as `legacy`.
  - `set_id` alone decides which rest it moves; `session_id` is information (review M2).
  - Records owner: a web or MCP write of a **new** `rest_change` needs `session_id`, `set_id` as 32 lowercase hex and
    `add_ms` a whole number 1000–600000, else 422 `invalid_record` `bad_value` (field named); on a stored one only
    changed keys are checked; a stored one whose `data` would change is 422 `invalid_record` `logged_record`. Board
    pushes keep skipping content checks (OWNER-NOTES 2026-12-30).

### The live session state and the rules that decide it

GLOSSARY "Live session state" (new): the running session as the server decides it. Fields:

```
session: null, or
  id            the canonical session (L1)
  twins         other session ids merged into it (L1), usually []
  routine_id, variant
  started_at_ms the canonical session's
  ends_at_ms    when it stops running without another set (last set + the settings' gap)
  last_set      {id, exercise_id, logged_at_ms}
  rest          null, or {set_id, ends_at_ms, total_ms}
  next          null, or {exercise_id, set_no}
```

Rules (one place on the server: `live_session`; the board and the web compute the same for provisional and offline
states, pinned by `protocol/fixtures/live-state.json`):

- **L1 Running session and twins.** The running session is the session of the newest counted set (L2's order) while
  that set is less than the gap old. Its **twins** are the other counted sessions of the same routine (both routineless
  counts as the same) whose spans overlap it (a span: started_at_ms to last set + gap). The group's **canonical**
  session is the earliest started (tie: the lower id). Sets done, the last set and `next` count the whole group. A
  device that logs while online joins the canonical session (`live.session.id`). The records stay as they are (P1);
  folding twins together in the history is question 8.
- **L2 Order of sets.** `logged_at_ms`, then id (higher id later). Two sets logged at once on two devices: both kept;
  the later by this order is the last set and runs the rest.
- **L3 Rest end.** For the last set `L`, its rest `R` (the routine entry at the canonical session's variant, then any
  variant's entry, then the exercise's own, hidden exercises included; review #1d):
  `end = max(L.logged_at_ms + R*1000 + Σ add_ms, legacy)`, the sum over the newest version of each `rest_change` id,
  not hidden, with `set_id == L.id`; `legacy` = the canonical session's `rest.ends_at_ms` only when its
  `rest.set_id == L.id`. `rest` is null unless `end > L.logged_at_ms`. `total_ms = end − L.logged_at_ms`.
- **L4 `+1 MIN`.** Every rest change counts (two at once: two minutes; question 2). A change naming an older set counts
  for nothing and stays stored.
- **L5 Next.** The same exercise as `L` while its row is open, else the first open row; a row is open when its exercise
  is not hidden and its sets done (the group's) are fewer than planned; rows are the routine's items at the variant.
  `set_no` = that exercise's sets done + 1. Without a routine: `L`'s exercise, `set_no` done + 1.
- **L6 Variant.** The canonical session record's `variant` (its versions decided by R9).
- **L7 End.** `session` becomes null once `ends_at_ms` has passed; the server decides again at that moment and pushes
  it.

The readout (whole seconds left rounded up, seconds over rounded down, shown until 9:59 over) and the alarm stay on
each device, counted against server time from `rest.ends_at_ms`.

### The fixture

`protocol/fixtures/live-state.json`, run by `cargo test` (the decider), the board's host tests and the web's vitest:

- `end_cases` (L3): no change; one; two from two writers; one for an older set; one whose `session_id` differs
  (counts); a hidden one; one id in two versions (counts once, the newest); legacy above, equal to and below the sum;
  legacy naming an older set; rest 0 plus one change (shows); the last set hidden (falls back, with its own changes).
- `order_cases` (L2): the same-ms tie; different times.
- `next_cases` (L5): same exercise with sets left; done → first open row; first open row hidden → the next; the last
  exercise not in the rows; none open → null.
- `twin_cases` (L1): two sessions of one routine 2 s apart → one group, the earlier canonical; same start → lower id;
  apart by more than the gap → no twins; different routines → no twins.
- `readout_cases`: 61 000 ms left → 61 s; 60 001 → 61; 1 → 1; 0 → over 0; 999 over → over 0; 1 000 over → over 1;
  599 999 over → over 599, shown; 600 000 over → gone; each with its permille.

### The server: the `live_session` slice

- A new slice `server/src/slices/live_session`: it owns no table, writes nothing, and is the only code that decides the
  live session state. It reads through `records`' read entry points (`all_of_kinds`).
- `LiveSession::decide(records, now_ms) -> LiveState` is pure; a task subscribed to `records.subscribe_changes()`
  decides again on each new change number, and at the running session's `ends_at_ms` (L7), and publishes the result on
  a `watch` channel with the change number it was decided at. The rest's own end needs no push: devices count it.
- Cost: it reads the sets, sessions, rest changes, routines, exercises and settings once per change (a home's few
  thousand records; well under a millisecond to a few ms). If it ever matters: read only the sets newer than twice the
  gap.

### The stream: the `live` message

- A stream opened with `?live=1` (`GET /api/v1/stream?live=1`) gets, besides `changes`:
  `{"type":"live","change_no":N,"server_time_ms":T,"session":…}` (the fields above, ids as 32 hex, times in ms), once
  at open, then whenever the decided state changes; at most one per 200 ms, the latest only; at most 1 KiB.
- A stream without `?live=1` (a board or a web tab from before this release) gets no `live` message, so it never logs
  "bad message" for one.
- The push reply (`POST /api/v1/sync`) gains `change_no`: the server's newest change number after the commit. The web
  write reply already carries each record's `change_no`.

### Devices: the server's state, or a provisional one

Each device holds the last `live` message (its `change_no`) and its own **confirmed change number**: the board's from
the push reply's `change_no`, the web's from its write replies. It shows:

- **the server's state** when the stream is open, a `live` message has come, the device has no own write the server has
  not confirmed (board: an empty outbox; web: an empty web outbox), and the message's `change_no` ≥ the confirmed
  change number;
- **its own computed state** (L1–L7 over its own records, unconfirmed ones included) otherwise: right after its own tap
  (provisional, normally for 0.2–0.5 s), while the stream is down, and on the board while the server is away.

The switch is silent: the readout, the selected exercise and the rest simply take the server's values ("snap"). The
web's existing waiting banner and the board's status word already say when a device is offline.

What a device takes from the server's state: the rest (countdown, alarm, progress), the session it joins when logging,
`next` for the selection (below), and `ends_at_ms`. The exercise list and its counts come from the records, which the
same stream notice pulls.

### Following what was done on another device (owner, 2026-12-31: yes)

- **Selection.** A screen moves its selected exercise only when the shown state's `last_set` is **later** (L2) than the
  last one this screen has seen **and** was not logged here (board: a pulled set; web: an id this page did not
  enqueue). It moves to the shown state's `next.exercise_id`. "Last seen" is seeded at the first render without
  moving, so an undo here, a first load or a reload moves nothing (review I3). Typed values stay; a tap still picks
  freely.
- **Variant.** The board's open session screen takes the shown state's variant at each refresh, unless its own variant
  write is in flight. With `+1 MIN` no longer writing the session record, only a variant switch competes with a
  variant switch (R9).
- **Redraw.** The board's open session screen redraws when a `live` message arrives and when a pull ends
  (`apply_training_change` → `SessionController::refresh`).

### Offline board: how its state merges when it is back

Nothing on the board waits for the server (Y12). Offline it logs, undoes, adds minutes and shows its own computed
state. When it is back: its outbox goes up, the server stores by R9, decides again with everything, and pushes; the
board shows the server's state as soon as its outbox is empty and the `live` message has caught up with its push.

| What | Decided by | What is shown |
| --- | --- | --- |
| Sets | All kept (P1); L2 picks the last. | If the board's offline set is the newest, every device's rest jumps to it (maybe over); if not, the board snaps to the newer one. |
| `+1 MIN` | L4: all count. | A minute on a rest that a newer set ended counts for nothing. |
| Two sessions of one routine | L1: one group, the earliest canonical. | Every device shows one session; next sets join the canonical one. |
| Variant | R9 on the canonical session record (L6). | The board's open screen takes it. |

### Clocks (review I2)

- Web: unchanged: `serverNow()` = browser clock + the median of the last 5 round-trip-corrected offsets.
- Board: one clock (record times and countdown agree). `ClockService` keeps the last 5 workout-server samples and uses
  the one with the lowest round trip, carried forward by uptime; it steps the clock only when that round trip is
  ≤ 300 ms and the clock is ≥ 50 ms off. Why 50 ms: the best of 5 samples on the LAN has a round trip of ~10–40 ms, so
  its error is ~5–20 ms; 50 ms stays above that noise (no flapping) and keeps the board within ~50 ms of the server;
  100 ms would double the time the readouts show different digits for no gain. SNTP and the Date header keep 1000 ms.
- Both redraw 15 ms after the turn of the second (`((end − now) mod 1000 || 1000) + 15`), so an early wake doesn't draw
  the old second first (review M4).
- Result: the board's and a web page's readouts agree within ~50 ms plus the draw (~33 ms on the board).

### Latency

| Step | Board → iPad | iPad → board |
| --- | --- | --- |
| The tapped device shows it | at once (provisional) | at once (provisional) |
| To the server | board push 200 ms after its write (was 1000), + ~30–100 ms | web write at once, ~10–50 ms |
| Server decides and pushes `live` | < 10 ms, then at once (≤ 1 per 200 ms) | same |
| Other device shows it | iPad: at once on the message | board: Wi-Fi modem sleep ~100–300 ms, then at once on the message (no pull wait) |
| Total | **~0.3–0.5 s, at most ~1 s** | **~0.2–0.5 s** |

Optional later, not in this plan: `WIFI_PS_NONE` on the board (USB power) would take ~0.1–0.3 s off iPad → board.
Flash and power (review M9): USB-C 5 V, no battery; 200 ms only splits bursts into two or three pushes (one sync-marks
write each), negligible for a wear-levelled flash.

### Versions and deploy order

- Additive everywhere: the kind (old clients keep unknown kinds: server R8, board `RecordKind::other`, web null), the
  `live` message (opt-in by `?live=1`), the push reply's `change_no` (old boards ignore it). No version number changes.
- **Deploy order: server and web first, then flash the board** (same sitting). Until the board is flashed it sees no
  web minutes and no `live` state; a web tab opened before the update sees neither until reloaded (reload phone tabs
  after an update; optional later: an older tab reloads itself on a build id).

### Slices and owners

- Server: `records` stays the only writer of the records table (plus `rest_change`'s rules in `check_content` and
  `logged_record_kept`); `live_session` is the only decider of the live state and writes nothing; `api/stream.rs`
  sends what `live_session` publishes. No new table or endpoint.
- Board: `history::TrainingStore` stays the only writer of the journal; `TrainingState::rest_changes` indexed by
  `set_id` (review M6); the rules live in `session` (pure); `sync` parses the `live` message; `app` picks the shown
  state.
- Web: the outbox stays the only writer; `records.ts`/`replica.ts` carry `restChanges`; `session.ts` holds the rules;
  the replica provider holds the last `live` message.

### Copy and screens

No new words on a screen.

## Open owner questions (recommended defaults, and the review's view)

1. ~~Should other devices follow what was done on one?~~ **Answered 2026-12-31: yes**, with the guard (a later set
   only, never on undo or first load).
2. Two `+1 MIN` taps on two devices at about the same time: add two minutes? **Default: yes**, every tap counts.
   Review: yes; no cap on the total is fine.
3. Stopping the alarm on one device stops it everywhere? **Default: no**: it stops by itself after 5–30 s; a shared
   stop needs a record per tap. Review: agreed; the one place devices still act alone.
4. ~~Merge two sessions of one routine?~~ Now settled live by L1 (one group, the earliest canonical). What remains is
   question 8.
5. With the board off, should the server send the rest alarm on Home Assistant? **Default: not in this plan.** Now that
   the server knows the rest end it is a small step (and would end the board-off gap), but the board must keep sending
   while the server is away (Y12), so the handover needs its own rule. Review (before S): no for now; revisit.
6. Say so when a countdown snaps to the server's state? **Default: no notice.** Review: agreed.
7. Number sets by their order when shown (walk F09)? **Default: yes, in a separate fix**, by L2's order. Review: agreed.
8. **New:** two sessions of one routine started at once stay two sessions in the history (stats, session list) even
   though every device shows one live. Should the server fold the later one into the earlier once it has ended (each
   set re-homed as a set correction, the old ones hidden, nothing deleted)? **Default: yes, as a follow-up plan**; not
   in this one.

## Decisions

- **SL1** The server decides the live session state from the records (S); `live_session` is the one decider.
- **SL2** `+1 MIN` is an insert-only `rest_change`; nothing writes `session.rest`; it is read as `legacy`.
- **SL3** Deploy order: server and web, then the board.
- **SL4** Board clock: the lowest round trip of the last 5 server samples; step at ≥ 50 ms off when that round trip is
  ≤ 300 ms.
- **SL5** Both redraw 15 ms after the turn of the second.
- **SL6** Board push 200 ms after its own write; it shows a `live` message at once and redraws when a pull ends.
- **SL7** Devices show the server's state when caught up, their own otherwise; the switch is silent.
- **SL8** One fixture, `protocol/fixtures/live-state.json`, run by the server, the board and the web.
- **SL9** Twins (L1): sessions of one routine whose spans overlap are one live session; the earliest is canonical.
- **SL10** Other devices follow a later set logged elsewhere (selection) and the stored variant.

## Testing

- The fixture on all three sides; server content, logged-record and `live_session` tests; stream tests for the opt-in,
  the message at open and on change, and the push reply's `change_no` (`cargo test`).
- Board host tests: `+1 MIN` writes one `rest_change`; the shown state switches provisional → server and back on a
  drop; the session screen redraws on a `live` message; variant and selection follow; clock filter; tick waits.
- Web vitest: one `rest_change` and no session write; the shown state rules; selection follows a later set, not an
  undo or a first load.
- After the build, the owner's walk: board and iPad side by side; log on the board (iPad follows), `+1 MIN` on both at
  once, start the same routine on both at once, cut the board's network, log and tap, reconnect.
