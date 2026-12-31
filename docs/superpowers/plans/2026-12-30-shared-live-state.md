# Shared live state Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

> **Base:** start the whole branch from `main` **after `fix-session-offline` has merged** (it changes the web session
> code and also `session_controller.cpp/.h` and `app_controller.cpp`, which board Tasks 11 and 12 edit). Check the
> spec's line references for `restOf` and `restEndMs` against the merged code before Task 13.

**Goal:** The server decides the running session's live state (session, rest, next exercise and set) from the records,
settles conflicts, and pushes it to every open device at once; a device shows it with its own pending taps on top, and
the board keeps working offline.

**Architecture:** `+1 MIN` becomes an insert-only `rest_change` record. A new server slice, `live_session`, is an
incremental projection over `records.changes` that decides the live state by rules L1–L7 and publishes it on every new
change number; streams opened with `?live=1` get it as a `live` message. The board and the web predict by the same
rules over the `live` state and decide alone offline, pinned by one fixture with whole-state cases run on all three
sides.

**Tech Stack:** Rust / axum / tokio (server), C++20 host tests with doctest (board), TypeScript / React / vitest (web).

**Spec:** `docs/superpowers/specs/2026-12-30-shared-live-state-design.md`

## Global Constraints

- Never lose a logged set; nothing deletes journal or outbox records the server hasn't confirmed (P1, Y3).
- Y12: nothing on the board waits for the server; offline it decides from its own journal and clock.
- One owner per table: server `records`; `live_session` owns no table, writes nothing, reads only through `records`'
  entry points; board `history::TrainingStore`; web outbox.
- New terms go into `docs/GLOSSARY.md` first (Task 1): "Rest change", "Live session state", "Twin session",
  "Canonical session"; "Rest end" replaced. No new words on any screen.
- Board pushes keep skipping content checks (OWNER-NOTES 2026-12-30).
- `rest_change` data: `session_id`, `set_id` (32 lowercase hex), `add_ms` (whole number 1000–600000); `+1 MIN` adds
  `60000`. Nobody writes `session.rest`; it is read as `legacy`, from the last set's own session.
- Rules L1–L7 exactly as in the spec, including: sets more than 60 s ahead of now are ignored; twins capped at 8.
- **Taps act on the state on screen:** `+1 MIN` names the shown `rest.set_id` and its session; LOG SET joins the shown
  `session.id` only when its `routine_id` is the routine being logged (routineless matches routineless), else that
  routine's running session, else a new one.
- **Shown state:** online (stream open, a `live` message of the same `db_id`): the `live` state with the device's
  pending writes on top; offline: the device's own decision. Never the device's own records while online.
- `live` message: `?live=1` streams only; published on every new change number, stamped with the change number of the
  records it was decided from; carries `db_id`; at most one per 200 ms per stream, the latest only; ≤ 1 KiB.
- Board clock: the lowest round trip of the last 5 server samples; step at ≥ 50 ms off when that round trip ≤ 300 ms.
  The board pushes at once after an own write. Both redraw 15 ms after the turn of the second.
- Decide budget: ≤ 5 ms per decide on a seeded 3-year history.
- Deploy order: server and web first, then flash the board.
- Fast checks only (common rules): `cargo test <filter>`, the host test binary with a `-tc` filter, single vitest files,
  single e2e specs, `npm run check`. No full suites, docker or device builds.

Host test setup, once per worktree:

```bash
firmware/tools/fetch_deps.sh doctest cjson
cmake -S firmware/tests/host -B firmware/build/host -DCMAKE_BUILD_TYPE=Debug \
  -DFETCHCONTENT_BASE_DIR="$PWD/firmware/build/fetchcontent" -DPINNED_DEPS_DIR="$PWD/firmware/build/deps"
```

Board check: `cmake --build firmware/build/host --target host_tests -j && firmware/build/host/host_tests -tc='<filter>'`,
plus `python3 firmware/tools/check_purity.py` when includes change. Every task leaves every build green.

## Review Focus

1. Two sessions of one routine started at once show as one live session everywhere; a next set of that routine joins
   the canonical one, and a set of another routine starts its own: `state_cases`, `join_cases` (Task 1) on all three
   sides; Tasks 11 and 15.
2. A tap between a `live` message and its pull neither flashes back nor names an older set: Tasks 11 and 15.
3. An offline board that comes back with a newer set moves every device's rest; with an older set it snaps to the
   server's: Task 11.
4. A write that changes no live field still brings a `live` message with its `change_no`, and the stamp equals the
   newest change number of the records read: Tasks 4 and 5.
5. Only slow server replies (round trip > 300 ms) never step the board's clock: Task 9.

---

### Task 1: Glossary, protocol, architecture and the shared fixture

**Files:**
- Modify: `docs/GLOSSARY.md` (the four new terms; "Rest end" replaced by L3 in words)
- Modify: `protocol/README.md` (kind `rest_change` and its rules; the `session` row's `rest`: read only; "Changes
  channel": `?live=1` and the `live` message with `db_id` and its fields, the cap, the 200 ms floor; "Push": the reply's
  `change_no`; a "Deploy order" line)
- Modify: `ARCHITECTURE.md` (the `live_session` slice, `server/src/rules/`)
- Modify: `protocol/fixtures/push-response.json` (add `change_no`)
- Create: `protocol/fixtures/live-state.json`

**Interfaces:**
- Produces the fixture (read by Tasks 4, 6, 7, 13). Every case is one self-contained world:

```json
{
  "state_cases":   [{"name","now_ms","gap_min","records":[<pulled records: exercise, routine, session, set, rest_change>],
                     "session": null | {<exactly the live message's session object>}}],
  "join_cases":    [{"name","live_session": null | {"id","routine_id"},"running_by_routine":{"<routine or null>":"<id>"},
                     "logging_routine_id","joins": "<id>" | "new"}],
  "end_cases":     [{"name","rest_s","sets":[{"id","logged_at_ms","hidden"}],"legacy":null,
                     "changes":[{"id","changed_at_ms","session_id","set_id","add_ms","hidden"}],"end_ms"}],
  "order_cases":   [{"name","sets":[{"id","logged_at_ms"}],"last_id"}],
  "next_cases":    [{"name","rows":[{"exercise_id","done","sets","hidden"}],"last_exercise_id","next"}],
  "twin_cases":    [{"name","gap_min","sessions":[{"id","routine_id","started_at_ms","last_set_ms"}],
                     "running_id","canonical_id","twins":[]}],
  "readout_cases": [{"name","end_ms","total_s","now_ms","shown","over","seconds","permille"}]
}
```

- [ ] **Step 1: Glossary rows** (the four terms, as the spec defines them).
- [ ] **Step 2: Protocol and architecture sections**, with the spec's fields, rules and limits.
- [ ] **Step 3: Fixture cases**, exactly the spec's list ("The fixture"), `state_cases` and `join_cases` included; ends
  given from the set's time (one set at 1797872520000, `rest_s` 90 unless said).
- [ ] **Step 4: Check:** `python3 -m json.tool protocol/fixtures/live-state.json > /dev/null && echo ok` → `ok`
- [ ] **Step 5: Commit** `docs(protocol): rest_change, the live session state and its shared fixture`

### Task 2: Server: the records owner's rules for `rest_change`

**Files:**
- Modify: `server/src/slices/records/model.rs` (`check_content`), `server/src/slices/records/store.rs`
  (`logged_record_kept`)
- Test: their `#[cfg(test)]` modules (`model.rs`, `mod.rs`)

- [ ] **Step 1: Failing tests**
  - `rest_change_limits` (new record): valid passes; `add_ms` 999, 600001, 1.5, `"60000"`, absent →
    `("bad_value","add_ms")`; `set_id` / `session_id` not 32 lowercase hex or absent → `bad_value` on that field.
  - `a_stored_rest_change_checks_only_changed_keys`: stored `add_ms` 5 or no `session_id`, same data → `Ok`.
  - `a_stored_rest_change_keeps_its_data`: changed `add_ms` → `Err(WriteError::LoggedRecord { index: 0 })`; only
    `hidden` → stored, also for one pushed with `add_ms` 5.
  - `a_pushed_rest_change_is_never_checked`.
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test records::`
- [ ] **Step 3: Implement** `check_rest_change(m: &Map, changed: &dyn Fn(&str) -> bool, is_new: bool) ->
  Result<(), ContentFault>` (a key checked when changed; absent is `bad_value` only when new); `"rest_change"` joins
  `"set"` in `logged_record_kept`.
- [ ] **Step 4: Run, expect PASS:** `cd server && cargo test records::`
- [ ] **Step 5: Commit** `feat(server): the records owner checks rest_change writes and keeps them unchanged`

### Task 3: Server: one counted rule for `stats` and `live_session`

**Files:**
- Create: `server/src/rules/mod.rs`, `server/src/rules/counted.rs` (moved from `server/src/slices/stats/history.rs`)
- Modify: `server/src/lib.rs` (`pub mod rules;`), `server/src/slices/stats/history.rs` (uses it),
  `server/tests/slice_boundaries.rs` (`rules` is pure and reachable from every slice; it reaches no slice)

**Interfaces:**
- Produces: `rules::counted::{is_readable_exercise(data: &Value) -> bool, CountedIndex}` — `CountedIndex::new(sets,
  sessions, exercises)` with `is_set_counted(&self, set_id) -> bool` and `is_session_counted(&self, session_id) ->
  bool`, the GLOSSARY "Counted" rule exactly as `stats` applies it today.

- [ ] **Step 1: Failing test:** `counted_rule_matches_stats` (the current stats counted tests, moved, pass against
  `rules::counted`) and the boundary test's new rule.
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test counted && cargo test --test slice_boundaries`
- [ ] **Step 3: Implement** the move; `stats` keeps its behaviour.
- [ ] **Step 4: Run, expect PASS:** the same, then `cargo test stats`.
- [ ] **Step 5: Commit** `refactor(server): the counted rule moves to rules::counted, shared by the slices`

### Task 4: Server: the `live_session` projection decides and publishes

**Files:**
- Create: `server/src/slices/live_session/mod.rs` (`LiveSession`, its task), `index.rs` (the in-memory index),
  `decide.rs` (`decide`), `tests.rs`
- Modify: `server/src/slices/mod.rs` (built in `Slices`, task started), `server/tests/slice_boundaries.rs` (it reaches
  `records` only through `Records`)

**Interfaces:**
- Consumes: Task 3's `rules::counted`; `Records::changes(since, limit, None) -> ChangesResponse {records, next, more,
  db_id}` (one locked read per page).
- Produces:

```rust
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct LiveState { pub db_id: String, pub change_no: i64, pub session: Option<LiveSessionView> }
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct LiveSessionView {
    pub id: String, pub twins: Vec<String>, pub routine_id: Option<String>, pub variant: Option<i64>,
    pub started_at_ms: i64, pub ends_at_ms: i64, pub last_set: LastSet,
    pub rest: Option<RestView>, pub next: Option<NextView>,
}
pub struct LastSet { pub id: String, pub exercise_id: String, pub logged_at_ms: i64 }
pub struct RestView { pub set_id: String, pub ends_at_ms: i64, pub total_ms: i64 }
pub struct NextView { pub exercise_id: String, pub set_no: i64 }
pub struct Published { pub state: LiveState, pub text: Arc<str> }   // serialised once: the `live` message body
impl LiveIndex { pub fn apply(&mut self, records: &[PulledRecord]); pub fn decide(&self, now_ms: i64) -> Option<LiveSessionView>; }
impl LiveSession {
    pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Arc<LiveSession>;
    pub fn start(self: &Arc<Self>);
    pub fn subscribe(&self) -> watch::Receiver<Option<Arc<Published>>>;   // None until the first full load
}
```

- [ ] **Step 1: Failing tests**
  - `fixture_state_cases`, `fixture_end_cases`, `fixture_order_cases`, `fixture_next_cases`, `fixture_twin_cases`
    (fixture read as `tests/protocol_fixtures.rs` reads its files), through `LiveIndex::apply` + `decide`.
  - `publishes_on_every_change_number`: a write that changes no live field (an exercise note) → a new `Published` with
    that `change_no` (Review Focus 4).
  - `the_stamp_is_the_newest_change_number_read`: the state's `change_no` equals the last page's `next`.
  - `another_db_id_reloads_from_zero`.
  - `the_end_is_published_without_a_write`: with tokio's paused time and a fake `Clock` that advances with it, past
    `ends_at_ms` → `session` None; a later set re-arms the sleep.
  - `the_text_is_at_most_1_kib_with_eight_twins`.
  - `a_burst_of_more_than_500_changes_publishes_once_stamped_at_the_end` (nothing decided while a page says `more`).
  - `a_newer_version_of_a_set_replaces_the_old_one_in_the_index`: hidden, and data changed by a push; the ordered
    index, the per-session counts and the counted flags follow.
  - `nothing_is_published_before_the_first_load` (the receiver holds `None`).
  - `a_future_set_becomes_a_candidate_at_its_time_without_a_write`: a set 2 min ahead is ignored, and taken at
    `logged_at_ms − 60 s` with paused time.
  - `decide_timing_on_three_years` (`#[ignore]`, run explicitly): a seeded history of 3 years (about 20 000 sets,
    1 000 sessions, 300 rest changes), then one new set: `apply` + `decide` ≤ 5 ms (median of 20 runs).
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test live_session`
- [ ] **Step 3: Implement.** The task: on start and on each `records.subscribe_changes()` tick, page
  `changes(cursor, 500)` until `more` is false, applying each page to the index; only then decide (outside any lock)
  and publish with the last page's `next` and `db_id`; a page with another `db_id` clears the index and starts from 0.
  `apply` replaces versions and keeps the counted flags and per-session counts in the index (no rebuild over all sets
  per decide). The sleep is the earlier of `ends_at_ms` (L7) and the earliest ignored future set's
  `logged_at_ms − 60 s`, from `clock.now_ms()`, set again after every decision.
- [ ] **Step 4: Run, expect PASS:** `cd server && cargo test live_session && cargo test --test slice_boundaries`, then
  `cargo test --release live_session::tests::decide_timing_on_three_years -- --ignored`.
- [ ] **Step 5: Commit** `feat(server): the live_session projection decides the live state on every change`

### Task 5: Server: the `live` message and the push reply's change number

**Files:**
- Modify: `server/src/api/stream.rs` (`?live=1`; send at open and for every new `Published`, latest only, ≥ 200 ms apart
  per stream), `server/src/protocol.rs` (`PushResponse.change_no: i64`), `server/src/slices/records/mod.rs` (`push`
  fills it with `max_change_no` after the commit)
- Test: `server/tests/stream.rs`, `server/tests/sync_api.rs`, `server/tests/protocol_fixtures.rs`

- [ ] **Step 1: Failing tests:** `stream_with_live_gets_the_state_at_open_and_on_a_set` (web and device streams);
  `no_live_message_before_the_first_load`;
  `stream_with_live_gets_every_change_number` (Review Focus 4); `stream_without_live_gets_no_live_message`;
  `live_messages_are_at_least_200_ms_apart_and_the_latest`; `the_first_live_after_a_quiet_spell_goes_at_once`;
  `push_reply_carries_the_newest_change_no`; the push-response fixture parses with it.
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test --test stream --test sync_api --test protocol_fixtures`
- [ ] **Step 3: Implement.** In `serve`, a second `watch` receiver from `live_session.subscribe()` when asked, with its
  own `due`/`next_send` pair beside the `changes` one; it sends `Published.text` as is, with `server_time_ms` spliced in.
- [ ] **Step 4: Run, expect PASS** with the same command.
- [ ] **Step 5: Commit** `feat(server): streams opened with ?live=1 get the live state; push replies carry change_no`

### Task 6: Board model: `rest_change` and the rest end (L2, L3)

**Files:**
- Modify: `firmware/components/journal/include/journal/model/record.h`, `src/model/record.cpp`
  (`RecordKind::rest_change`); `firmware/components/session/include/session/model/session.h`, `session_record.h/.cpp`
  (`RestChange`), `rest_timer.h/.cpp` (`get_rest_end_ms`); `firmware/components/history/include/history/model/training_state.h`,
  `src/service/training_store.cpp` (`rest_changes` by `set_id`; `is_logged_before` by id); callers in
  `app/src/model/running_rest.cpp`, `app/src/ui/session_controller.cpp`
- Test: `firmware/tests/host/session/rest_timer_test.cpp`, `session_record_test.cpp`,
  `firmware/tests/host/history/training_store_test.cpp`, `firmware/tests/host/app/rest_alarm_watch_test.cpp`

**Interfaces:**
- Produces:

```cpp
namespace session {
struct RestChange { journal::RecordId id, session_id, set_id; int32_t add_ms = 0; bool is_hidden = false; };
int64_t get_rest_end_ms(const std::optional<RestEnd>& legacy, std::span<const RestChange> changes,
                        const LoggedSet& last, int32_t rest_s);
}
// TrainingState: std::map<journal::RecordId, std::vector<session::RestChange>> rest_changes;   (by set_id)
//                std::span<const session::RestChange> find_rest_changes(const journal::RecordId& set_id) const;
```

  `add_rest_step` keeps compiling against the new `get_rest_end_ms` until Task 8 removes it.

- [ ] **Step 1: Failing tests:** `"rest end: the protocol fixture's end cases"` (through the store and
  `find_running_rest`); `"rest timer: the protocol fixture's readout cases"`; `"training store: the fixture's order
  cases"`; `"session record: a rest change round-trips"`; `"training store: a newer hidden version of a rest change
  replaces it"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='rest end*,rest timer*,training store*,*rest change*'`
- [ ] **Step 3: Implement**; legacy is read from the last set's own session.
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*,session*'` and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): rest_change records and the rest end rule`

### Task 7: Board model: the whole decision (L1, L5, joining)

**Files:**
- Create: `firmware/components/session/include/session/model/live_state.h`, `session/src/model/live_state.cpp`
- Modify: `session/include/session/model/session_rules.h`, `src/model/session_rules.cpp` (`find_next_exercise`,
  `find_session_to_join`); `firmware/components/app/src/model/running_rest.cpp` (a thin view over the decision);
  `app/src/service/rest_alarm_watch.cpp`, `app/src/ui/session_controller.cpp` (read from it)
- Test: new `firmware/tests/host/session/live_state_test.cpp`, `session_rules_test.cpp`

**Interfaces:**
- Produces:

```cpp
namespace session {
struct LiveState {   // the spec's fields; also what a parsed `live` message becomes (Task 10)
  std::string db_id; int64_t change_no = 0;
  struct Session { journal::RecordId id; std::vector<journal::RecordId> twins; std::optional<journal::RecordId> routine_id;
                   int32_t variant_index = -1; int64_t started_at_ms = 0, ends_at_ms = 0;
                   journal::RecordId last_set_id, last_exercise_id; int64_t last_logged_at_ms = 0;
                   std::optional<journal::RecordId> rest_set_id; int64_t rest_ends_at_ms = 0, rest_total_ms = 0;
                   std::optional<journal::RecordId> next_exercise_id; int32_t next_set_no = 0; };
  std::optional<Session> session;
};
// L1–L7 over the board's records (the history state's sets, sessions, rest changes, routines, exercises, settings).
LiveState decide_live_state(const DecideInput& input, int64_t now_ms);
struct NextRow { journal::RecordId exercise_id; int32_t done = 0; int32_t sets = 0; bool is_hidden = false; };
std::optional<journal::RecordId> find_next_exercise(std::span<const NextRow> rows, const journal::RecordId& last_exercise_id);
// L1's joining: the live session's id when its routine is `routine_id` (nullopt matches nullopt), else that routine's
// running session, else nullopt (a new session).
std::optional<journal::RecordId> find_session_to_join(const std::optional<LiveState::Session>& live,
    const std::optional<journal::RecordId>& running_of_routine, const std::optional<journal::RecordId>& routine_id);
}
```

  `DecideInput` holds spans of the decoded records (pure: `session` cannot include `history`); `app` builds it from
  `TrainingState`.

- [ ] **Step 1: Failing tests:** `"live state: the protocol fixture's state cases"` (each world decoded and decided;
  the whole session object compared); `"… twin cases"`, `"… next cases"`, `"… join cases"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='live state*,session rules*'`
- [ ] **Step 3: Implement**; `find_running_rest`, `RestAlarmWatch` and `SessionController::get_rest_end_ms` read from
  `decide_live_state` (one path).
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*,session*,running rest*'` and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): the live state decision, as the server decides it`

### Task 8: Board: `+1 MIN` writes a rest change

**Files:**
- Modify: `history/.../training_store.h/.cpp` (`add_rest_change`; `set_session_rest` removed),
  `session/.../rest_timer.h/.cpp` (`add_rest_step` removed), `app/src/service/rest_minute.cpp`,
  `app/include/app/service/rest_minute.h`, `docs/features/session.md`
- Test: `firmware/tests/host/history/training_store_test.cpp`, `app/session_controller_test.cpp`,
  `app/rest_alarm_watch_test.cpp`

**Interfaces:**
- Produces: `void TrainingStore::add_rest_change(const journal::RecordId& session_id, const journal::RecordId& set_id,
  int32_t add_ms, journal::RecordTime now, Done on_done);` (own record, new id, `AppendKind::set`).
  `RestMinute::tap(const journal::RecordId& session_id, const journal::RecordId& set_id, journal::RecordTime now, Done)`
  takes the rest **as shown** (the session screen passes its shown state's `rest_set_id`; Task 11 makes that the
  server's when online).

- [ ] **Step 1: Failing tests:** `"session: +1 MIN writes one rest change naming the shown set and no session
  version"`; `"session: +1 MIN during a write is written once when it ends, and dropped after another set"`; `"rest
  alarm watch: a pulled rest change moves the end"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='session:*,rest alarm watch*,training store*'`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*'`.
- [ ] **Step 5: Commit** `feat(firmware): +1 MIN writes a rest_change for the rest on screen`

### Task 9: Board: clock filter, push at once, the second's turn

**Files:**
- Modify: `firmware/components/local_time/include/local_time/service/clock_service.h`, `src/service/clock_service.cpp`;
  `firmware/components/sync/include/sync/model/sync_rules.h` (`kOwnWritePushMs` 0) and `src/service/sync_service.cpp`
  (an own write during a running cycle runs one more cycle right after it); `session/.../rest_timer.h/.cpp`
  (`get_rest_tick_ms`); `app/src/ui/session_controller.cpp` (`post_tick`); `docs/features/sync.md`; GLOSSARY "Sync
  cycle" ("at once after the device writes its own records")
- Test: `firmware/tests/host/local_time/clock_service_test.cpp`, `firmware/tests/host/sync/sync_service_test.cpp`,
  `session/rest_timer_test.cpp`

**Interfaces:**
- Produces: `uint32_t session::get_rest_tick_ms(int64_t ends_at_ms, int64_t now_ms);` →
  `(((end − now) % 1000 + 1000) % 1000 || 1000) + 15`. `clock_service.cpp`: `kServerSamplesKept = 5`,
  `kMaxServerRoundTripMs = 300`, `kMinServerOffsetMs = 50`.

- [ ] **Step 1: Failing tests:** `"clock: the server's best sample sets a clock 120 ms off"` (round trips 200, 40, 150;
  the 40 ms one used, carried by uptime); `"clock: a clock 40 ms off the best sample is left alone"`; `"clock: only
  slow server samples set nothing"` (Review Focus 5); `"clock: the best of the last five, not of all"`; SNTP still
  1000 ms; `"rest tick: waits until just after the turn of the second"` (61 250 → 265; 61 000 → 1015; −1 300 → 715);
  `"sync: an own write pushes at once"`; `"sync: an own write during a push goes in the next push, right after"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='clock*,rest tick*,sync*'`
- [ ] **Step 3: Implement.** The SNTP bound and server-proof checks stay, on each sample; a new server database clears
  the ring; `offer_time` uses 50 ms for `ClockSetBy::workout_server`, 1000 ms for the rest.
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit** `feat(firmware): board clock within 50 ms of the server, push at once, tick on the second`

### Task 10: Board: the `live` message and the confirmed change number

**Files:**
- Modify: `firmware/components/sync/include/sync/model/changes_message.h`, `src/model/changes_message.cpp`
  (`parse_live_message`, ≤ 1024 bytes); `sync/include/sync/service/changes_channel.h`, `src/service/changes_channel.cpp`
  (the URL asks `?live=1`; a `live` message goes to `on_live`); `sync/include/sync/model/sync_wire.h`,
  `src/service/sync_service.cpp` (the push reply's `change_no` → `on_confirmed(change_no, is_outbox_empty)`; reset to 0
  on a database change); `docs/features/sync.md`
- Test: `firmware/tests/host/sync/changes_channel_test.cpp`, `sync_wire_test.cpp`, `sync_service_test.cpp`

**Interfaces:**
- Consumes: Task 7's `session::LiveState`.
- Produces: `std::optional<session::LiveState> server_sync::parse_live_message(std::string_view text);`
  `ChangesChannel::on_live` (`std::function<void(session::LiveState)>`), `ChangesChannel::on_open_changed`
  (`std::function<void(bool)>`), `SyncService::on_confirmed` (`std::function<void(int64_t change_no, bool
  is_outbox_empty)>`).

- [ ] **Step 1: Failing tests:** `"changes channel: asks for live and hands a live message on"`; `"… a live message over
  1 KiB is dropped"`; `"… a changes message still pulls"`; `"sync wire: the push reply's change_no"`; `"sync: the
  confirmed change number resets on a database change"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='changes channel*,sync wire*,sync:*'`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): the board reads live messages and its confirmed change number`

### Task 11: Board: show the server's state with its own pending taps on top

**Files:**
- Create: `firmware/components/app/include/app/service/shown_live_state.h`, `app/src/service/shown_live_state.cpp`
- Modify: `firmware/components/app/src/ui/app_controller.cpp` (wires channel, sync and store into it; `RestAlarmWatch`,
  HOME and the session screen read the shown state), `app/src/ui/session_controller.cpp` (`+1 MIN` and LOG SET act on
  the shown state; LOG SET joins by `find_session_to_join`), `docs/features/sync.md`, `docs/features/session.md`
- Test: new `firmware/tests/host/app/shown_live_state_test.cpp`, `app/session_controller_test.cpp`

**Interfaces:**
- Consumes: Tasks 7 and 10.
- Produces:

```cpp
namespace app {
class ShownLiveState {        // main loop only
 public:
  void on_live(session::LiveState server);          // ignored when its db_id is not the paired database's
  void on_channel(bool is_open);
  void on_confirmed(int64_t change_no, bool is_outbox_empty);
  // Online: the live state with the pending own writes on top (spec "Devices"); offline: decide_live_state.
  const session::LiveState& get(const history::TrainingState& state, int64_t now_ms);
  bool is_online() const;
  std::function<void()> on_changed;                 // the shown state may have changed: redraw
};
}
```

  Pending own writes: the store's own records not yet acknowledged, plus the records of each acknowledged push whose
  reply `change_no` is above the last `live` `change_no`, tracked per push as (sequence range, reply `change_no`) and
  dropped once a `live` message reaches that number. The prediction follows the spec's cases ("Devices"), the two
  count changes included.

- [ ] **Step 1: Failing tests**
  - `"shown live state: online, the live state"`; `"… offline, its own decision"`; `"… a live message of another
    database is ignored"`.
  - `"shown live state: a pending +1 MIN adds to the live rest"`; `"… a pending own set replaces last set, rest and
    next"`; `"… plain live once confirmed and caught up"`.
  - `"shown live state: an acknowledged push above the live number stays pending until a live message reaches it"`.
  - `"shown live state: a pending undo of a set that is not the last set lowers next's set_no"`; `"… a pending own set
    earlier than the last set raises it"`.
  - `"session: +1 MIN right after a live message, before its pull, names the live set and does not flash back"`
    (Review Focus 2).
  - `"shown live state: an offline board's newer set moves the server's rest; with an older set the board snaps to the
    server's"` (Review Focus 3).
  - `"session: a set of the live session's routine joins the canonical session; a set of another routine starts its
    own"` (Review Focus 1).
- [ ] **Step 2: Run, expect FAIL:** `-tc='shown live state*,session:*'`
- [ ] **Step 3: Implement**; `on_changed` posts the same redraw as `post_training_change(0)`.
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*,app*,sync*'` and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): the board shows the server's live state with its own taps on top`

### Task 12: Board: the session screen follows

**Files:**
- Modify: `firmware/components/app/src/ui/session_controller.h/.cpp` (`refresh()`, `is_variant_write_pending_`,
  `last_seen_`), `app/src/ui/app_controller.cpp` (`apply_training_change` and `ShownLiveState::on_changed` call
  `session_->refresh()`), `docs/features/session.md`
- Test: `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces: `void SessionController::refresh();` — takes the shown variant unless `is_variant_write_pending_`; moves
  the selection by the rule below; ends the screen at the shown `ends_at_ms`; refreshes the media bar; `update()`.

- [ ] **Step 1: Failing tests:** `"session: a pulled set shows without a tap, with no rest showing"`; `"session: the
  shown variant switches the open screen"`; `"… not during an own variant write"`; `"session: a later set from another
  device moves the selection to next"` (A shown; B 2 of 3 → B; B done → the first open row); `"… also on an exercise
  with rest 0"`; `"session: an undo here does not move the selection"`; `"session: opening does not move it"`;
  `"session: an own set leaves it"`; typed values stay after a move; `"session: the screen ends at the shown
  ends_at_ms"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='session:*'`
- [ ] **Step 3: Implement.** `last_seen_` = (`last_logged_at_ms`, `last_set_id`) of the shown state, seeded in `open()`
  without moving; in `refresh()`, a later last set not logged here (pulled, `seq == 0`, or not in the store yet) sets
  `selected_` to `next_exercise_id` when there is one; `last_seen_` takes any later one.
- [ ] **Step 4: Run, expect PASS** with `-tc='session:*,app*'`.
- [ ] **Step 5: Commit** `feat(firmware): the session screen follows the shown state: redraw, variant, next, end`

### Task 13: Web model: rest changes and the whole decision

**Files:**
- Modify: `server/web/src/model/records.ts` (`RestChange`, `parseRecord`), `model/replica.ts` (`Snapshot.restChanges`),
  `model/session.ts` (`restEndMs`, `setsOf` by id, `restOf`, `nextExerciseId`, `sessionToJoin`, `liveStateOf`),
  `app/pages/session/useSessionModel.ts` (callers)
- Test: `server/web/src/model/session.test.ts`, `model/records.test.ts`

**Interfaces:**
- Produces:

```ts
export interface RestChange extends Base { sessionId: string; setId: string; addMs: number }
export interface LiveState {               // the `live` message, camel-cased (Task 15 parses into it)
  dbId: string; changeNo: number;
  session: null | { id: string; twins: string[]; routineId: string | null; variant: number | null;
    startedAtMs: number; endsAtMs: number; lastSet: { id: string; exerciseId: string; loggedAtMs: number };
    rest: null | { setId: string; endsAtMs: number; totalMs: number };
    next: null | { exerciseId: string; setNo: number } };
}
export function liveStateOf(s: Snapshot, nowMs: number): LiveState['session'];   // L1–L7, as the server
export function restEndMs(last: LoggedSet, ownSession: Session, restS: number, changes: RestChange[]): number;
export function restOf(s: Snapshot, routine: Routine | null, variantIndex: number, exerciseId: string): number;
export function nextExerciseId(rows: Array<{exerciseId: string; done: number; sets: number; hidden: boolean}>,
                               lastExerciseId: string): string | null;
export function sessionToJoin(live: LiveState['session'], runningOfRoutine: string | null,
                              routineId: string | null): string | null;   // null: a new session
```

- [ ] **Step 1: Failing tests:** `live state: the protocol fixture's state cases` (fixture at
  `resolve(process.cwd(), '../../protocol/fixtures/live-state.json')`, whole session compared); `… end, order, next,
  twin and join cases`; `rest view: the readout cases`; `restOf: a hidden exercise keeps its routine entry's rest`;
  `parseRecord: a rest_change` (and null without `add_ms`).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/session.test.ts src/model/records.test.ts`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): rest_change records and the live state decision, as the server decides it`

### Task 14: Web: `+1 MIN` writes a rest change; redraw after the turn

**Files:**
- Modify: `server/web/src/model/localStore.ts` and `model/session.ts` (kind `'rest_change'`),
  `app/pages/session/useSessionModel.ts` (`addRestMinute`), `app/pages/session/RestBlock.tsx` (`(untilTurn || 1000) + 15`),
  `docs/features/web-session.md` (drop the stale 6d-6 limit; the deploy-order limit)
- Test: `app/pages/session/SessionPage.test.tsx`, `app/pages/session/RestBlock.test.tsx`

**Interfaces:**
- Produces: `addRestMinute()` enqueues one write `{id: newId(), kind: 'rest_change', patch: {session_id, set_id:
  rest.setId, add_ms: 60000}}` for the rest on screen; no session write.

- [ ] **Step 1: Failing tests:** `+1 MIN enqueues one rest change and no session write`; `+1 MIN offline shows at
  once`; `a pulled rest change moves the readout`; `RestBlock redraws 15 ms after the turn` (61 000 left → +1015 ms).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/app/pages/session/SessionPage.test.tsx src/app/pages/session/RestBlock.test.tsx`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): +1 MIN writes a rest_change; the countdown redraws just after the turn`

### Task 15: Web: show the server's state with the page's pending taps on top

**Files:**
- Modify: `server/web/src/api/stream.ts` (`?live=1`; parse `live`), `model/localStore.ts` and `model/outbox.ts` (the
  newest confirmed `change_no` in the shared `meta` store, written in the same transaction as `removePending`; reset on
  a new `db_id`), `model/ReplicaProvider.tsx` (holds the last `live` message; `useShownLiveState()`),
  `app/pages/session/useSessionModel.ts` (rest, session to join and `endsAt` from the shown state; taps act on it),
  `app/useRunningSession.ts` (the session pill from the shown state), `docs/features/web-session.md`,
  `docs/features/web-app.md`
- Test: `model/outbox.test.ts`, `model/ReplicaProvider.test.tsx`, `app/pages/session/SessionPage.test.tsx`

**Interfaces:**
- Consumes: Task 13.
- Produces: `export function useShownLiveState(): { session: LiveState['session']; online: boolean }` — online (stream
  open, a `live` message of the replica's `db_id`): the `live` state with, on top, the shared outbox's pending writes
  and the replica's records whose `change_no` is above the last `live` `change_no` (confirmed writes the `live`
  message does not cover yet; spec "Devices", the two count changes included);
  offline: `liveStateOf(snapshot, serverNow())`. `outbox.confirmedChangeNo(): Promise<number>` and a subscription.

- [ ] **Step 1: Failing tests:** `the stream asks for live and parses a live message`; `the confirmed change number is
  shared by two tabs` (two outbox instances on one fake IndexedDB: one sends the other's write, both read the number);
  `shown state: the live state online, the page's own offline`; `a live message of another db_id is ignored`;
  `LOG SET right after a live message, before its pull, shows the new set's rest without flashing back` (Review
  Focus 2); `two taps within 200 ms (LOG SET, then +1 MIN) never flash back` (the second write confirmed before the
  `live` message that covers it); `a pending undo of a set that is not the last set lowers next's set_no`; `a pending
  set earlier than the last set raises it`; `a set of the live session's routine joins the canonical session; another routine starts its own` (Review
  Focus 1); `the countdown follows a live message from the board without a pull`; `the pill ends at endsAt by server
  time`.
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/outbox.test.ts src/model/ReplicaProvider.test.tsx src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check` and `npx playwright test -c e2e/playwright.config.ts e2e/session.spec.ts`.
- [ ] **Step 5: Commit** `feat(web): the session page shows the server's live state with its own taps on top`

### Task 16: Web: the session page follows a later set logged elsewhere

**Files:**
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (enqueued ids; `lastSeen`; the effect),
  `docs/features/web-session.md`
- Test: `app/pages/session/SessionPage.test.tsx`

- [ ] **Step 1: Failing tests:** `a later set logged on the board moves the selection to next` (typed weight of A kept);
  `a set logged in another tab of this browser moves it too`; `an undo here does not move it`; `the first load does
  not`; `a reload does not`; `a set logged here keeps the page's own rule` (F10 and `keptByUndo` hold).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.** `write()` adds each enqueued id to a `useRef<Set<string>>`; `lastSeen` holds
  (`loggedAtMs`, id) of the shown `lastSet`, seeded on the first render with `ready`, without moving; when the shown
  `lastSet` is later and not enqueued by this page: `setTappedId(next.exerciseId)`, `setKeptByUndo(false)`; `lastSeen`
  takes any later one.
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): a set logged on another device moves the session page to what comes next`

---

After all tasks: the orchestrator runs the heavy merge check (host suite, server suite, web e2e, sim shots) through the
shared test queue. Deploy: server and web first, then flash the board. Then the owner's walk (spec "Testing").
