# Shared live state Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

> **Base:** start the whole branch from `main` **after `fix-session-offline` has merged** (it changes the web session
> code and also `session_controller.cpp/.h` and `app_controller.cpp`, which board Tasks 8 and 9 edit). Check the
> spec's line references for `restOf` and `restEndMs` against the merged code before Task 10.

**Goal:** The server decides the running session's live state (session, rest, next exercise and set) from the records,
settles conflicts, and pushes it to every open device at once; devices show it, their own tap shows at once as a
provisional state, and the board keeps working offline.

**Architecture:** `+1 MIN` becomes an insert-only `rest_change` record. A new server slice, `live_session`, decides the
live state from the records by rules L1–L7 and publishes it; streams opened with `?live=1` get it as a `live` message.
The board and the web compute the same rules for their own taps and offline, pinned by one fixture run on all three
sides, and show the server's state when caught up.

**Tech Stack:** Rust / axum / tokio (server), C++20 host tests with doctest (board), TypeScript / React / vitest (web).

**Spec:** `docs/superpowers/specs/2026-12-30-shared-live-state-design.md`

## Global Constraints

- Never lose a logged set; nothing deletes journal or outbox records the server hasn't confirmed (P1, Y3).
- Y12: nothing on the board waits for the server; offline it computes the state from its own journal and clock.
- One owner per table: server `records`; `live_session` owns no table and writes nothing; board
  `history::TrainingStore`; web outbox.
- New terms go into `docs/GLOSSARY.md` first (Task 1): "Rest change", "Live session state", "Twin session",
  "Canonical session"; "Rest end" replaced. No new words on any screen.
- Board pushes keep skipping content checks (OWNER-NOTES 2026-12-30).
- `rest_change` data: `session_id`, `set_id` (32 lowercase hex), `add_ms` (whole number 1000–600000); `+1 MIN` adds
  `60000`. Nobody writes `session.rest`; it is read as `legacy`.
- Rules L1–L7 exactly as in the spec ("The live session state and the rules that decide it").
- `live` message: only on streams opened with `?live=1`; at open and on each change of the decided state; latest only,
  ≤ 1 per 200 ms; ≤ 1 KiB.
- Shown state: the server's when the stream is open, a `live` message has come, no own write is unconfirmed, and its
  `change_no` ≥ the device's confirmed change number; else the device's own.
- Board clock: the lowest round trip of the last 5 server samples; step at ≥ 50 ms off when that round trip ≤ 300 ms.
  Board push 200 ms after an own write. Both redraw 15 ms after the turn of the second.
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

1. Two sessions of one routine started at once must show as one live session on every device, and the next set from
   either device must join the canonical one: `twin_cases` (Task 1), Task 3, Tasks 8 and 12.
2. A device that just tapped must not flash back to the server's older state before its write is confirmed: Task 8
   (board) and Task 12 (web) tests on the shown-state rule.
3. An offline board that comes back with a newer set must move every device's rest, and one with an older set must
   snap to the server's: Task 8 test.
4. `+1 MIN` during a board write writes exactly one `rest_change`, none if another set came first: Task 6.
5. Only slow server replies (round trip > 300 ms) never step the board's clock: Task 7.

---

### Task 1: Glossary, protocol and the shared fixture

**Files:**
- Modify: `docs/GLOSSARY.md` (the four new terms; "Rest end" replaced by L3 in words)
- Modify: `protocol/README.md` (kind `rest_change` with its content and logged-record rules; the `session` row's
  `rest`: read only; "Changes channel": `?live=1` and the `live` message with its fields; "Push": the reply's
  `change_no`; a "Deploy order" line)
- Modify: `protocol/fixtures/push-response.json` (add `change_no`)
- Create: `protocol/fixtures/live-state.json`

**Interfaces:**
- Produces the fixture (read by Tasks 3, 5, 9, 10, 13). Every case is one self-contained world:

```json
{
  "end_cases":     [{"name","rest_s","sets":[{"id","logged_at_ms","hidden"}],"legacy":null,
                     "changes":[{"id","changed_at_ms","session_id","set_id","add_ms","hidden"}],"end_ms"}],
  "order_cases":   [{"name","sets":[{"id","logged_at_ms"}],"last_id"}],
  "next_cases":    [{"name","rows":[{"exercise_id","done","sets","hidden"}],"last_exercise_id","next"}],
  "twin_cases":    [{"name","gap_min","sessions":[{"id","routine_id","started_at_ms","last_set_ms"}],
                     "running_id","canonical_id","twins":[]}],
  "readout_cases": [{"name","end_ms","total_s","now_ms","shown","over","seconds","permille"}]
}
```

  `end_cases`: all sets of one session and one exercise; `L` = the last visible set by L2; `legacy` null or
  `{"set_id","ends_at_ms"}`; `changes` with one `id` are versions (higher `changed_at_ms` wins).

- [ ] **Step 1: Glossary rows.** "Rest change" (one `+1 MIN` as its own record; `set_id` decides; never changed);
  "Live session state" (the running session as the server decides it: session, rest, next; pushed as `live`);
  "Twin session" (another session of the same routine whose span overlaps the running one, L1); "Canonical session"
  (the earliest started of a twin group, tie lower id; what devices join).
- [ ] **Step 2: Protocol sections** with the field rules, the `live` message fields of the spec, the opt-in and limits,
  the reply's `change_no`, the deploy order and its known limits.
- [ ] **Step 3: Fixture cases**, exactly the spec's list ("The fixture"), with ends given from the set's time
  (one set at 1797872520000, `rest_s` 90 unless said).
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

### Task 3: Server: the `live_session` slice decides

**Files:**
- Create: `server/src/slices/live_session/mod.rs` (`LiveSession`, the task), `model.rs` (`LiveState`, `decide`)
- Modify: `server/src/slices/mod.rs` (build it in `Slices`, start its task), `server/tests/slice_boundaries.rs` (it
  reaches records only through `Records`)
- Test: `server/src/slices/live_session/tests.rs`

**Interfaces:**
- Produces:

```rust
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct LiveState { pub change_no: i64, pub session: Option<LiveSessionView> }
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct LiveSessionView {
    pub id: String, pub twins: Vec<String>, pub routine_id: Option<String>, pub variant: Option<i64>,
    pub started_at_ms: i64, pub ends_at_ms: i64, pub last_set: LastSet,
    pub rest: Option<RestView>, pub next: Option<NextView>,
}
pub struct LastSet { pub id: String, pub exercise_id: String, pub logged_at_ms: i64 }
pub struct RestView { pub set_id: String, pub ends_at_ms: i64, pub total_ms: i64 }
pub struct NextView { pub exercise_id: String, pub set_no: i64 }
/// Pure: L1–L7 over the records at `now_ms`.
pub fn decide(records: &[PulledRecord], change_no: i64, now_ms: i64) -> LiveState;
impl LiveSession {
    pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Arc<LiveSession>;
    pub fn start(self: &Arc<Self>);                       // the task: decide on each change, and at ends_at_ms
    pub fn subscribe(&self) -> watch::Receiver<Arc<LiveState>>;
}
```

  Counted sets and sessions follow the existing "Counted" rule (as `stats` reads it).

- [ ] **Step 1: Failing tests**
  - `fixture_end_cases`, `fixture_order_cases`, `fixture_next_cases`, `fixture_twin_cases`: each case of
    `protocol/fixtures/live-state.json` (read as `tests/protocol_fixtures.rs` reads its files) built into records and
    checked through `decide`.
  - `two_sets_at_once_the_later_runs_the_rest` (L2), `two_plus_one_min_at_once_add_two_minutes` (L4),
    `the_session_ends_after_the_gap` (L7: `session` None at `ends_at_ms`), `no_session_without_a_counted_set`.
  - `the_task_publishes_on_a_change_and_at_the_end` (tokio test-util time): a stored set → a new state with its rest;
    advancing past `ends_at_ms` → `session` None, without any write.
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test live_session`
- [ ] **Step 3: Implement.** The task reads `records.all_of_kinds(["set","session","rest_change","routine","exercise",
  "settings"])` on each new change number, calls `decide`, and sends only when the result differs; it sleeps until the
  running session's `ends_at_ms` when there is one.
- [ ] **Step 4: Run, expect PASS:** `cd server && cargo test live_session && cargo test --test slice_boundaries`
- [ ] **Step 5: Commit** `feat(server): the live_session slice decides the running session's live state`

### Task 4: Server: the `live` message and the push reply's change number

**Files:**
- Modify: `server/src/api/stream.rs` (`?live=1`; send at open and on change, latest only, ≤ 1 per 200 ms)
- Modify: `server/src/protocol.rs` (`PushResponse.change_no: i64`), `server/src/slices/records/mod.rs` (`push` fills
  it with the newest change number after the commit)
- Test: `server/tests/stream.rs`, `server/tests/sync_api.rs`, `server/tests/protocol_fixtures.rs`

- [ ] **Step 1: Failing tests**
  - `stream_with_live_gets_the_state_at_open_and_on_a_set` (web and device streams);
  - `stream_without_live_gets_no_live_message` (an older board or tab);
  - `live_messages_are_at_most_one_per_200_ms_and_the_latest`;
  - `a_live_message_is_at_most_1_kib` (two twins, all fields);
  - `push_reply_carries_the_newest_change_no`; the push-response fixture parses with it.
- [ ] **Step 2: Run, expect FAIL:** `cd server && cargo test --test stream --test sync_api --test protocol_fixtures`
- [ ] **Step 3: Implement.** In `serve`, a second `watch` receiver from `live_session.subscribe()` when the query asks;
  its own `due`/`next_send` pair beside the `changes` one; the text is `{"type":"live","server_time_ms":T,…}` with
  `LiveState` serialised.
- [ ] **Step 4: Run, expect PASS** with the same command.
- [ ] **Step 5: Commit** `feat(server): streams opened with ?live=1 get the decided live state; push replies carry change_no`

### Task 5: Board model: `rest_change` and the rules L1–L7

**Files:**
- Modify: `firmware/components/journal/include/journal/model/record.h`, `src/model/record.cpp`
  (`RecordKind::rest_change`)
- Modify: `firmware/components/session/include/session/model/session.h`, `session_record.h/.cpp` (`RestChange`),
  `rest_timer.h/.cpp` (`get_rest_end_ms`), `session_rules.h/.cpp` (`find_next_exercise`, `find_twins`)
- Modify: `firmware/components/history/include/history/model/training_state.h`, `src/service/training_store.cpp`
  (`rest_changes` by `set_id`; `is_logged_before` by id)
- Create: `firmware/components/app/include/app/model/live_state.h`, `app/src/model/live_state.cpp`
  (`compute_live_state`, replacing `find_running_rest`'s body; `running_rest.h` keeps its name as a thin view)
- Test: `firmware/tests/host/session/*_test.cpp`, `firmware/tests/host/history/training_store_test.cpp`, new
  `firmware/tests/host/app/live_state_test.cpp`

**Interfaces:**
- Produces:

```cpp
namespace session {
struct RestChange { journal::RecordId id, session_id, set_id; int32_t add_ms = 0; bool is_hidden = false; };
int64_t get_rest_end_ms(const std::optional<RestEnd>& legacy, std::span<const RestChange> changes,
                        const LoggedSet& last, int32_t rest_s);
struct NextRow { journal::RecordId exercise_id; int32_t done = 0; int32_t sets = 0; bool is_hidden = false; };
std::optional<journal::RecordId> find_next_exercise(std::span<const NextRow> rows, const journal::RecordId& last_exercise_id);
}
namespace app {
struct LiveState {           // the spec's fields; also what a parsed `live` message becomes (Task 8)
  int64_t change_no = 0;
  struct Session { journal::RecordId id; std::vector<journal::RecordId> twins; std::optional<journal::RecordId> routine_id;
                   int32_t variant_index = -1; int64_t started_at_ms = 0, ends_at_ms = 0;
                   journal::RecordId last_set_id, last_exercise_id; int64_t last_logged_at_ms = 0;
                   std::optional<std::pair<journal::RecordId, int64_t>> rest;  // set id, ends_at_ms
                   int64_t rest_total_ms = 0;
                   std::optional<journal::RecordId> next_exercise_id; int32_t next_set_no = 0; };
  std::optional<Session> session;
};
LiveState compute_live_state(const history::TrainingState& state, int64_t now_ms);  // L1–L7, as the server
}
// TrainingState: std::map<journal::RecordId, std::vector<session::RestChange>> rest_changes;  (by set_id)
//                std::span<const session::RestChange> find_rest_changes(const journal::RecordId& set_id) const;
```

  `add_rest_step` keeps compiling against the new `get_rest_end_ms` until Task 6 removes it (review M1).

- [ ] **Step 1: Failing tests:** `TEST_CASE("live state: the protocol fixture's <end|order|next|twin> cases")`
  through `compute_live_state` on a store-built `TrainingState`; `TEST_CASE("rest timer: the protocol fixture's readout
  cases")`; `TEST_CASE("session record: a rest change round-trips")`; `TEST_CASE("training store: a newer hidden
  version of a rest change replaces it")`.
- [ ] **Step 2: Run, expect FAIL:** board check with `-tc='live state*,rest timer*,*rest change*'`
- [ ] **Step 3: Implement**; `find_running_rest`, `RestAlarmWatch` and `SessionController::get_rest_end_ms` read from
  `compute_live_state` (one path).
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*,session*,running rest*'` and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): rest_change records and the live state rules, as the server decides them`

### Task 6: Board: `+1 MIN` writes a rest change

**Files:**
- Modify: `history/.../training_store.h/.cpp` (`add_rest_change`; `set_session_rest` removed), `session/.../rest_timer.h/.cpp`
  (`add_rest_step` removed), `app/src/service/rest_minute.cpp`, `app/include/app/service/rest_minute.h`,
  `docs/features/session.md`
- Test: `firmware/tests/host/history/training_store_test.cpp`, `app/session_controller_test.cpp` (its `add_rest_step`
  use goes), `app/rest_alarm_watch_test.cpp`

**Interfaces:**
- Produces: `void TrainingStore::add_rest_change(const journal::RecordId& session_id, const journal::RecordId& set_id,
  int32_t add_ms, journal::RecordTime now, Done on_done);` (own record, new id, `AppendKind::set`).

- [ ] **Step 1: Failing tests:** `"session: +1 MIN writes one rest change and no session version"` (readout +60 s);
  `"session: +1 MIN during a write is written once when it ends, and dropped after another set"` (Review Focus 4);
  `"rest alarm watch: a pulled rest change moves the end"`.
- [ ] **Step 2: Run, expect FAIL:** `-tc='session:*,rest alarm watch*,training store*'`
- [ ] **Step 3: Implement**; `RestMinute::write` calls `add_rest_change(…, session::kRestStepS * 1000, …)`.
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*'`.
- [ ] **Step 5: Commit** `feat(firmware): +1 MIN writes a rest_change`

### Task 7: Board: clock filter, push delay, the second's turn

**Files:**
- Modify: `firmware/components/local_time/include/local_time/service/clock_service.h`, `src/service/clock_service.cpp`;
  `firmware/components/sync/include/sync/model/sync_rules.h` (`kOwnWritePushMs` 200); `session/.../rest_timer.h/.cpp`
  (`get_rest_tick_ms`); `app/src/ui/session_controller.cpp` (`post_tick`); `docs/features/sync.md`; GLOSSARY "Sync
  cycle" ("200 ms after the device writes its own records")
- Test: `firmware/tests/host/local_time/clock_service_test.cpp`, the `firmware/tests/host/sync/` case that expects the
  push at 1000 ms, `session/rest_timer_test.cpp`

**Interfaces:**
- Produces: `uint32_t session::get_rest_tick_ms(int64_t ends_at_ms, int64_t now_ms);` →
  `(((end − now) % 1000 + 1000) % 1000 || 1000) + 15`. `clock_service.cpp`: `kServerSamplesKept = 5`,
  `kMaxServerRoundTripMs = 300`, `kMinServerOffsetMs = 50`.

- [ ] **Step 1: Failing tests:** `"clock: the server's best sample sets a clock 120 ms off"` (round trips 200, 40, 150;
  the 40 ms one used, carried by uptime); `"clock: a clock 40 ms off the best sample is left alone"`; `"clock: only
  slow server samples set nothing"` (five at 500 ms, 2 s off; Review Focus 5); `"clock: the best of the last five, not
  of all"`; SNTP still 1000 ms; `"rest tick: waits until just after the turn of the second"` (61 250 → 265; 61 000 →
  1015; −1 300 → 715); the push expected at 200 ms.
- [ ] **Step 2: Run, expect FAIL:** `-tc='clock*,rest tick*,sync*'`
- [ ] **Step 3: Implement.** The SNTP bound and server-proof checks stay, on each sample; a new server database clears
  the ring; `offer_time` uses 50 ms for `ClockSetBy::workout_server`, 1000 ms for the rest.
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit** `feat(firmware): board clock within 50 ms of the server, push in 200 ms, tick on the second`

### Task 8: Board: take the server's live state

**Files:**
- Modify: `firmware/components/sync/include/sync/model/changes_message.h`, `src/model/changes_message.cpp`
  (`parse_live_message`, ≤ 1024 bytes), `sync/include/sync/service/changes_channel.h`, `src/service/changes_channel.cpp`
  (the URL asks `?live=1`; a `live` message goes to `on_live`), `sync/src/service/sync_service.cpp` and
  `sync/include/sync/model/sync_wire.h` (the push reply's `change_no` kept as the confirmed change number)
- Create: `firmware/components/app/include/app/service/shown_live_state.h`, `app/src/service/shown_live_state.cpp`
- Modify: `firmware/components/app/src/ui/app_controller.cpp` (wires it; `RestAlarmWatch`, HOME and the session screen
  read the shown state), `app/src/ui/session_controller.cpp` (`log_set` joins the shown session's id), `docs/features/sync.md`,
  `docs/features/session.md`
- Test: `firmware/tests/host/sync/changes_channel_test.cpp`, new `firmware/tests/host/app/shown_live_state_test.cpp`,
  `app/session_controller_test.cpp`

**Interfaces:**
- Consumes: Task 5's `app::LiveState`, `compute_live_state`.
- Produces:

```cpp
namespace server_sync { std::optional<app::LiveState> parse_live_message(std::string_view text); }
namespace app {
class ShownLiveState {        // main loop only
 public:
  void on_live(LiveState server);                   // a `live` message
  void on_channel(bool is_open);                    // dropped: the server's state no longer counts
  void on_confirmed(int64_t change_no, bool is_outbox_empty);
  // The server's state when caught up (spec "Devices"), else compute_live_state(state, now_ms).
  const LiveState& get(const history::TrainingState& state, int64_t now_ms);
  bool is_server() const;
  std::function<void()> on_changed;                 // the shown state may have changed: redraw
};
}
```

  (`parse_live_message` lives in `sync` but `app::LiveState` in `app`: if the purity check forbids that direction,
  move `LiveState` to `session/model/live_state.h` and keep `compute_live_state` in `app`.)

- [ ] **Step 1: Failing tests**
  - `"changes channel: asks for live and hands a live message on"`; `"… a live message over 1 KiB is dropped"`.
  - `"shown live state: the server's when caught up"`; `"… its own right after a tap, until the push is confirmed and
    a live message has caught up"` (Review Focus 2); `"… its own when the channel drops"`.
  - `"shown live state: an offline board's newer set moves the server's rest; with an older set the board snaps to
    the server's"` (Review Focus 3, through a fake push and a `live` message).
  - `"session: a set logged while online joins the canonical session"` (Review Focus 1).
- [ ] **Step 2: Run, expect FAIL:** `-tc='changes channel*,shown live state*,session:*'`
- [ ] **Step 3: Implement**; `on_changed` posts the same redraw as `post_training_change(0)`.
- [ ] **Step 4: Run, expect PASS**, then `-tc='*rest*,app*,sync*'` and `check_purity.py`.
- [ ] **Step 5: Commit** `feat(firmware): the board shows the server's live state when caught up, its own otherwise`

### Task 9: Board: the session screen follows

**Files:**
- Modify: `firmware/components/app/src/ui/session_controller.h/.cpp` (`refresh()`, `is_variant_write_pending_`,
  `last_seen_`), `app/src/ui/app_controller.cpp` (`apply_training_change` and `ShownLiveState::on_changed` call
  `session_->refresh()`), `docs/features/session.md`
- Test: `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces: `void SessionController::refresh();` — takes the shown state's variant unless `is_variant_write_pending_`;
  moves the selection by the rule below; refreshes the media bar; `update()`.

- [ ] **Step 1: Failing tests:** `"session: a pulled set shows without a tap, with no rest showing"`; `"session: the
  shown variant switches the open screen"`; `"… not during an own variant write"`; `"session: a later set from
  another device moves the selection to next"` (A shown; B 2 of 3 → B; B done → the first open row); `"… also on an
  exercise with rest 0"`; `"session: an undo here does not move the selection"`; `"session: opening does not move
  it"`; `"session: an own set leaves it"`; typed values stay after a move.
- [ ] **Step 2: Run, expect FAIL:** `-tc='session:*'`
- [ ] **Step 3: Implement.** `last_seen_` = (`last_logged_at_ms`, `last_set_id`) of the shown state, seeded in `open()`
  without moving; in `refresh()`, a later last set that is pulled (`seq == 0` in the store, or not in it yet) sets
  `selected_` to `next_exercise_id` when there is one; `last_seen_` takes any later one.
- [ ] **Step 4: Run, expect PASS** with `-tc='session:*,app*'`.
- [ ] **Step 5: Commit** `feat(firmware): the session screen follows the shown state: redraw, variant, next exercise`

### Task 10: Web model: rest changes and the rules

**Files:**
- Modify: `server/web/src/model/records.ts` (`RestChange`, `parseRecord`), `model/replica.ts` (`Snapshot.restChanges`),
  `model/session.ts` (`restEndMs`, `setsOf` by id, `restOf`, `nextExerciseId`, `twinsOf`, `liveStateOf`),
  `app/pages/session/useSessionModel.ts` (callers)
- Test: `server/web/src/model/session.test.ts`, `model/records.test.ts`

**Interfaces:**
- Produces:

```ts
export interface RestChange extends Base { sessionId: string; setId: string; addMs: number }
export interface LiveState {               // the `live` message's shape, camel-cased (Task 12 parses into it)
  changeNo: number;
  session: null | { id: string; twins: string[]; routineId: string | null; variant: number | null;
    startedAtMs: number; endsAtMs: number; lastSet: { id: string; exerciseId: string; loggedAtMs: number };
    rest: null | { setId: string; endsAtMs: number; totalMs: number };
    next: null | { exerciseId: string; setNo: number } };
}
export function liveStateOf(s: Snapshot, nowMs: number): LiveState;   // L1–L7, as the server
export function restEndMs(session: Session, last: LoggedSet, restS: number, changes: RestChange[]): number;
export function restOf(s: Snapshot, routine: Routine | null, variantIndex: number, exerciseId: string): number;
export function nextExerciseId(rows: Array<{exerciseId: string; done: number; sets: number; hidden: boolean}>,
                               lastExerciseId: string): string | null;
```

- [ ] **Step 1: Failing tests:** `live state: the protocol fixture's <end|order|next|twin> cases` through `liveStateOf`
  (fixture at `resolve(process.cwd(), '../../protocol/fixtures/live-state.json')`); `rest view: the readout cases`;
  `restOf: a hidden exercise keeps its routine entry's rest`; `parseRecord: a rest_change` (and null without `add_ms`).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/session.test.ts src/model/records.test.ts`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): rest_change records and the live state rules, as the server decides them`

### Task 11: Web: `+1 MIN` writes a rest change; redraw after the turn

**Files:**
- Modify: `server/web/src/model/localStore.ts` and `model/session.ts` (kind `'rest_change'`),
  `app/pages/session/useSessionModel.ts` (`addRestMinute`), `app/pages/session/RestBlock.tsx` (`(untilTurn || 1000) + 15`),
  `docs/features/web-session.md` (drop the stale 6d-6 limit; the deploy-order limit)
- Test: `app/pages/session/SessionPage.test.tsx`, `app/pages/session/RestBlock.test.tsx`

**Interfaces:**
- Produces: `addRestMinute()` enqueues one write `{id: newId(), kind: 'rest_change', patch: {session_id, set_id:
  rest.setId, add_ms: 60000}}`; no session write.

- [ ] **Step 1: Failing tests:** `+1 MIN enqueues one rest change and no session write`; `+1 MIN offline shows at
  once`; `a pulled rest change moves the readout`; `RestBlock redraws 15 ms after the turn` (61 000 left → +1015 ms).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/app/pages/session/SessionPage.test.tsx src/app/pages/session/RestBlock.test.tsx`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): +1 MIN writes a rest_change; the countdown redraws just after the turn`

### Task 12: Web: take the server's live state

**Files:**
- Modify: `server/web/src/api/stream.ts` (`?live=1`; parse `live`), `model/ReplicaProvider.tsx` (holds the last
  `live` message; `useShownLiveState()`), `model/outbox.ts` (the newest confirmed `change_no`),
  `app/pages/session/useSessionModel.ts` (rest, session to join and `ends_at` from the shown state),
  `app/useRunningSession.ts` (the session pill from the shown state), `docs/features/web-session.md`,
  `docs/features/web-app.md`
- Test: `api/stream.test.ts` (or the existing stream tests), `model/ReplicaProvider.test.tsx`,
  `app/pages/session/SessionPage.test.tsx`

**Interfaces:**
- Consumes: Task 10's `LiveState`, `liveStateOf`.
- Produces: `export function useShownLiveState(): { state: LiveState; fromServer: boolean }` — the server's when the
  stream is open, a `live` message has come, the web outbox is empty and its `changeNo` ≥ the newest confirmed one;
  else `liveStateOf(snapshot, serverNow())`.

- [ ] **Step 1: Failing tests:** `the stream asks for live and parses a live message`; `shown state: the server's when
  caught up`; `… the page's own after LOG SET until confirmed and caught up` (Review Focus 2); `… its own when the
  stream drops`; `a set logged while the server's state names a canonical session joins it` (Review Focus 1);
  `the countdown follows a live message from the board without a pull`.
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/model/ReplicaProvider.test.tsx src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS**, then `npm run check` and `npx playwright test -c e2e/playwright.config.ts e2e/session.spec.ts`.
- [ ] **Step 5: Commit** `feat(web): the session page shows the server's live state when caught up, its own otherwise`

### Task 13: Web: the session page follows a later set logged elsewhere

**Files:**
- Modify: `server/web/src/app/pages/session/useSessionModel.ts` (enqueued ids; `lastSeen`; the effect),
  `docs/features/web-session.md`
- Test: `app/pages/session/SessionPage.test.tsx`

- [ ] **Step 1: Failing tests:** `a later set logged on the board moves the selection to next` (typed weight of A kept);
  `an undo here does not move it`; `the first load does not`; `a reload does not`; `a set logged here keeps the
  page's own rule` (F10 and `keptByUndo` hold).
- [ ] **Step 2: Run, expect FAIL:** `cd server/web && TZ=Europe/Stockholm npx vitest run src/app/pages/session/SessionPage.test.tsx`
- [ ] **Step 3: Implement.** `write()` adds each enqueued id to a `useRef<Set<string>>`; `lastSeen` holds
  (`loggedAtMs`, id) of the shown state's `lastSet`, seeded on the first render with `ready`, without moving; when the
  shown `lastSet` is later and not enqueued here: `setTappedId(next.exerciseId)`, `setKeptByUndo(false)`; `lastSeen`
  takes any later one.
- [ ] **Step 4: Run, expect PASS**, then `npm run check`.
- [ ] **Step 5: Commit** `feat(web): a set logged on another device moves the session page to what comes next`

---

After all tasks: the orchestrator runs the heavy merge check (host suite, server suite, web e2e, sim shots) through the
shared test queue. Deploy: server and web first, then flash the board. Then the owner's walk (spec "Testing").
