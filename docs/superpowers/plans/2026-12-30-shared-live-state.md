# Shared live state Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The board and every open web session show the same rest countdown, within ~1 s of any change, with the board
fully usable offline.

**Architecture:** Each `+1 MIN` becomes an insert-only `rest_change` record; the rest end is derived from synced
records by one rule shared through a protocol fixture. The board's clock, tick and push delay are tightened and its open
session screen redraws on pulled changes; then the variant and the selected exercise follow what another device did.

**Tech Stack:** Rust (server, `records` slice), C++20 / ESP-IDF host tests with doctest (board), TypeScript / React /
vitest (web).

**Spec:** `docs/superpowers/specs/2026-12-30-shared-live-state-design.md`

## Global Constraints

- Never lose a logged set; nothing deletes journal or outbox records the server hasn't confirmed (P1, Y3).
- Y12: nothing on the board waits for the server; the board derives everything from its own journal and clock.
- One owner writes each table: server `records` (`server/src/slices/records`), board `history::TrainingStore`, web
  outbox (`server/web/src/model/outbox.ts`).
- New terms go into `docs/GLOSSARY.md` first (Task 1). No new words on any screen.
- Board pushes keep skipping content checks (OWNER-NOTES 2026-12-30).
- `rest_change` data: `session_id`, `set_id` (32 lowercase hex), `add_ms` (whole number 1000–600000); `+1 MIN` adds
  `60000`.
- Rest end: `end = max(L.logged_at_ms + R*1000 + Σ add_ms, legacy)`, the sum over `rest_change` not hidden with
  `set_id == L.id` and `session_id == S.id`; `legacy` = `S.rest.ends_at_ms` only when `S.rest.set_id == L.id`.
- Last set order: `logged_at_ms`, then id (higher id later).
- Board clock from the workout server: set when ≥ 250 ms off, only from replies with round trip ≤ 1000 ms.
- Board push after an own write: 200 ms. Both screens draw at the turn of the second.
- Fast checks only (common rules): `cargo test <filter>`, the host test binary with a `-tc` filter, single vitest files,
  `npm run check`. No full suites, docker or device builds.
- The web tasks (7, 8, 10) build on the web of branch `fix-session-offline`: start them only once it is on `main`.

Host test setup, once per worktree (then each task builds the one binary and filters):

```bash
firmware/tools/fetch_deps.sh doctest cjson
cmake -S firmware/tests/host -B firmware/build/host -DCMAKE_BUILD_TYPE=Debug \
  -DFETCHCONTENT_BASE_DIR="$PWD/firmware/build/fetchcontent" -DPINNED_DEPS_DIR="$PWD/firmware/build/deps"
```

Board check: `cmake --build firmware/build/host --target host_tests -j && firmware/build/host/host_tests -tc='<filter>'`,
plus `python3 firmware/tools/check_purity.py` when includes change.

## Review Focus

1. A `rest_change` for a set of another session, or a hidden one, must count for nothing: fixture cases in Task 1, run
   by Tasks 3 and 7.
2. An older board's `session.rest` above the sum must win, and below it must not: fixture cases (Task 1).
3. `+1 MIN` tapped while a board write is in flight writes exactly one `rest_change` once the write ends, and none if
   another set was logged first: test in Task 4.
4. A pulled variant while the board's own variant write is in flight must not flip the screen back: test in Task 6.
5. A slow server reply (round trip > 1000 ms) must not set the board's clock: test in Task 5.

---

### Task 1: Glossary, protocol and the shared fixture

**Files:**
- Modify: `docs/GLOSSARY.md` (Data and sync: new row "Rest change"; replace row "Rest end")
- Modify: `protocol/README.md` ("Kinds and data fields": row `rest_change`; `session` row's `rest` says "kept for older
  boards"; "Web writes": the `rest_change` content and logged-record rules)
- Create: `protocol/fixtures/rest-end.json`

**Interfaces:**
- Produces: the fixture, read by Tasks 3 and 7:

```json
{
  "end_cases": [
    {"name": "…", "session_id": "…", "rest_s": 90,
     "last": {"id": "…", "logged_at_ms": 0},
     "legacy": null,
     "changes": [{"session_id": "…", "set_id": "…", "add_ms": 60000, "hidden": false}],
     "end_ms": 0}
  ],
  "order_cases": [
    {"name": "…", "sets": [{"id": "…", "logged_at_ms": 0}], "last_id": "…"}
  ]
}
```

- [ ] **Step 1: Write the glossary rows.** "Rest change": one `+1 MIN`, kept as its own record (`rest_change`:
  `session_id`, `set_id`, `add_ms`) so every tap on every device counts; never changed after it is written. "Rest end":
  the rule of Global Constraints, in words; the session record's `rest` is read too while older boards write it.
- [ ] **Step 2: Write the protocol rows** with the exact field rules of Global Constraints, the 422 `invalid_record`
  `bad_value` (field named) for a bad new one, and `logged_record` for a stored one whose `data` would change.
- [ ] **Step 3: Write the fixture** with these `end_cases` (base = `logged_at_ms` 1797872520000, `rest_s` 90):
  none (end = base + 90000); one change (+60000); two changes from two writers (+120000); a change for an older set
  (ignored); a change naming another session (ignored); a hidden change (ignored); legacy above the sum (legacy wins);
  legacy below the sum (sum wins); legacy naming an older set (ignored). `order_cases`: two sets at the same
  `logged_at_ms`: the higher id is last; different times: the later is last whatever the ids.
- [ ] **Step 4: Check**

Run: `python3 -m json.tool protocol/fixtures/rest-end.json > /dev/null && echo ok`
Expected: `ok`

- [ ] **Step 5: Commit** `docs(protocol): rest_change records and the rest end rule, with a shared fixture`

### Task 2: Server: the records owner's rules for `rest_change`

**Files:**
- Modify: `server/src/slices/records/model.rs` (`check_content`: a `"rest_change"` arm)
- Modify: `server/src/slices/records/store.rs` (`logged_record_kept`: `"rest_change"` like `"set"`)
- Test: the `#[cfg(test)]` modules of both files

**Interfaces:**
- Produces: web and MCP writes of `rest_change` checked; pushes unchanged.

- [ ] **Step 1: Write the failing tests**
  - `rest_change_limits` (model.rs): a full valid record passes; `add_ms` 999, 600001, 1.5, `"60000"` and absent →
    `("bad_value", "add_ms")`; `set_id` not 32 lowercase hex or absent → `("bad_value", "set_id")`; the same for
    `session_id`.
  - `a_stored_rest_change_keeps_its_data` (mod.rs tests, beside the `LoggedRecord` test at line ~402): store one, write
    it again with `add_ms` 120000 → `Err(WriteError::LoggedRecord { index: 0 })`; with only `hidden` true → stored.
  - `a_pushed_rest_change_is_never_checked`: a push with `add_ms` 5 is stored (board pushes skip content rules).
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test records::`
- [ ] **Step 3: Implement** `check_rest_change(m: &Map) -> Result<(), ContentFault>`, called for `"rest_change"`; unlike
  the other kinds, an absent key is `bad_value` (all three are required). Add `"rest_change"` to the `"set"` arm of
  `logged_record_kept`.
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
- Test: `firmware/tests/host/session/rest_timer_test.cpp`, `session_record_test.cpp`,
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
int64_t get_rest_end_ms(const std::optional<RestEnd>& legacy, const std::vector<RestChange>& changes,
                        const journal::RecordId& session_id, const LoggedSet& last, int32_t rest_s);
}
// history::TrainingState: std::vector<session::RestChange> rest_changes;  // newest version of each, hidden too
```

- `add_rest_step` is removed (Task 4 no longer needs it).

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("rest end: the protocol fixture")` in `rest_timer_test.cpp`: every `end_cases` entry of
    `read_protocol_file(PROTOCOL_DIR "/fixtures/rest-end.json")` (as `record_line_test.cpp` reads `conflicts.json`)
    gives its `end_ms`.
  - `TEST_CASE("training store: sets in the same millisecond order by id")`: every `order_cases` entry; the last of
    `state.sets` is `last_id`, for pulled sets (seq 0) too.
  - `TEST_CASE("session record: a rest change round-trips")`, and one whose `add_ms` is missing is not decoded.
  - `TEST_CASE("training store: a pulled rest change is kept, a newer hidden version replaces it")`.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='rest end*,*rest change*,*same millisecond*'`
- [ ] **Step 3: Implement** the interfaces above; `is_logged_before` compares `(logged_at_ms, id)`; update the
  `TrainingState::sets` comment. Update the two callers of `get_rest_end_ms` (`app/src/model/running_rest.cpp:51`,
  `app/src/ui/session_controller.cpp:208`) to pass `state.rest_changes` and the session id.
- [ ] **Step 4: Run, expect PASS** with the same filter, then `-tc='*rest*,*session*'`, and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): rest_change records and the shared rest end rule`

### Task 4: Board: `+1 MIN` writes a rest change

**Files:**
- Modify: `firmware/components/history/include/history/service/training_store.h` + `src/service/training_store.cpp`
  (`add_rest_change`; `set_session_rest` removed)
- Modify: `firmware/components/app/src/service/rest_minute.cpp`, `app/include/app/service/rest_minute.h`
- Modify: `docs/features/session.md` (the +1 MIN paragraph)
- Test: `firmware/tests/host/history/training_store_test.cpp`, `firmware/tests/host/app/session_controller_test.cpp`,
  `firmware/tests/host/app/rest_alarm_watch_test.cpp`

**Interfaces:**
- Consumes: Task 3's `RestChange`, `encode_rest_change_data`, `get_rest_end_ms`.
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
- [ ] **Step 3: Implement** `add_rest_change`; `RestMinute::write` calls it with `session::kRestStepS * 1000`.
- [ ] **Step 4: Run, expect PASS** with the same filter.
- [ ] **Step 5: Commit** `feat(firmware): +1 MIN writes a rest_change, so every tap on every device counts`

### Task 5: Board: clock, push delay and the second's turn

**Files:**
- Modify: `firmware/components/local_time/src/service/clock_service.cpp` (`apply_workout_server_time`, `offer_time`)
- Modify: `firmware/components/sync/include/sync/model/sync_rules.h` (`kOwnWritePushMs` 1'000 → 200; comment: a set and
  its undo may go in two pushes)
- Modify: `firmware/components/session/include/session/model/rest_timer.h` + `src/model/rest_timer.cpp`
  (`get_rest_tick_ms`), `firmware/components/app/src/ui/session_controller.cpp` (`post_tick`)
- Modify: `docs/features/sync.md` (the push delay), `docs/GLOSSARY.md` row "Sync cycle" ("200 ms after the device
  writes its own records")
- Test: `firmware/tests/host/local_time/clock_service_test.cpp`, `firmware/tests/host/sync/sync_rules_test.cpp` (or
  the `sync_service_test.cpp` case that waits 1000 ms), `firmware/tests/host/session/rest_timer_test.cpp`

**Interfaces:**
- Produces: `uint32_t session::get_rest_tick_ms(int64_t ends_at_ms, int64_t now_ms);` → `((end − now) mod 1000 + 1000)
  mod 1000`, or 1000 when that is 0. Constants in `clock_service.cpp`: `kMinServerOffsetMs = 250`,
  `kMaxServerRoundTripMs = 1000`.

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("clock: the workout server's time sets a clock 300 ms off")`; `… leaves one 200 ms off alone`;
    `… from a reply with a 1500 ms round trip sets nothing` (Review Focus 5); SNTP still needs 1000 ms.
  - `TEST_CASE("rest tick: waits for the turn of the second")`: end − now = 61 250 → 250; 61 000 → 1000; −1 300 (over)
    → 700.
  - The sync test that expects the push 1000 ms after an own write expects it at 200 ms.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='clock*,rest tick*,sync*'`
- [ ] **Step 3: Implement.** `apply_workout_server_time` returns early when `round_trip_ms > kMaxServerRoundTripMs`;
  `offer_time` uses `kMinServerOffsetMs` for `ClockSetBy::workout_server` and `kMinOffsetMs` for the others.
  `post_tick` waits `get_rest_tick_ms(get_rest_end_ms(now), now.time.unix_ms)` while the rest shows.
- [ ] **Step 4: Run, expect PASS** with the same filter.
- [ ] **Step 5: Commit** `feat(firmware): board clock within 250 ms of the server, push in 200 ms, tick on the second`

### Task 6: Board: the open session screen follows pulled changes

**Files:**
- Modify: `firmware/components/app/src/ui/session_controller.h` + `.cpp` (`refresh()`, `is_variant_write_pending_`)
- Modify: `firmware/components/app/src/ui/app_controller.cpp` (`apply_training_change`: `session_->refresh()` in place
  of `session_->refresh_media()`; `refresh()` calls it)
- Modify: `docs/features/session.md` (a pulled change shows at once; the variant follows the session's record)
- Test: `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces: `void SessionController::refresh();` — public: takes the running session's stored `variant_index` unless
  `is_variant_write_pending_`, then `update()`.

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("session: a pulled set shows without a tap, with no rest showing")`: rest over by more than 9:59; store a
    pulled set; `refresh()`; the list shows its set done.
  - `TEST_CASE("session: a pulled variant switches the open screen")`: session on variant 0; pulled session version
    with variant 2 (index 1); `refresh()`; the list shows variant 2's items.
  - `TEST_CASE("session: a pulled variant during an own variant write keeps the tapped one")` (Review Focus 4).
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='session:*'`
- [ ] **Step 3: Implement**; `set_variant` sets `is_variant_write_pending_` before the write and clears it in the
  callback.
- [ ] **Step 4: Run, expect PASS** with `-tc='session:*,app*'`.
- [ ] **Step 5: Commit** `feat(firmware): the session screen redraws on pulled changes and follows the stored variant`

### Task 7: Web model: rest changes and the shared rule

**Files:**
- Modify: `server/web/src/model/records.ts` (`RestChange`, `parseRecord` case `'rest_change'`, `Parsed` union)
- Modify: `server/web/src/model/replica.ts` (`Snapshot.restChanges`, gathered as `sets` are at line ~110)
- Modify: `server/web/src/model/session.ts` (`restEndMs`, `lastCountedSetOf`/`setsOf` tie by id, `restOf`)
- Test: `server/web/src/model/session.test.ts`, `server/web/src/model/records.test.ts`

**Interfaces:**
- Produces:

```ts
export interface RestChange extends Base { sessionId: string; setId: string; addMs: number }
// Snapshot: restChanges: RestChange[]   (hidden ones too, as sets)
export function restEndMs(session: Session, last: LoggedSet, restS: number, changes: RestChange[]): number;
export function restOf(s: Snapshot, routine: Routine | null, variantIndex: number, exerciseId: string): number;
```

- `restOf` follows the board's `get_rest_s`: the routine's items at `variantIndex` (hidden exercises included), then
  any variant's item, then the exercise's own, else 0. Its caller in `useSessionModel.ts` passes `variantIndex`.

- [ ] **Step 1: Write the failing tests**
  - `rest end: the protocol fixture` (session.test.ts): each `end_cases` entry, read from
    `resolve(process.cwd(), '../../protocol/fixtures/rest-end.json')`, gives `end_ms`.
  - `last counted set: the protocol fixture order cases`.
  - `restOf: a hidden exercise keeps its routine entry's rest` (main item `restS` 120, exercise's own 90 → 120).
  - `parseRecord: a rest_change`, and one without `add_ms` is null.
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/session.test.ts src/model/records.test.ts`
- [ ] **Step 3: Implement** the interfaces.
- [ ] **Step 4: Run, expect PASS** with the same command, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): rest_change records and the shared rest end rule`

### Task 8: Web: `+1 MIN` writes a rest change (and the session's rest for older boards)

**Files:**
- Modify: `server/web/src/model/localStore.ts` (pending write `kind`: `'set' | 'session' | 'rest_change'`),
  `server/web/src/model/session.ts` (`NewRecord.kind` likewise)
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (`addRestMinute`)
- Modify: `docs/features/web-session.md` ("Rest, alarm, screen"; drop the stale "Known limits" line about plan 6d-6)
- Test: `server/web/src/app/pages/session/SessionPage.test.tsx`

**Interfaces:**
- Consumes: Task 7's `restEndMs`, `RestChange`.
- Produces: `addRestMinute()` enqueues, in one `enqueue`: `{id: newId(), kind: 'rest_change', patch: {session_id,
  set_id: rest.setId, add_ms: 60000}}` and `{id: session.sessionId, kind: 'session', patch: {rest: {set_id:
  rest.setId, ends_at_ms: rest.endMs + 60000}}}`.

- [ ] **Step 1: Write the failing tests**
  - `+1 MIN enqueues a rest change and the session's rest`: both writes, in that order, in one enqueue.
  - `+1 MIN offline shows at once`: no server reply; the readout is 60 s longer (the pending write is in the
    snapshot).
  - `a pulled rest change from the board moves the readout`: add a pulled `rest_change` to the replica; the readout
    gains 60 s at the next redraw.
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check` and `npx playwright test -c e2e/playwright.config.ts e2e/session.spec.ts`.
- [ ] **Step 5: Commit** `feat(web): +1 MIN writes a rest_change, and the session's rest for older boards`

### Task 9: Board: selection follows a set logged elsewhere (owner question 1)

Build only if the owner keeps the default (yes).

**Files:**
- Modify: `firmware/components/app/include/app/model/running_rest.h` + `src/model/running_rest.cpp`
  (`RunningRest::next_exercise_id`)
- Modify: `firmware/components/app/src/ui/session_controller.h` + `.cpp` (`last_set_id_`; in `refresh()`)
- Modify: `docs/features/session.md`
- Test: `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces: `journal::RecordId RunningRest::next_exercise_id;` — the exercise `exercise_name` names.

- [ ] **Step 1: Write the failing tests**
  - `TEST_CASE("session: a pulled set moves the selection to what comes next")`: the board shows exercise A; a pulled
    set of B (2 of 3) → B selected; a pulled set completing B → the first row with sets left.
  - `TEST_CASE("session: an own set leaves the selection as it was")`; typed values of A stay after the move.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='session:*'`
- [ ] **Step 3: Implement.** In `refresh()`, when the running session's last counted set differs from `last_set_id_`
  and has `seq == 0` (pulled), set `selected_` to `find_running_rest(...)->next_exercise_id` when there is one; always
  store the new `last_set_id_`.
- [ ] **Step 4: Run, expect PASS** with `-tc='session:*,rest alarm watch*'`.
- [ ] **Step 5: Commit** `feat(firmware): a set logged on another device moves the session screen to what comes next`

### Task 10: Web: selection follows a set logged elsewhere (owner question 1)

Build only if the owner keeps the default (yes).

**Files:**
- Modify: `server/web/src/model/session.ts` (`nextExerciseId`)
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (ids this page enqueued; the effect on the last set)
- Modify: `docs/features/web-session.md`
- Test: `server/web/src/model/session.test.ts`, `server/web/src/app/pages/session/SessionPage.test.tsx`

**Interfaces:**
- Produces: `export function nextExerciseId(rows: SessionRow[], last: LoggedSet): string | null;` — `last.exerciseId`
  while its row has `done < sets`, else the first row with `done < sets`, else `null`.

- [ ] **Step 1: Write the failing tests**
  - `nextExerciseId`: the same exercise with sets left; the next unfinished row; none left → `null`.
  - `a set logged on the board moves the selection`: the page has tapped A; a pulled set of B → B selected; typed
    weight of A kept when A is tapped again.
  - `a set logged here keeps the page's own rule` (F10's move-on still holds).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/session.test.ts src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.** `write()` adds each enqueued id to a `useRef<Set<string>>`; an effect on `last?.id`: when
  it is not in the set, `setTappedId(nextExerciseId(rows, last))` and `setKeptByUndo(false)`.
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): a set logged on another device moves the session page to what comes next`

---

After all tasks: the orchestrator runs the heavy merge check (host suite, server suite, web e2e, sim shots) through the
shared test queue; then the owner's two-device walk (spec "Testing").
