# Shared live state: one rest timer on the board and every web session

Draft, 2026-12-30, for an independent review before anything is built. Plan:
`docs/superpowers/plans/2026-12-30-shared-live-state.md`.

## Why

Owner, 2026-12-30 (OWNER-NOTES): "try to not make the web and the board compete with each other in terms of the state
so that they're synced. For example, if I log a workout set, then the timer might start. So, ideally, the timer would
be the same on both devices If possible." And: "perhaps the server should be the source of truth for it if they end up
competing considering that I might have other web sessions open and if it's gonna sync, it would be quicker to sync to
the server as a single source."

Bounds that hold: REQUIREMENTS Y12 (the board stays fully usable with the server down; nothing on it waits for the
server), P1/Y3 (never lose a logged set), Y13/Y14 (server time; the rest is synced as its end time and counted against
server time), the slice rules (one owner writes each table, through one entry point; GLOSSARY "Slice owner").

Scope: the rest timer first (start, `+1 MIN`, end, alarm), then the rest of the running session's state (variant,
selected exercise). Out: the dashboard, stats, editors (already record-based and decided by R9).

## What can differ today

Read in `firmware/components/{app,session,history,sync,local_time}`, `server/web/src/model/session.ts`,
`server/web/src/app/pages/session/*` (branch `fix-session-offline`, the newest web), `server/src/slices/records`, and
`docs/walks/2026-12-30-web-board-walk.md`.

Today every piece of session state is either derived from synced records (`set`, `session`) or kept on one screen.
After a full sync, derived state agrees. The disagreements are in the window before that, in concurrent writes, and in
what each screen keeps for itself.

| # | State | How it is decided today | Where they disagree |
| --- | --- | --- | --- |
| 1 | Rest end (start, `+1 MIN`) | Derived on each side by the same rule: the session's last counted set's `logged_at_ms` + its rest, or the session record's `rest.ends_at_ms` while `rest.set_id` is that set (board `session::get_rest_end_ms`, web `restEndMs`). `+1 MIN` writes the whole `rest` as an absolute end (current end + 60 s). | (a) `+1 MIN` on two devices within the sync window: both write "E + 60 s", R9 keeps one: a minute is lost. (b) The same with the board offline: the later write wins on reconnect, the other minute is lost. (c) The board's `+1 MIN` rewrites its whole copy of the session record (`TrainingStore::rewrite_session`), so a variant change on the web it has not pulled yet is undone. (d) The rest of a hidden exercise: the web's `restOf` skips hidden rows and falls to the exercise's own rest, the board's `get_rest_s` takes the routine entry's. |
| 2 | The second the readout shows | Board: the system clock, set from server replies only when it is ≥ 1 s off (`kMinOffsetMs`, `clock_service.cpp`); the session screen ticks every 1000 ms from when it opened (`kRestTickMs`), not at the turn of the second. Web: `serverNow()` (median of 5 round-trip-corrected offsets) and a redraw at each turn of the second (`useSecondTick`). | The board can be up to ~1 s off the server and draw up to ~1 s late: the two readouts can differ by up to 2 s. |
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

So the server is already the source of truth in the sense that matters: what it stores is what R9 picked, and every
device converges on it after a pull. What breaks the owner's "the same timer" is: `+1 MIN` as an absolute value under
last-write-wins (#1a–c), the board's clock and tick (#2), and the delays (#3).

## Approaches

### A. `+1 MIN` as its own record, everything else derived (chosen)

Each `+1 MIN` becomes a new insert-only record, kind `rest_change`, naming its set and the time it adds. The rest end
is derived from records every device already syncs: the set's time + its rest + the sum of its rest changes. Inserts
never conflict, so concurrent and offline taps all count, and merging after an offline spell is the union the journal
and the server already do. The server's records owner stores them like any record; the changes channel tells every
client within the existing ~200 ms gap. The clock and latency fixes (#2, #3) go with it.

- For: no new channel, endpoint or table; Y12 holds by construction (the board derives from its own journal); merge is
  a union; fits the records owner unchanged in shape (one more content rule).
- Against: one more record kind on three sides; older clients need the session's `rest` kept for a while (below).

### B. Live state held by the server

A new slice (`live`) with a table of the running session's live state (rest end, selected exercise, variant); clients
send commands (`POST /api/v1/live/rest-minute`) and the stream carries a new `live` message with the whole state.

- For: literally one source of truth online; also carries state that has no record today (selection, alarm stop).
- Against: the board offline still needs its own copy (Y12), so there are two sources and a replay-and-merge rule for
  commands queued offline; a new endpoint, table, stream message and outbox on both clients; duplicates rules the
  records already carry. Rejected.

### C. Keep `session.rest` last-write-wins; fix only clock and latency

Lower the board's push delay, align its clock and tick, redraw on pulls.

- For: smallest change.
- Against: a `+1 MIN` is still lost when two devices tap within the window or one is offline (#1a, #1b), and the
  board's `+1 MIN` still rewrites the session record and can undo a web variant change (#1c). Rejected, but its fixes
  are part of A.

## The design (A)

### The rest change record

Kind `rest_change` (new GLOSSARY term "Rest change": one `+1 MIN`, kept as its own record so every tap counts):

```json
{"kind":"rest_change","data":{"session_id":"<32 hex>","set_id":"<32 hex>","add_ms":60000}}
```

- Written by `+1 MIN` on the board (journal, set reserve, pushed like a set) and on the web (web outbox, a pending write
  with base 0). Never changed afterwards; `hidden` is the only thing a later version may change (nothing hides one
  today).
- Records owner (server): a web or MCP write of a new `rest_change` needs `session_id` and `set_id` as 32 lowercase hex
  and `add_ms` a whole number 1000–600000, else 422 `invalid_record` `bad_value` (field named); a stored one whose
  `data` would change is 422 `invalid_record` `logged_record`, as a set is. Board pushes keep skipping content checks (OWNER-NOTES
  2026-12-30). A retried write with the same id and data is a repeated write (no new change number).
- Stats, MCP views and backups need nothing: the stats read only the kinds they know.

### The rest end rule (replaces GLOSSARY "Rest end")

For the running session `S`, its last counted set `L` (by `logged_at_ms`, then id: the higher id is later), and `L`'s
rest `R` seconds (`get_rest_s` / `restOf`, aligned as in #1d: the routine entry's rest also for a hidden exercise):

```
base    = L.logged_at_ms + R * 1000
added   = sum of add_ms over rest_change records c, not hidden, with c.set_id == L.id and c.session_id == S.id
legacy  = S.rest.ends_at_ms when S.rest.set_id == L.id, else none
end     = max(base + added, legacy)        (base + added when there is no legacy)
```

`max` is safe because nothing shortens a rest: `+1 MIN` only adds, a new set starts a new rest. A future "skip" would
need its own rule (not proposed: S5a).

`protocol/fixtures/rest-end.json` holds the cases (no change; one change; two concurrent changes; a change for an
older set; a hidden change; legacy above and below the sum; the same-ms tie); the board's and the web's tests both run
it, as with `conflicts.json`.

### What `+1 MIN` writes

- Board: one `rest_change` record (`TrainingStore::add_rest_change`), nothing on the session record. `RestMinute`'s
  "one kept minute during another write" stays.
- Web: one enqueue of two pending writes: the `rest_change`, and the session's `rest` = `{set_id: L.id, ends_at_ms:
  end + 60000}` (end by the rule above, before the tap) so an older board still sees the web's minute.
- Logging a set writes nothing for the rest (unchanged).

### Versions: older board, older web tab

No version number changes: the kind is additive, and every side already keeps kinds it doesn't know (server: stored,
R8; board: `RecordKind::other`, ignored; web: `parseRecord` returns null).

| Pair | What happens |
| --- | --- |
| New server + web, older board | The board ignores `rest_change` and reads `session.rest`, which the web still writes: it sees web minutes as today. Its own `+1 MIN` writes `session.rest`; new readers take it through `max`. Two concurrent taps (old board + web) can still lose one, as today. |
| New board, web tab opened before the update | The old tab reads only `session.rest`, so it misses the board's minutes until it is reloaded. Accepted: a reload fixes it; the web is served by the server and moves with it. |
| New everything | Every tap counts on every device. |

The web's `session.rest` write can go once no older board is in use (a later cleanup; it costs one more key in a
session write meanwhile).

### Clocks

- Web: unchanged. `serverNow()` = browser clock + the median of the last 5 offsets, each corrected by half its round
  trip (`serverClock.ts`); kept in the replica cache for an offline start.
- Board: the system clock stays the one clock (record times and the countdown must agree). For the workout server's
  time (`ClockService::apply_workout_server_time`), the clock is set when it is ≥ 250 ms off (was 1000 ms), and only
  from a reply whose round trip was ≤ 1000 ms (a slow reply's estimate is loose); other sources keep 1000 ms. The
  server's time already outranks SNTP and the Date header.
- Both draw at the turn of the second: the board's session screen waits `((end − now) mod 1000) || 1000` ms between
  ticks, as the web's `useSecondTick` does.
- Result: the two readouts show the same second except within the clock error (tens of ms on the LAN) around each
  turn.

### Latency: within ~1 s over the existing changes stream

| Path | Today | After |
| --- | --- | --- |
| Web → server | at once | at once |
| Server → other clients | stream message at once, ≤ 1 per 200 ms | same |
| Web pull + redraw | at once | same |
| Board push after its own write | 1000 ms (`kOwnWritePushMs`) | 200 ms (a set and its undo may now go in two pushes: harmless) |
| Board pull + redraw of the open session screen | pull at once; redraw at the next 1 s tick, or never without a rest | pull at once; the session screen redraws with the other tabs once the pull has ended (`apply_training_change` → `SessionController::refresh`) |

Budget on the LAN: web → web ≈ 0.1–0.3 s; web → board ≈ 0.3–0.6 s (pull of one page, then the redraw's 250 ms pull
check); board → web ≈ 0.3–0.5 s. With the stream down: the web's 15 s refresh on the session page, the board's
scheduled cycle (unchanged).

### Offline board: how its state merges when it is back

Nothing on the board waits for the server (Y12): it logs, undoes, adds minutes and counts the rest from its own
journal and clock. When it is back, its outbox goes up and it pulls. The server stores by R9 and every client derives:

| What | Who wins | What is shown |
| --- | --- | --- |
| Sets | All kept (P1). | The running session and its rest follow the newest counted set by `logged_at_ms` across all devices. If the board's offline set is the newest, every web page's rest jumps to it (maybe already over); if not, the board's countdown jumps to the web's newer set. No dialog: the readout moves at the next redraw. |
| `+1 MIN` | All count (union of rest changes). | A minute on a rest that a newer set has since ended counts for nothing, and stays stored. |
| Variant | The later change time (R9); the board's times are server time as of its last sync. | The board's open screen switches to the stored variant (below). |
| Two sessions of one routine started apart | Both kept. | As today (#6); owner question 4. |

### The rest of the running session's state (after the rest timer)

- **Variant follows the record (#11, #1c).** The board's open session screen takes the running session's stored
  `variant` at each refresh, unless its own variant write is in flight. With `+1 MIN` no longer writing the session
  record, the board writes it only for a variant change, where R9 is the intended rule.
- **Selection follows a set logged elsewhere (#9; owner question 1).** When the running session's last counted set
  changes to one this screen did not log (board: a pulled set, `seq == 0`; web: an id this page did not enqueue), the
  screen selects what comes next after it: the same exercise while it has planned sets left, else the first row with
  sets left (the board's `find_running_rest` "next" rule). Typed form values stay. A tap still picks freely.
- **Same-ms order (#14)** is pinned by the fixture: `logged_at_ms`, then id.

Left as they are: typed drafts (#10), undo (#12), other-variant rows (#13).

### Slices and owners

- Server: `records` stays the only writer of `records` (the table); `rest_change` gets its content rule in
  `records/model.rs` (`check_content`) and the logged-record rule in `records/store.rs` (`logged_record_kept`). No new
  slice, table, endpoint or stream message. `training` (MCP) is untouched.
- Board: `history::TrainingStore` stays the only writer of the journal's training records; `rest_change` is decoded
  into `TrainingState::rest_changes`. `session` holds the rule (`session::get_rest_end_ms`), `app` uses it.
- Web: the outbox stays the only writer; `records.ts` parses the kind, `replica.ts` carries `restChanges` in the
  snapshot, `session.ts` holds the rule.

### Copy and screens

No new words on a screen: `+1 MIN`, the readout and the alarm stay as they are.

## Open owner questions (recommended defaults)

1. Should a set logged on one device move the other device's selected exercise to what comes next? **Default: yes**
   (the two show the same next set; a tap still picks freely).
2. Two `+1 MIN` taps on two devices at about the same time: add two minutes? **Default: yes**, every tap counts.
3. Should stopping the alarm on one device stop it on every device (every open web page rings)? **Default: no**: it
   stops by itself after Alarm stops after (5, 10, 30 s); sharing a stop needs a new record per tap.
4. Two sessions of one routine started at the same time on two devices (or one offline): merge them? **Default: no
   for now**: rare, nothing is lost; merging touches every view on three sides.
5. With the board off, should the server send the rest alarm on Home Assistant for a rest started on the web?
   **Default: no for now**: the board is at home with the speaker; it would be a third copy of the rule, in Rust.
6. When an offline board catches up and a countdown jumps, say so? **Default: no notice**: the readout moves.
7. Duplicate set numbers from concurrent logs (walk F09): number sets by their order when shown? **Default: yes, in a
   separate fix** (the stored `set_no` stays).

## Decisions

- **SL1** `+1 MIN` is an insert-only `rest_change` record; the rest end is derived (A). — B, C above.
- **SL2** The rest end is `max(base + added, legacy)` until older boards are gone.
- **SL3** The web keeps writing `session.rest` for older boards; the new board stops writing it.
- **SL4** Board clock: set from the server at ≥ 250 ms off, from replies with a round trip ≤ 1000 ms; one clock.
- **SL5** Both draw at the turn of the second.
- **SL6** Board push 200 ms after its own write; the open session screen redraws on a pulled change.
- **SL7** The board's open session screen follows the stored variant; selection follows a set logged elsewhere
  (owner question 1).
- **SL8** One shared fixture, `protocol/fixtures/rest-end.json`, run by the board's and the web's tests.

## Testing

- Fixture cases on the board (host test) and the web (vitest); server content and logged-record tests (`cargo test`).
- Board host tests: `+1 MIN` writes one `rest_change` and no session version; a pulled `rest_change` moves the
  `RestAlarmWatch` end; the session screen redraws on `refresh`; variant follows a pulled record; tick waits.
- Web: `addRestMinute` enqueues both writes; a pulled `rest_change` moves the readout; selection follows a set not
  enqueued here.
- A manual two-device check after the build (owner's walk): log on the board, `+1 MIN` on the phone and the board at
  once, cut the board's network and tap, reconnect.
