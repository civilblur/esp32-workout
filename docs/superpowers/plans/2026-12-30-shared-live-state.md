# Shared live state Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

> **Base:** start the whole branch from `main` **after `fix-session-offline` has merged** (it changes the web session
> code and also `session_controller.cpp/.h` and `app_controller.cpp`, which board Tasks 3, 5, 6 and 9 edit). Then
> check the spec's line references for `restOf` and `restEndMs` against the merged code before Task 7.

**Goal:** The board and every open web session show the same rest countdown, within ~1 s of any change, with the board
fully usable offline.

**Architecture:** Each `+1 MIN` becomes an insert-only `rest_change` record; the rest end is derived from synced
records by one rule shared through a protocol fixture. The board's clock, tick and push delay are tightened and its open
session screen redraws on pulled changes and follows the stored variant. Last, and droppable if the owner says no to
question 1: the selected exercise follows a later set logged on another device.

**Tech Stack:** Rust (server, `records` slice), C++20 host tests with doctest (board), TypeScript / React / vitest
(web).

**Spec:** `docs/superpowers/specs/2026-12-30-shared-live-state-design.md`

## Global Constraints

- Never lose a logged set; nothing deletes journal or outbox records the server hasn't confirmed (P1, Y3).
- Y12: nothing on the board waits for the server; the board derives everything from its own journal and clock.
- One owner writes each table: server `records` (`server/src/slices/records`), board `history::TrainingStore`, web
  outbox (`server/web/src/model/outbox.ts`).
- New terms go into `docs/GLOSSARY.md` first (Task 1). No new words on any screen.
- Board pushes keep skipping content checks (OWNER-NOTES 2026-12-30).
- `rest_change` data: `session_id`, `set_id` (32 lowercase hex), `add_ms` (whole number 1000–600000); `+1 MIN` adds
  `60000`. Nobody writes `session.rest` any more (board and web); it is still read as `legacy`.
- Rest end: `end = max(L.logged_at_ms + R*1000 + Σ add_ms, legacy)`, the sum over the newest version of each
  `rest_change` id, not hidden, with `set_id == L.id` (`session_id` not matched); `legacy` = `S.rest.ends_at_ms` only
  when `S.rest.set_id == L.id`. A rest shows while `end > L.logged_at_ms`.
- Last set order: `logged_at_ms`, then id (higher id later).
- Board clock from the workout server: the lowest-round-trip of the last 5 samples; step when its round trip ≤ 300 ms
  and the clock is ≥ 50 ms off. SNTP and the Date header keep 1000 ms.
- Board push after an own write: 200 ms. Both screens redraw 15 ms after the turn of the second.
- Deploy order (README and spec): server and web first, then flash the board.
- Fast checks only (common rules): `cargo test <filter>`, the host test binary with a `-tc` filter, single vitest files,
  single e2e specs, `npm run check`. No full suites, docker or device builds.

Host test setup, once per worktree (then each task builds the one binary and filters):

```bash
firmware/tools/fetch_deps.sh doctest cjson
cmake -S firmware/tests/host -B firmware/build/host -DCMAKE_BUILD_TYPE=Debug \
  -DFETCHCONTENT_BASE_DIR="$PWD/firmware/build/fetchcontent" -DPINNED_DEPS_DIR="$PWD/firmware/build/deps"
```

Board check: `cmake --build firmware/build/host --target host_tests -j && firmware/build/host/host_tests -tc='<filter>'`,
plus `python3 firmware/tools/check_purity.py` when includes change. Every task leaves the host build green.

## Review Focus

1. A `rest_change` that is hidden, held in two versions, or names an older set must count correctly, and one whose
   `session_id` differs must still count: fixture cases in Task 1, run by Tasks 3 and 7.
2. A legacy `session.rest` above the sum must win, equal or below must not change it: fixture cases (Task 1).
3. `+1 MIN` tapped while a board write is in flight writes exactly one `rest_change` once the write ends, and none if
   another set was logged first: test in Task 4.
4. A pulled variant while the board's own variant write is in flight must not flip the screen back: test in Task 6.
5. Only slow server replies (round trip > 300 ms) must never step the board's clock: test in Task 5.

---

### Task 1: Glossary, protocol and the shared fixture

**Files:**
- Modify: `docs/GLOSSARY.md` (Data and sync: new row "Rest change"; replace row "Rest end")
- Modify: `protocol/README.md` ("Kinds and data fields": row `rest_change`, noting the release; the `session` row's
  `rest`: "read only, written by boards from before `rest_change`"; "Web writes": the `rest_change` content and
  logged-record rules; a short "Deploy order" line: server and web first, then flash the board; a board from before
  this release does not see web minutes)
- Create: `protocol/fixtures/rest-end.json`

**Interfaces:**
- Produces: the fixture, read by Tasks 3, 5, 7 and 8 (`next_cases` are added by Task 9):

```json
{
  "end_cases": [
    {"name": "…", "rest_s": 90,
     "sets": [{"id": "…", "logged_at_ms": 0, "hidden": false}],
     "legacy": null,
     "changes": [{"id": "…", "changed_at_ms": 0, "session_id": "…", "set_id": "…", "add_ms": 60000, "hidden": false}],
     "end_ms": 0}
  ],
  "order_cases": [{"name": "…", "sets": [{"id": "…", "logged_at_ms": 0}], "last_id": "…"}],
  "readout_cases": [{"name": "…", "end_ms": 0, "total_s": 90, "now_ms": 0,
                     "shown": true, "over": false, "seconds": 0, "permille": 0}]
}
```

  All sets of an end case are of one session and one exercise; `L` is the last visible set by the order rule; `legacy`
  is `null` or `{"set_id", "ends_at_ms"}`; `changes` with the same `id` are versions (the higher `changed_at_ms` wins).

- [ ] **Step 1: Write the glossary rows.** "Rest change": one `+1 MIN`, kept as its own record (`rest_change`:
  `session_id`, `set_id`, `add_ms`) so every tap on every device counts; never changed after it is written; `set_id`
  decides which rest it moves. "Rest end": the rule of Global Constraints, in words; the session record's `rest` is
  still read (boards from before rest changes wrote it).
- [ ] **Step 2: Write the protocol rows** with the field rules of Global Constraints: a **new** one with a bad or
  missing field is 422 `invalid_record` `bad_value` (field named); on a stored one only changed keys are checked; a
  stored one whose `data` would change is 422 `invalid_record` `logged_record`.
- [ ] **Step 3: Write the fixture.** `end_cases` (one set at 1797872520000, `rest_s` 90, unless said; ends given from the set's time): none (+90000);
  one change (+150000); two changes from two writers (+210000); a change for an older set (ignored); a change whose
  `session_id` differs (counts); a hidden change (ignored); one id in two versions, 60000 then hidden (ignored) and
  hidden then 60000 (counts once); legacy above the sum (legacy); legacy equal to the sum; legacy below the sum (sum);
  legacy naming an older set (ignored); `rest_s` 0 plus one change (+60000, so it shows); the last set hidden (L is the
  previous set, with its own change). `order_cases`: two sets at the same `logged_at_ms` (higher id last); different
  times (the later last, whatever the ids). `readout_cases` (`total_s` 90): 61 000 ms left → 61 s; 60 001 → 61; 1 → 1;
  0 → over 0; 999 over → over 0; 1 000 over → over 1; 599 999 over → over 599, shown; 600 000 over → not shown; each with
  its permille (`(total − left) * 1000 / total`, 1000 when over).
- [ ] **Step 4: Check**

Run: `python3 -m json.tool protocol/fixtures/rest-end.json > /dev/null && echo ok`
Expected: `ok`

- [ ] **Step 5: Commit** `docs(protocol): rest_change records, the rest end rule and a shared fixture`

### Task 2: Server: the records owner's rules for `rest_change`

**Files:**
- Modify: `server/src/slices/records/model.rs` (`check_content`: a `"rest_change"` arm)
- Modify: `server/src/slices/records/store.rs` (`logged_record_kept`: `"rest_change"` like `"set"`)
- Test: the `#[cfg(test)]` modules of `model.rs` and `mod.rs`

**Interfaces:**
- Produces: web and MCP writes of `rest_change` checked; pushes unchanged.

- [ ] **Step 1: Write the failing tests**
  - `rest_change_limits` (model.rs, `stored` None): a full valid record passes; `add_ms` 999, 600001, 1.5, `"60000"`
    and absent → `("bad_value", "add_ms")`; `set_id` not 32 lowercase hex or absent → `("bad_value", "set_id")`; the
    same for `session_id`.
  - `a_stored_rest_change_checks_only_changed_keys` (model.rs): stored `{"add_ms": 5, …}` (as a board may push), the
    same data again → `Ok`; stored without `session_id`, same data → `Ok` (absent → `bad_value` only for a new one).
  - `a_stored_rest_change_keeps_its_data` (mod.rs tests, beside the `LoggedRecord` test at line ~402): store one, write
    it again with `add_ms` 120000 → `Err(WriteError::LoggedRecord { index: 0 })`; with only `hidden` true → stored,
    also for one pushed with `add_ms` 5.
  - `a_pushed_rest_change_is_never_checked`: a push with `add_ms` 5 is stored.
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test records::`
- [ ] **Step 3: Implement** `check_rest_change(m: &Map, changed: &dyn Fn(&str) -> bool, is_new: bool) -> Result<(),
  ContentFault>`, called for `"rest_change"` with `is_new = stored.is_none()`: a key is checked when `changed(key)`;
  an absent key is `bad_value` only when `is_new`. Add `"rest_change"` to the `"set"` arm of `logged_record_kept`.
- [ ] **Step 4: Run, expect PASS:** `cd server && cargo test records::`
- [ ] **Step 5: Commit** `feat(server): the records owner checks rest_change writes and keeps them unchanged`

### Task 3: Board model: the `rest_change` record and the rest end rule

**Files:**
- Modify: `firmware/components/journal/include/journal/model/record.h` (`RecordKind::rest_change`, before `other`),
  `firmware/components/journal/src/model/record.cpp` (its name `rest_change`)
- Modify: `firmware/components/session/include/session/model/session.h` (`struct RestChange`),
  `session/include/session/model/session_record.h` + `src/model/session_record.cpp` (decode, encode)
- Modify: `firmware/components/session/include/session/model/rest_timer.h` + `src/model/rest_timer.cpp`
- Modify: `firmware/components/history/include/history/model/training_state.h` (`rest_changes`),
  `history/src/service/training_store.cpp` (`apply_data` case; `is_logged_before` ties by id)
- Modify: the callers of `get_rest_end_ms`: `firmware/components/app/src/model/running_rest.cpp`,
  `app/src/ui/session_controller.cpp`
- Test: `firmware/tests/host/app/rest_alarm_watch_test.cpp` (or a new `firmware/tests/host/app/running_rest_test.cpp`),
  `firmware/tests/host/session/rest_timer_test.cpp`, `session_record_test.cpp`,
  `firmware/tests/host/history/training_store_test.cpp`

**Interfaces:**
- Produces:

```cpp
namespace session {
struct RestChange {
  journal::RecordId id, session_id, set_id;
  int32_t add_ms = 0;
  bool is_hidden = false;
  bool operator==(const RestChange&) const = default;
};
shared::Result<RestChange> decode_rest_change(const journal::Record& record);
std::string encode_rest_change_data(const RestChange& change);
// `changes`: the rest changes naming `last` (TrainingState::find_rest_changes(last.id)); hidden ones are skipped.
int64_t get_rest_end_ms(const std::optional<RestEnd>& legacy, std::span<const RestChange> changes,
                        const LoggedSet& last, int32_t rest_s);
RestEnd add_rest_step(...);  // kept compiling with the new get_rest_end_ms until Task 4 removes it
}
// history::TrainingState:
//   std::map<journal::RecordId, std::vector<session::RestChange>> rest_changes;  // by set_id; newest version of each
//   std::span<const session::RestChange> find_rest_changes(const journal::RecordId& set_id) const;  // empty if none
```

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("running rest: the protocol fixture's end cases")`: for each `end_cases` entry of
    `read_protocol_file(PROTOCOL_DIR "/fixtures/rest-end.json")` (as `record_line_test.cpp` reads `conflicts.json`),
    build a `TrainingState` through the store (one exercise with `rest_s`, one session with `legacy`, the sets, the
    changes as pulled records in fixture order) and check `find_running_rest(state, now)->ends_at_ms == end_ms`, with
    `now` the last set's time + 1 ms.
  - `TEST_CASE("rest timer: the protocol fixture's readout cases")`: `session::get_rest(end_ms, total_s, now_ms)`
    gives `shown`, `over`, `seconds`, `permille`.
  - `TEST_CASE("training store: sets in the same millisecond order by id")`: every `order_cases` entry, pulled sets
    (seq 0) included; the last of `state.sets` is `last_id`.
  - `TEST_CASE("session record: a rest change round-trips")`, and one without `add_ms` is not decoded.
  - `TEST_CASE("training store: a newer hidden version of a rest change replaces it in its set's list")`.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='running rest*,rest timer*,*rest change*,*same millisecond*'`
- [ ] **Step 3: Implement** the interfaces; `is_logged_before` compares `(logged_at_ms, id)`; update the
  `TrainingState::sets` comment; `find_running_rest` and `SessionController::get_rest_end_ms` pass
  `state.find_rest_changes(last.id)`.
- [ ] **Step 4: Run, expect PASS** with the same filter, then `-tc='*rest*,session*'`, and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): rest_change records and the shared rest end rule`

### Task 4: Board: `+1 MIN` writes a rest change

**Files:**
- Modify: `firmware/components/history/include/history/service/training_store.h` + `src/service/training_store.cpp`
  (`add_rest_change`; `set_session_rest` removed)
- Modify: `firmware/components/session/include/session/model/rest_timer.h` + `src/model/rest_timer.cpp`
  (`add_rest_step` removed)
- Modify: `firmware/components/app/src/service/rest_minute.cpp`, `app/include/app/service/rest_minute.h`
- Modify: `docs/features/session.md` (the +1 MIN paragraph)
- Test: `firmware/tests/host/history/training_store_test.cpp`, `firmware/tests/host/app/session_controller_test.cpp`
  (its `add_rest_step` use at line ~52 goes), `firmware/tests/host/app/rest_alarm_watch_test.cpp`,
  `firmware/tests/host/session/rest_timer_test.cpp`

**Interfaces:**
- Consumes: Task 3's `RestChange`, `encode_rest_change_data`, `get_rest_end_ms`, `find_rest_changes`.
- Produces: `void TrainingStore::add_rest_change(const journal::RecordId& session_id, const journal::RecordId& set_id,
  int32_t add_ms, journal::RecordTime now, Done on_done);` — one own record of kind `rest_change`, a new id, written
  with `journal::AppendKind::set` (the set's reserve, as `+1 MIN` is today).

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("session: +1 MIN writes one rest change and no session version")`: after the tap the journal gained one
    `rest_change` (`add_ms` 60000, `set_id` the last set) and the session record's version is unchanged; the readout
    shows 60 s more.
  - `TEST_CASE("session: +1 MIN during a write is written once when it ends, and dropped after another set")` (Review
    Focus 3): two taps during one write → one record; a tap during a write, then a set logged → none.
  - `TEST_CASE("rest alarm watch: a pulled rest change moves the end")`: store a pulled `rest_change` for the last set;
    `refresh()`; the alert wake comes 60 s later than before.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='session:*,rest alarm watch*,training store*'`
- [ ] **Step 3: Implement** `add_rest_change`; `RestMinute::write` calls it with `session::kRestStepS * 1000`;
  remove `add_rest_step` and `set_session_rest` and their tests.
- [ ] **Step 4: Run, expect PASS** with the same filter, then `-tc='*rest*'`.
- [ ] **Step 5: Commit** `feat(firmware): +1 MIN writes a rest_change, so every tap on every device counts`

### Task 5: Board: clock filter, push delay and the second's turn

**Files:**
- Modify: `firmware/components/local_time/include/local_time/service/clock_service.h` + `src/service/clock_service.cpp`
- Modify: `firmware/components/sync/include/sync/model/sync_rules.h` (`kOwnWritePushMs` 1'000 → 200; comment: a set and
  its undo may go in two pushes)
- Modify: `firmware/components/session/include/session/model/rest_timer.h` + `src/model/rest_timer.cpp`
  (`get_rest_tick_ms`), `firmware/components/app/src/ui/session_controller.cpp` (`post_tick`)
- Modify: `docs/features/sync.md` (push delay, clock filter), `docs/GLOSSARY.md` row "Sync cycle" ("200 ms after the
  device writes its own records")
- Test: `firmware/tests/host/local_time/clock_service_test.cpp`, the `firmware/tests/host/sync/` case that expects the
  push 1000 ms after an own write, `firmware/tests/host/session/rest_timer_test.cpp`

**Interfaces:**
- Produces: `uint32_t session::get_rest_tick_ms(int64_t ends_at_ms, int64_t now_ms);` →
  `(((end − now) mod 1000 + 1000) mod 1000 || 1000) + kRestTickBiasMs`, `kRestTickBiasMs = 15`. In
  `clock_service.cpp`: `kServerSamplesKept = 5`, `kMaxServerRoundTripMs = 300`, `kMinServerOffsetMs = 50`; a ring of
  samples `{int64_t estimate_ms; int64_t round_trip_ms; int64_t uptime_ms;}` in `ClockService`.

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("clock: the server's best sample sets a clock 120 ms off")`: samples with round trips 200, 40, 150 ms;
    the 40 ms one says 120 ms ahead → the clock is set to it (carried forward by uptime).
  - `TEST_CASE("clock: a clock 40 ms off the best sample is left alone")`.
  - `TEST_CASE("clock: only slow server samples set nothing")` (Review Focus 5): five samples at 500 ms round trip, 2 s
    off → unchanged.
  - `TEST_CASE("clock: the best of the last five, not of all")`: a 10 ms sample followed by five 100 ms ones → the
    10 ms one is no longer used.
  - `TEST_CASE("clock: SNTP still needs 1000 ms")` (the existing case, kept).
  - `TEST_CASE("rest tick: waits until just after the turn of the second")`: end − now 61 250 → 265; 61 000 → 1015;
    −1 300 (over) → 715.
  - The sync test that expects the push 1000 ms after an own write expects it at 200 ms.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='clock*,rest tick*,sync*'`
- [ ] **Step 3: Implement.** `apply_workout_server_time` keeps the sample (the SNTP bound and server-proof checks stay
  as they are, on the sample's estimate), then picks the lowest-round-trip sample of the ring, carries its estimate to
  now by uptime, and offers it only when that round trip ≤ 300 ms; `offer_time` uses `kMinServerOffsetMs` for
  `ClockSetBy::workout_server`, `kMinOffsetMs` for the rest. A new server database (`require_server_proof(true)`)
  clears the ring. `post_tick` waits `get_rest_tick_ms(get_rest_end_ms(now), now.time.unix_ms)` while the rest shows.
- [ ] **Step 4: Run, expect PASS** with the same filter.
- [ ] **Step 5: Commit** `feat(firmware): board clock within 50 ms of the server, push in 200 ms, tick on the second`

### Task 6: Board: the open session screen follows pulled changes

**Files:**
- Modify: `firmware/components/app/src/ui/session_controller.h` + `.cpp` (`refresh()`, `is_variant_write_pending_`)
- Modify: `firmware/components/app/src/ui/app_controller.cpp` (`apply_training_change`: `session_->refresh()` in place
  of `session_->refresh_media()`; `refresh()` calls it)
- Modify: `docs/features/session.md` (a pulled change shows at once; the variant follows the session's record)
- Test: `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces: `void SessionController::refresh();` — public: takes the running session's stored `variant_index` unless
  `is_variant_write_pending_`, refreshes the media bar, then `update()`. Task 9 adds to it.

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("session: a pulled set shows without a tap, with no rest showing")`: rest over by more than 9:59; store a
    pulled set; `refresh()`; the list shows its set done.
  - `TEST_CASE("session: a pulled variant switches the open screen")`: session on variant index 0; pulled session
    version with variant 2 (index 1); `refresh()`; the list shows variant 2's items.
  - `TEST_CASE("session: a pulled variant during an own variant write keeps the tapped one")` (Review Focus 4).
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='session:*'`
- [ ] **Step 3: Implement**; `set_variant` sets `is_variant_write_pending_` before the write and clears it in the
  callback (success or failure).
- [ ] **Step 4: Run, expect PASS** with `-tc='session:*,app*'`.
- [ ] **Step 5: Commit** `feat(firmware): the session screen redraws on pulled changes and follows the stored variant`

### Task 7: Web model: rest changes and the shared rule

**Files:**
- Modify: `server/web/src/model/records.ts` (`RestChange`, `parseRecord` case `'rest_change'`, `Parsed` union)
- Modify: `server/web/src/model/replica.ts` (`Snapshot.restChanges`, gathered as `sets` are)
- Modify: `server/web/src/model/session.ts` (`restEndMs`, `setsOf` tie by id, `restOf`)
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (the callers)
- Test: `server/web/src/model/session.test.ts`, `server/web/src/model/records.test.ts`

**Interfaces:**
- Produces:

```ts
export interface RestChange extends Base { sessionId: string; setId: string; addMs: number }
// Snapshot: restChanges: RestChange[]   (the newest version of each id, hidden ones too, as sets)
export function restEndMs(session: Session, last: LoggedSet, restS: number, changes: RestChange[]): number;
export function restOf(s: Snapshot, routine: Routine | null, variantIndex: number, exerciseId: string): number;
```

- `restOf` follows the board's `get_rest_s`: the routine's items at `variantIndex` (hidden exercises included), then
  any variant's item, then the exercise's own, else 0.

- [ ] **Step 1: Write the failing tests**
  - `rest end: the protocol fixture's end cases` (session.test.ts): each `end_cases` entry, read from
    `resolve(process.cwd(), '../../protocol/fixtures/rest-end.json')`, built into a snapshot (one exercise, one
    session, the sets, the changes reduced to the newest version of each id) gives `end_ms` through
    `lastCountedSetOf` and `restEndMs`.
  - `rest view: the protocol fixture's readout cases` (`restView(end_ms, total_s * 1000, now_ms)`).
  - `last counted set: the protocol fixture's order cases`.
  - `restOf: a hidden exercise keeps its routine entry's rest` (main item `restS` 120, exercise's own 90 → 120).
  - `parseRecord: a rest_change`, and one without `add_ms` is null.
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/session.test.ts src/model/records.test.ts`
- [ ] **Step 3: Implement** the interfaces; `useSessionModel` passes `snapshot.restChanges` and `variantIndex`.
- [ ] **Step 4: Run, expect PASS** with the same command, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): rest_change records and the shared rest end rule`

### Task 8: Web: `+1 MIN` writes a rest change; redraw after the turn

**Files:**
- Modify: `server/web/src/model/localStore.ts` (pending write `kind`: `'set' | 'session' | 'rest_change'`),
  `server/web/src/model/session.ts` (`NewRecord.kind` likewise)
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (`addRestMinute`)
- Modify: `server/web/src/app/pages/session/RestBlock.tsx` (`useSecondTick`: `(untilTurn || 1000) + 15`)
- Modify: `docs/features/web-session.md` ("Rest, alarm, screen"; drop the stale "Known limits" line about plan 6d-6;
  add the deploy-order limit for a tab opened before the update)
- Test: `server/web/src/app/pages/session/SessionPage.test.tsx`, `server/web/src/app/pages/session/RestBlock.test.tsx`

**Interfaces:**
- Consumes: Task 7's `restEndMs`, `RestChange`.
- Produces: `addRestMinute()` enqueues one write: `{id: newId(), kind: 'rest_change', patch: {session_id:
  session.sessionId, set_id: rest.setId, add_ms: 60000}}`. No session write.

- [ ] **Step 1: Write the failing tests**
  - `+1 MIN enqueues one rest change and no session write`.
  - `+1 MIN offline shows at once`: no server reply; the readout is 60 s longer (the pending write is in the
    snapshot).
  - `a pulled rest change from the board moves the readout`: add a pulled `rest_change` to the replica; the readout
    gains 60 s at the next redraw.
  - `RestBlock redraws 15 ms after the turn of the second` (fake timers: 61 000 ms left → next draw at +1015 ms).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/app/pages/session/SessionPage.test.tsx src/app/pages/session/RestBlock.test.tsx`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check` and `npx playwright test -c e2e/playwright.config.ts e2e/session.spec.ts`.
- [ ] **Step 5: Commit** `feat(web): +1 MIN writes a rest_change; the countdown redraws just after the turn`

---

Tasks 9 and 10 build owner question 1 (default yes, pending the owner's answer). They come last so a no drops them
without touching Tasks 1–8.

### Task 9: Board: selection follows a later set logged elsewhere

**Files:**
- Modify: `protocol/fixtures/rest-end.json` (`next_cases`)
- Modify: `firmware/components/session/include/session/model/session_rules.h` + `src/model/session_rules.cpp`
  (`find_next_exercise`)
- Modify: `firmware/components/app/src/model/running_rest.cpp` (its "what comes next" uses `find_next_exercise`)
- Modify: `firmware/components/app/src/ui/session_controller.h` + `.cpp` (`last_seen_` in `refresh()`)
- Modify: `docs/features/session.md`
- Test: `firmware/tests/host/session/session_rules_test.cpp`, `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces:

```cpp
namespace session {
struct NextRow { journal::RecordId exercise_id; int32_t done = 0; int32_t sets = 0; bool is_hidden = false; };
// The same exercise while its row is open, else the first open row (open: not hidden, done < sets); none if no row is.
std::optional<journal::RecordId> find_next_exercise(std::span<const NextRow> rows,
                                                    const journal::RecordId& last_exercise_id);
}
```

  `next_cases`: `{"name", "rows": [{"exercise_id","done","sets","hidden"}], "last_exercise_id", "next": id | null}`.
  Task 10 reads them.

- [ ] **Step 1: Write the fixture's `next_cases`:** same exercise with sets left → it; same exercise done → the first
  open row; the first open row hidden → the next open one; the last exercise not in the rows → the first open row; none
  open → `null`.
- [ ] **Step 2: Write the failing tests**
  - `TEST_CASE("session rules: the protocol fixture's next cases")`.
  - `TEST_CASE("session: a later pulled set moves the selection to what comes next")`: the board shows A; a pulled set
    of B (2 of 3) → B selected; a pulled set completing B → the first open row.
  - `TEST_CASE("session: a pulled set on an exercise with rest 0 moves the selection")`.
  - `TEST_CASE("session: an undo here does not move the selection")`: the last set is pulled, an own set follows, undo
    of the own set → the selection stays.
  - `TEST_CASE("session: opening the screen does not move the selection")`: the last set pulled before opening.
  - `TEST_CASE("session: an own set leaves the selection as it was")`; typed values of A stay after a move.
- [ ] **Step 3: Run, expect FAIL:** board check with `-tc='session rules*,session:*'`
- [ ] **Step 4: Implement.** `last_seen_` = (`logged_at_ms`, id) of the running session's last counted set, seeded in
  `open()` without moving. In `refresh()`: when the last counted set is later than `last_seen_` and has `seq == 0`,
  set `selected_` to `find_next_exercise(rows of the screen's items, last.exercise_id)` when there is one; always store
  the new `last_seen_` when it is later.
- [ ] **Step 5: Run, expect PASS** with `-tc='session rules*,session:*,running rest*,rest alarm watch*'`.
- [ ] **Step 6: Commit** `feat(firmware): a set logged on another device moves the session screen to what comes next`

### Task 10: Web: selection follows a later set logged elsewhere

**Files:**
- Modify: `server/web/src/model/session.ts` (`nextExerciseId`)
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (enqueued ids; last seen; the effect)
- Modify: `docs/features/web-session.md`
- Test: `server/web/src/model/session.test.ts`, `server/web/src/app/pages/session/SessionPage.test.tsx`

**Interfaces:**
- Consumes: Task 9's `next_cases`.
- Produces: `export function nextExerciseId(rows: Array<{exerciseId: string; done: number; sets: number; hidden:
  boolean}>, lastExerciseId: string): string | null;` — the board's `find_next_exercise`. The page builds the rows from
  `sessionRows` (hidden `false`; hidden exercises are not rows there).

- [ ] **Step 1: Write the failing tests**
  - `nextExerciseId: the protocol fixture's next cases`.
  - `a later set logged on the board moves the selection`: the page has tapped A; a pulled set of B → B selected; the
    typed weight of A is kept when A is tapped again.
  - `an undo here does not move the selection`, `the first load does not move it`, `a reload does not move it`.
  - `a set logged here keeps the page's own rule` (F10's move-on and `keptByUndo` still hold).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/session.test.ts src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.** `write()` adds each enqueued id to a `useRef<Set<string>>`. A `lastSeen` ref holds
  (`loggedAtMs`, id) of the last counted set, seeded on the first render where `ready` is true, without moving. An
  effect on `last?.id`: when `last` is later than `lastSeen` and not in the enqueued set, `setTappedId(nextExerciseId(…))`
  and `setKeptByUndo(false)`; then `lastSeen` takes `last` when it is later.
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): a set logged on another device moves the session page to what comes next`

---

After all tasks: the orchestrator runs the heavy merge check (host suite, server suite, web e2e, sim shots) through the
shared test queue. Deploy: server and web first, then flash the board. Then the owner's two-device walk (spec
"Testing").
