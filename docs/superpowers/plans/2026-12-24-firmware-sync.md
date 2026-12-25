# Firmware sync (plan 4) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The device side of syncing with `workoutd`: pairing from Settings, pushing the journal's outbox, pulling the
web app's changes, the sync state in the status bar and Settings, plus the small server change that lets a device
notice a restored backup (`db_id`).

**Architecture:** The journal gets sync marks in `meta.json` (ack, pull cursor, database id, id counter), an outbox
read and a pulled-append kind, all run on the journal task through `JournalWriter`. A new `sync` slice (C++ namespace
`server_sync`) holds the pure wire codec and reply rules (`model/`), the `SyncService` that runs one cycle at a time
over `shared::HttpClient` (`service/`), and the Server, Pairing and Address pages (`ui/`). `demo::DemoSyncServer`
answers like `workoutd` in memory, for the host tests and the simulator.

**Tech Stack:** ESP-IDF 5.5.1, C++23, LVGL 9.2.2, doctest, SDL2 sim; server: Rust (axum, rusqlite), `cargo test`.

**Spec:** `docs/superpowers/specs/2026-12-24-workout-app-design.md` ("Sync", "Settled after the builder check"),
`docs/REQUIREMENTS.md` (P1, Y3, Y5, Y6), the Contract `protocol/README.md` + `protocol/fixtures/`, `docs/GLOSSARY.md`,
`docs/DESIGN-LANGUAGE.md` ("Settings rows", "Close or back", "Keyboard"), the mockups
`docs/mockups/project/{Pairing,Settings,Keyboard}.dc.html` (markup and script values; never open a browser). Carried
items: `docs/RESUME.md` ("Carry into plan 4"), `docs/superpowers/plans/2026-12-24-server-core-final-review.md`
("Plan 4"), `docs/superpowers/plans/2026-12-24-firmware-domain-final-review.md` ("Plan 4 (sync)").

## Global Constraints

- Every Global Constraint of plans 1, 3a, 3b and 3c stands (read 3c's section first: records are the protocol's
  envelope, times in ms, grams, views and controllers, pure view headers, `check_roles.py`, dark and light shots,
  GLOSSARY first, every screen word from `firmware/components/copy/include/copy/copy_table.inc`).
- Branch `firmware-sync`, made from `main` after plan 3c (`2026-12-24-firmware-screens.md`) is merged; when done and
  reviewed: merge to `main` and push.
- Commands, from the repo root: `firmware/tools/test-host.sh` (ends with doctest's `Status: SUCCESS!`),
  `firmware/tools/sim.sh shots` and `SIM_LIGHT=1 firmware/tools/sim.sh shots` (each "0 failed"),
  `firmware/tools/device.sh build`; server: `cargo test --locked`, `cargo clippy --locked --all-targets -- -D warnings`,
  `cargo fmt --check` (in `server/`). The board only in Task 13. Never open a browser.
- **Never lose or duplicate a set (P1, Y3):** nothing deletes or rewrites a confirmed journal line; the ack moves only
  after a 2xx reply to the batch it acks, or past the one record a 422 `invalid_record` names at index 0 (Task 7's
  ruling: that record stays in the journal, counted and logged); an outbox read that couldn't read a file moves
  nothing; the pull cursor moves only after the page's records are on flash; a resend or re-pull is harmless
  because both sides apply R9 (`journal::is_newer`). No sync step ever needs a journal record removed.
- **Threads:** the main loop never calls `journal::Journal`'s methods once the worker exists; sync reads and writes the
  journal only through `journal::JournalWriter`. HTTP `on_reply` runs on the HTTP worker: it may only parse and then
  `Scheduler::post_job`. Every job and reply is guarded by a weak alive token and, for requests, an attempt number.
- **LVGL lifetime:** never add or remove an event callback on an object during its own event; never touch a deleted
  object (a reply that arrives after its page closed does nothing); copy callbacks before closing a layer or confirm;
  a page change caused by a tap (or by a sync callback the tap triggered) runs from a posted job, never inside the
  tap's own event.
- **Secrets:** the owner types the server address and pairing code on the device; the token lives only in NVS
  namespace `sync`, key `token`. No log line, event-log note, test name or commit holds a token, a pairing code, an
  `Authorization` header, a record's `data`, a password or a network name. Plain HTTP on the LAN by design (remote via
  Tailscale); an `https://` address is refused.
- **Journal reserves stand:** sets 16 KiB (`kSetReserveBytes`), edits 64 KiB (`kEditReserveBytes`); pulled records use
  the edit reserve.
- Names: C++ namespace `server_sync` for the `firmware/components/sync/` slice (POSIX declares a global `sync()`; a
  namespace `sync` collides with it). Include paths stay `sync/...`.
- Server rulings in force: no device → writer binding; plain HTTP; the pairing redeem order stays fail-closed.
- Sync sizes (Task 7 owns them): push batches ≤ 50 records, pull pages `limit=100`, pulled appends ≤ 25 records.

### Consumed from plan 3c (on `main` once 3c merges)

Plan 3c builds the Settings tab without a Server row ("rows for later plans' features … are left out"); this plan
adds that row and its pages, and duplicates nothing of 3c. Names as 3c's plan gives them; where main differs, use
main's and say so in the commit:
- `components/settings/` (`SettingsView`, `RowKind::link`, `fill_settings`, `update_settings`) and
  `components/app/src/ui/settings_controller.{h,cpp}`; the CONNECTIONS section (`settings_connections`) with its Wi-Fi
  row (`grep -rn settings_connections firmware/components` finds where the section is built).
- The Wi-Fi page (3c Task 3) as the pattern for a Settings sub-page: Pairing header, back → Settings, the controller
  that opens it.
- `history/model/stats.h` (`get_exercise_stats`, `StatsRange::all`, `ExerciseStats::points`) and
  `history/ui/stats_view.h` (`make_stats_view`, `ui_kit::PointChartSpec`, `shows_point_labels`).
- `sim::AppStart::keeps_stores`; copy `save` "Save" (3c's editors; add it if it is missing).

## Review Focus

1. **A reply lost after the server committed** (Wi-Fi drops mid-push, the board restarts before the ack is written):
   the batch goes again, the server stores each record once and bumps no change number, and the device's ack moves
   only after a reply it read. (Pinned: Task 9 `sync.lost_reply_resends_without_duplicates`,
   `sync.restart_before_the_ack_resends_harmlessly`.)
2. **A restart between a pulled append and the cursor write:** the same page comes again and writes no journal line.
   (Pinned: Task 9 `sync.restart_between_append_and_cursor_writes_nothing`.)
3. **A restored server backup:** the reply's `db_id` differs, the device sends its whole journal again and pulls from
   0; the server ends up with every own record and the journal gains no line. Restoring the same copy twice is noticed
   twice; a device that has only ever pulled notices too. (Pinned: Task 1 `restored_copy_gets_a_new_db_id_each_time`;
   Task 9 `sync.db_change_resends_and_repulls`, `sync.pull_only_device_notices_a_restore`.)
4. **LOG tapped while sync works:** outbox reads and mark writes never make the writer busy; only a pulled append (≤
   25 records) does, and LOG's busy path is the one 3b already has. (Pinned: Task 3
   `inline_writer.sync_jobs_do_not_make_it_busy`; Task 9 `sync.busy_store_retries_the_chunk`.)
5. **Secrets in logs:** after pairing, a push, a pull, a 401 and an unpair, no log line holds the token, the code,
   `Bearer` or a record's data. (Pinned: Task 9 `sync.logs_never_hold_the_token_or_code`.)

---

### Task 1: Server: `db_id`, restore and the Contract

**Files:**
- Modify: `server/src/store/mod.rs` (`db_id`, made in `Store::init`), `server/src/protocol.rs` (`PushResponse`,
  `ChangesResponse`), `server/src/api/sync.rs`, `server/src/store/backup.rs:113-139` (`backup_once`),
  `server/src/stats/exercises.rs:61-63` (`is_better`), `server/src/api/pairing.rs:45` (comment only),
  `protocol/fixtures/{push-response,changes-response}.json`, `protocol/README.md`, `server/README.md` ("Restore"),
  `docs/GLOSSARY.md`
- Test: `server/tests/{sync_api,backup,store_open,stats}.rs`

**Interfaces:**
- Produces: `pub fn db_id(c: &Connection) -> Result<String, StoreError>` (meta key `db_id`, `random_hex(16)` when
  absent, like `server_writer`); `PushResponse.db_id: String` and `ChangesResponse.db_id: String` (serialized
  `"db_id"`, after the existing fields); every `backup_once` copy carries **no** `db_id`, so each database opened from
  a copy makes its own in `Store::init`.

- [ ] **Step 1: Failing tests**

```rust
// tests/sync_api.rs
#[tokio::test]
async fn sync_and_changes_replies_carry_the_db_id() {
    let app = TestApp::new();
    let token = app.device_token("dev").await;
    let r = push(&app, &token, &fixture_push()).await;
    assert_eq!(r.status, 200);
    let db = r.json["db_id"].as_str().unwrap().to_string();
    assert_eq!(db.len(), 32);
    assert!(db.chars().all(|c| c.is_ascii_digit() || ('a'..='f').contains(&c)));
    let p = pull(&app, &Auth::Bearer(token), 0, None).await;
    assert_eq!(p.json["db_id"], db.as_str());
}
```

  - `store_open.rs` `db_id_survives_a_restart`: open a file store, read `db_id`, drop, open again: the same.
  - `backup.rs` `restored_copy_gets_a_new_db_id_each_time`: `backup_once` → the copy's `meta` has no `db_id` row (read
    with a plain `Connection::open`); `std::fs::copy` the copy to two new paths (two restores of one copy) and
    `Store::open` each: two 32-hex `db_id`s, different from each other and from the live one; the live one is
    unchanged.
  - `stats.rs` `min_logged_at_does_not_overflow`: with `tests/common`'s `rec`/`batch` helpers push one session and two
    sets of one exercise, same weight and reps, `logged_at_ms` `i64::MIN` and `0`; `GET
    /api/v1/stats/exercises/{id}?range=all&today=2026-12-24` → 200 (a debug test build panics on the overflow today).
  - `stats.rs` `month_bucket_reaches_121_points`: one session every Monday from 2016-06-06 to 2027-01-11 (one set
    each); `…/exercises/{id}?range=all&today=2027-01-17` → `bucket` `"month"`, 121 points, the first `day`
    `"2017-01-01"`, the last `"2027-01-01"` (520 weeks from Monday 2017-01-30 touch 121 calendar months).
  - The fixture round trip (`protocol_fixtures.rs`) fails until the fixtures gain `"db_id"`.
- [ ] **Step 2: Run** `cargo test --locked` (in `server/`) → the new tests FAIL (no `db_id`).
- [ ] **Step 3: Implement.** `db_id` in `Store::init` after the migrations; both replies read it under the same lock
  as the work (in `changes`, bind the guard once for `db_id` and `changes_since`). `backup_once`: after `VACUUM INTO`
  the `.tmp`, open it, `DELETE FROM meta WHERE key = 'db_id'`, drop the connection (the last close checkpoints, so no
  `-wal` stays beside the `.tmp`), then chmod and rename as today. `is_better`: compare `std::cmp::Reverse(a.logged_at_ms)` instead of
  `-a.logged_at_ms`. pairing.rs: a comment at `redeem` — "Fail closed: a wrong code counts before anything else; the
  5th voids the code (plan 2's ruling, kept by plan 4)". Fixtures: `"db_id":"db0000000000000000000000000000d1"` in
  both. Contract (`protocol/README.md`): the two replies gain `db_id` ("the database's random id; every backup copy
  gets a new one; a device that sees another id than the one it synced with sets its ack and its pull cursor to 0,
  sends its whole journal again and pulls from 0; an empty or missing `db_id` (a server before plan 4) changes
  nothing"); under "The record envelope" "`data` nests at most 16 levels (the device parses a pull page with cJSON's
  nesting limit of 32, the page's own levels included; plan 5's web app keeps to it)"; under "Push" what a device does with a record fault ("index 0: the device skips that record, keeps it in
  its journal and counts it as refused; index i > 0: it sends records `[0, i)` alone first"); under "Stats replies"
  "`bucket` `month` has at most 121 points"; under "Writer rules" "no device is bound to a writer id: a token may push
  any writer's records (one owner on a LAN; R9 decides every version)"; under "Seed data" "never change a seed record
  in place: add a new slug and hide the old record by a real edit". `server/README.md` "Restore": replace the "need a
  resync … plan 4 adds" paragraph with "Devices notice a restored copy by its `db_id` and send their journals again by
  themselves: a backup copy holds no `db_id`, so the server makes a new one when it opens it. A copy you made by hand
  (`data-before-restore`) keeps the old one: before copying it back in, run `sqlite3
  data-before-restore/workout.db \"DELETE FROM meta WHERE key = 'db_id'\"` on the Mac (macOS ships `sqlite3`)". GLOSSARY "Data and sync": **Database id** (`db_id`: the random id of a server's database,
  made new whenever the server opens a restored backup copy; a device that meets another one sends its journal again
  and pulls from 0. Not the writer id).
- [ ] **Step 4: Run** `cargo test --locked`, `cargo clippy --locked --all-targets -- -D warnings`, `cargo fmt --check`
  → all pass.
- [ ] **Step 5: Commit** `feat(server): db_id in sync replies, a new one per backup`.

Ruling (review: overturns "a new `db_id` written into every backup copy"): a backup copy holds no `db_id`; the server
makes one when it opens a database without one — why: an id written into the copy comes back unchanged when the same
copy is restored a second time, so devices that synced after the first restore keep their ack and never resend what
the second restore dropped (sets missing on the server for good); an id made at open is new on every restore, with no
manual step — cost if wrong: a backup file opened directly as a live database (never done; restore copies it) gets an
id written into it.
Ruling: no device → writer binding — why: a wiped journal legitimately makes a new writer under the same token, and
the server keeps no per-writer state, so a foreign writer can't lose data — cost if wrong: a stolen token can write as
another writer (it can write any record anyway).
Ruling: seed records are never changed in place (Contract text only) — cost if wrong: none until a seed changes.

### Task 2: Journal: sync marks, the outbox, pulled records

**Files:**
- Create: `firmware/components/journal/include/journal/model/sync_marks.h`, `src/model/sync_marks.cpp`
- Modify: `firmware/components/journal/include/journal/model/record.h` (`AppendKind::pulled`),
  `include/journal/model/record_line.h` + `src/model/record_line.cpp` (`encode_record_json`),
  `include/journal/service/journal.h` + `src/service/journal.cpp`, `docs/features/journal.md`, `docs/GLOSSARY.md`,
  `firmware/components/demo/include/demo/memory_journal_files.h` + `src/service/memory_journal_files.cpp`
  (`get_read_count()`: month-file `read_file` calls so far, a mutable counter)
- Test: `firmware/tests/host/journal/{journal_test,record_line_test}.cpp`

**Interfaces:**
- Produces:
  - `struct SyncMarks { uint64_t acked_seq = 0; std::string db_id; int64_t pull_cursor = 0; bool operator==(const
    SyncMarks&) const = default; };` (`db_id` empty: no server seen) and `bool is_db_id(std::string_view)` (0–64 of
    `0-9a-f`).
  - `enum class AppendKind { set, edit, pulled };` — pulled: each record keeps its `writer`, `seq` must be 0 (else
    `input_invalid`), the edit reserve applies, `last_seq` does not move.
  - `std::string encode_record_json(const Record&)`: the line's JSON without CRC and newline (`encode_record_line`
    uses it).
  - `Journal::get_sync_marks() const -> SyncMarks`; `Journal::write_sync_marks(const SyncMarks&) ->
    shared::Result<void>` (`unsupported` unless `ok`; `input_invalid` when `acked_seq > last_seq`, `pull_cursor < 0`
    or `!is_db_id(db_id)`); `Journal::read_outbox(uint64_t after_seq, size_t max_count) const ->
    shared::Result<std::vector<Record>>`: the journal writer's own records (writer == the journal's, `seq >
    after_seq`), the `max_count` with the smallest seq, in seq order. A month file it needs that can't be read fails
    the whole call (`storage_failed`), never a partial answer: the ack moves to the batch's last seq, so a skipped
    file's records would never be sent. A damaged line is skipped (it can never be read again).
  - `meta.json` stays `"v":1` and gains `"db"` (string), `"since"` (number), `"ids"` (the record-id counter at the
    write). Unknown or bad values read as empty / 0.

- [ ] **Step 1: Failing tests** (journal_test.cpp, its `open`/`make_set` helpers):
  - `journal.sync_marks_round_trip`: append 3 sets; `write_sync_marks({2, "db0000000000000000000000000000d1", 25})`;
    a new `Journal` on the same files opens with those marks; `meta.json` contains `"db":"db0…d1"`, `"since":25`,
    `"ids":3`.
  - `journal.marks_refuse_an_ack_past_the_last_seq` (ack 4 after 3 appends → `input_invalid`, meta unchanged);
    `journal.marks_on_a_read_only_journal_are_unsupported`.
  - `journal.meta_from_plan_3b_reads_as_no_server`: `{"v":1,"writer":"d1…d1","ack":0}` → marks `{0, "", 0}`;
    `journal.bad_db_id_reads_as_empty` (`"db":"XYZ"`).
  - `journal.id_counter_survives_a_damaged_last_line`: 3 sets (counters 1–3), `write_sync_marks`, change one byte of
    line 3's JSON (`replace_file` with the edited text) → reopened, `make_record_id()`'s last 8 bytes are 4, not 3.
  - `journal.next_seq_after_a_failed_append`: append ok (seq 1); with `set_failing_after(10)` the next append fails
    (and is cut back); the one after it gets seq 2.
  - `journal.outbox_is_own_records_in_seq_order`: seq 1 in December, seq 2 with a November time (lands in
    `2026-11.jl`), seq 3 in December → `read_outbox(0, 50)` seqs `{1, 2, 3}`; `read_outbox(1, 1)` → `{2}`;
    `read_outbox(3, 50)` → empty.
  - `journal.outbox_skips_a_damaged_line`: line of seq 2 damaged → `read_outbox(0, 50)` → `{1, 3}`.
  - `journal.outbox_fails_on_an_unreadable_file`: records in two months, `set_unreadable(true)` after the open →
    `read_outbox(0, 50)` is `storage_failed` (no partial list).
  - `journal.outbox_reads_only_the_files_it_needs`: 3 months of 10 records each (seqs 1–30 in month order) →
    `read_outbox(20, 5)` → seqs 21–25 and `get_read_count()` grew by 1 (the third month only).
  - `journal.pulled_records_leave_the_time_floor`: a pulled record with a time a year ahead → `get_newest_change_ms()`
    unchanged, also after a reopen.
  - `journal.pulled_append_keeps_writer_and_no_seq`: a record with writer `e5e5…e5`, seq 0 appended `pulled` → the
    line has that writer and no `"seq"`; `get_last_seq()` unchanged; `read_outbox(0, 50)` leaves it out; reopened it
    replays with writer `e5…`, seq 0; with free space − bytes < 64 KiB it is `storage_full`; seq 5 → `input_invalid`.
  - record_line_test `record_line.json_is_the_line_without_crc`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL (names missing).
- [ ] **Step 3: Implement.** `id_counter_` becomes `std::atomic<uint64_t>` (`make_record_id` runs on the main loop
  while the journal task writes meta); `open` sets it to the larger of the replayed counter and meta's `ids`.
  `write_meta` writes `{"v":1,"writer","ack","db","since","ids"}`. Keep `std::map<std::string, SeqRange>
  file_seqs_` (`struct SeqRange { uint64_t min = 0; uint64_t max = 0; }`: per month file, the smallest and largest own
  seq > 0 in it, from `open` and every append) so `read_outbox` skips files whose `max <= after_seq`, reads the others
  in order of `min`, keeps the `max_count` smallest seqs while it reads, and stops once it holds `max_count` and the
  next file's `min` is above the largest it kept — why: the first push after pairing a journal of months (or a
  `db_id` change) sends everything; with only a per-file max every batch would reread every later month on the
  journal task, holding up LOG's appends behind it. `newest_change_ms_` counts own records only (seq > 0), at open
  and in append: a pulled append doesn't move it — it is the floor for this device's approximate times
  (`app/model/record_time_source.cpp`), and a web record's clock must not push it (before plan 4 the journal held only
  own records, so nothing changes for a 3b journal). Docs:
  features/journal.md gains "Sync marks" (the keys, who writes them) and the double-fault case below; GLOSSARY
  "Data and sync": **Pull cursor** (the server change number a device has pulled up to, `since` in meta.json) and
  **Sync marks** (meta.json's acknowledged sequence number, pull cursor and database id, written together).
- [ ] **Step 4: Run** `firmware/tools/test-host.sh` → `Status: SUCCESS!`.
- [ ] **Step 5: Commit** `feat(journal): sync marks, the outbox read and pulled records`.

Ruling: meta.json keeps `"v":1` with optional new keys — why: a 3b journal must open without turning read-only —
cost if wrong: none found (review: a 3b firmware ignores the new keys and rewrites meta only when it has no writer;
if one ever drops them, the next run re-pulls from 0, which writes no line).
Ruling: `ids` is the record-id counter as it is at each marks write, not the largest acked id — why: it is at least
every acked id's counter and also covers ids sent but not yet acked; no record scan — cost if wrong: none (ids skip).
Ruling: dropping the oldest acknowledged month when the journal nearly fills stays unbuilt — why: 4 MB lasts about
10 years and the reserves refuse edits long before sets — cost if wrong: a full journal in a decade (carried in RESUME).
Ruling: a set duplicated by a failed append whose cut also failed (3b final review minor 4) gets no sync-time
dedupe; features/journal.md says so — why: two identical sets in a row are normal training, so no rule can tell the
copy from a real set — cost if wrong: after two flash faults in a row the owner undoes one set by hand.

### Task 3: JournalWriter: sync jobs on the journal task

**Files:**
- Modify: `firmware/components/journal/include/journal/port/journal_writer.h`,
  `include/journal/service/{writer_cache,inline_journal_writer}.h`, `src/service/{writer_cache,inline_journal_writer}.cpp`,
  `include/journal/adapter/worker_journal_writer.h`, `src/adapter/worker_journal_writer.cpp`, `README.md`
- Test: `firmware/tests/host/journal/inline_writer_test.cpp` (new)

**Interfaces:**
- Consumes: Task 2 (`SyncMarks`, `Journal::read_outbox`, `write_sync_marks`, `get_sync_marks`).
- Produces on `JournalWriter` (each `on_done` runs later as a main-loop job, in queue order with appends):
  - `virtual WriterId get_writer() const = 0;` `virtual SyncMarks get_sync_marks() const = 0;` (cached: as of the
    open/`refresh_status` or the last `write_sync_marks` whose `on_done` ran)
  - `virtual void read_outbox(uint64_t after_seq, size_t max_count, std::function<void(shared::Result<std::vector<Record>>)> on_done) = 0;`
  - `virtual void write_sync_marks(SyncMarks marks, std::function<void(shared::Result<void>)> on_done) = 0;`
  - `JournalValues` gains `WriterId writer; SyncMarks marks;` (read by `read_journal_values`).
  - `WriterCache::begin_job()` and `WriterCache::finish_job_later(shared::Scheduler&, std::optional<JournalValues>,
    std::function<void()> deliver)`: like `begin_append`/`finish_later` with a count of their own (`job_count_`):
    `is_busy()` stays about appends only; `bool is_settled() const` (no append and no job due) is new.
    `InlineJournalWriter::get_values()` reads the journal directly only when `is_settled()`, else the cache — review:
    with today's `is_busy()` test the inline writer would show a mark write's new marks before its `on_done` ran, and
    `marks_cache_moves_in_the_job` could not pass.

- [ ] **Step 1: Failing tests** (InlineJournalWriter over `MemoryJournalFiles`, `FakeScheduler`):
  - `inline_writer.sync_jobs_answer_later_and_in_order`: `append` then `read_outbox(0, 50)` → no answer before
    `run_due()`; after it the append's `on_done` ran first and the outbox holds its record.
  - `inline_writer.sync_jobs_do_not_make_it_busy`: after `write_sync_marks(…)` and `read_outbox(…)`, before
    `run_due()`: `is_busy()` is false.
  - `inline_writer.marks_cache_moves_in_the_job`: `get_sync_marks()` is the old marks until `run_due()`, then the new.
  - `inline_writer.get_writer_is_the_journals`.
  - `inline_writer.marks_error_is_delivered`: a read-only journal → `on_done` gets `unsupported`; cached marks keep.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.** Worker: the queue holds `PendingJob*` (`struct PendingJob { std::function<void()> run; }`);
  `append` wraps its work (as today, with `begin_append`), the sync calls wrap theirs and post through
  `finish_job_later` (after `begin_job()` on the main loop); a full queue answers `busy` to any of them (through the
  main loop). Inline: `cache_.set(get_values())` before each job as `append` does today. Worker stack stays 8 KB:
  `read_outbox` parses one line at a time (cJSON allocates in PSRAM). Port comment and README: "sync's jobs share the
  appends' queue; only appends count in `is_busy`".
- [ ] **Step 4: Run** host tests → pass; `firmware/tools/device.sh build` → ok.
- [ ] **Step 5: Commit** `feat(journal): outbox, marks and writer on the JournalWriter`.

Ruling: mark writes and outbox reads don't count in `is_busy` — why: LOG is disabled while the store writes; an ack
after every push would grey LOG for no reason — cost if wrong: none for data (they change no record).

### Task 4: TrainingStore: storing pulled records; the 121-point pins

**Files:**
- Modify: `firmware/components/history/include/history/service/training_store.h`,
  `src/service/training_store.cpp`, `firmware/components/history/README.md`
- Test: `firmware/tests/host/history/training_store_test.cpp`, `firmware/tests/host/history/stats_test.cpp`,
  `firmware/tests/host/history/stats_view_copy_test.cpp` (both 3c's)

**Interfaces:**
- Consumes: `AppendKind::pulled` (Task 2); 3c's `get_exercise_stats`, `make_stats_view`.
- Produces: `void TrainingStore::store_pulled(std::vector<journal::Record> records,
  std::function<void(shared::Result<int32_t>)> on_done);` — of `records`, those newer (R9) than the kept version are
  written in one `AppendKind::pulled` append and applied; kind `other` and records their codec refuses (the check
  `apply_data` makes, without applying) are left out and counted in `get_ignored_count()` — review: a refused record
  never enters `versions_`, so it would be written again by every re-pull; two versions of one id in the call
  keep the newer; no R9 bump (`stamp` is not used: the times are the server's). `on_done` gets the count written (0:
  nothing appended). `busy` at once while a write is in flight; a failed append applies nothing.

- [ ] **Step 1: Failing tests** (training_store_test, its rig):
  - `store_pulled_writes_and_applies_a_newer_record`: a web `set` (writer `e5…`, seq 0) for a known session → `1`;
    `state.sets` holds it in `logged_at_ms` order; the journal line has writer `e5…` and no `"seq"`; `on_changed`
    fired once.
  - `store_pulled_drops_what_is_kept`: a seed record as pulled (writer 32 zeros, time 0) and an older version of a
    kept exercise → `0`, no line appended (the month file's size unchanged).
  - `store_pulled_leaves_out_unknown_kinds` (`trigger` → 0, nothing written); `store_pulled_leaves_out_what_its_codec_refuses`
    (a `set` whose data lacks `session_id` → 0, nothing written, the ignored count up by 1; the same call again → 0).
  - `store_pulled_keeps_the_newer_of_two_in_one_call`.
  - `store_pulled_is_busy_while_writing` (a `log_set` in flight → `busy` at once).
  - `store_pulled_full_journal_applies_nothing` (`set_capacity` so the edit reserve is hit → `storage_full`, state
    unchanged).
  - stats_test `all_reaches_121_monthly_points`: one session (one set, same exercise) every Monday from 2016-06-06 to
    2027-01-11; `get_exercise_stats(state, id, StatsRange::all, Date{2027, 1, 17})` → `points.size() == 121`, first
    `day` = 2017-01-01, last = 2027-01-01.
  - stats_view_copy_test `chart_takes_121_points`: that state's view → `PointChartSpec` with 121 points, every
    `x_day` within `[first_day, last_day]`, `shows_point_labels` false.
- [ ] **Step 2: Run** → FAIL (store_pulled missing; the 121 tests fail if 3c's code caps lower or labels).
- [ ] **Step 3: Implement** `store_pulled`; fix 3c's stats only if a 121 test fails (the cap is ALL's 520 weeks).
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat(history): store pulled records; pin 121 monthly points`.

Ruling: pulled records of a kind this firmware doesn't know are not stored — why: the device can't use them and the
server keeps them; a later firmware can pull from 0 — cost if wrong: a re-pull after an update that adds a kind.
Ruling: the device keeps drawing STATS from its own journal (no server graph fetch, H1a/H3) — why: the pull brings
the web's sets into the journal, so the device's numbers are the server's, and the journal holds ~10 years — cost if
wrong: a fetch to add once old months are ever dropped.

### Task 5: HTTP for sync: method, JSON body, bearer token, error bodies

**Files:**
- Modify: `firmware/components/shared/include/shared/port/http_client.h`,
  `include/shared/adapter/esp_http_client.h` (header comment), `src/adapter/esp_http_client.cpp`, `README.md`
- Test: `firmware/tests/host/shared/fakes_test.cpp`

**Interfaces:**
- Produces: `enum class HttpMethod { get, post, put };` and on `HttpRequest`: `HttpMethod method = HttpMethod::get;`
  `std::string body;` (sent with `Content-Type: application/json` when not empty) `std::string bearer_token;` (sent
  as `Authorization: Bearer <token>` when not empty; never logged). `HttpResponse::body` holds the body for every
  status (capped by `max_bytes`), not only 2xx.

- [ ] **Step 1: Failing test** `fakes.http_request_keeps_method_body_and_token`: a POST with body `{"a":1}` and token
  `t` reaches `FakeHttpClient::sent[0]` unchanged; a 422 answer with a body reaches `on_reply` with that body. (This
  pins the port's fields only; the adapter's POST, headers and error bodies are first proven when the owner pairs the
  board, Task 13's RESUME step.)
- [ ] **Step 2: Run** → FAIL (fields missing).
- [ ] **Step 3: Implement.** EspHttpClient per request: `esp_http_client_set_method`; set or
  `esp_http_client_delete_header` both `Authorization` and `Content-Type` (a kept connection keeps the last request's
  headers); `esp_http_client_open(client, body.size())` then `esp_http_client_write` until the whole body is written (it may
  write less per call; a call that writes ≤ 0 or a passed deadline closes and is `network_unreachable`); after the headers
  read the body for any status as for 2xx (a failed read of a non-2xx body returns the status with an empty body and
  closes). The log line stays hosts only.
- [ ] **Step 4: Run** host tests → pass; `firmware/tools/device.sh build` → ok.
- [ ] **Step 5: Commit** `feat(shared): HTTP POST bodies, bearer tokens and error bodies`.

Ruling: the absolute request deadline (RESUME "Carry into plan 4") is enforced by the sync service, not the
transport — why: ESP-IDF 5.5.1 has no thread-safe way to abort a blocked `esp_http_client_read` (`cancel_request` is
not thread-safe, no public socket getter), while `SyncService` can fail an attempt at 60 s and drop its late reply by
attempt number — cost if wrong: a trickling server still holds the HTTP worker (delaying other requests, never data).
Ruling: a `/pair` resent after a stale kept connection may answer `bad_code` though the first one paired — cost if
wrong: the owner asks for a new code.

### Task 6: The sync slice: wire codec and server address (pure)

**Files:**
- Create: `firmware/components/sync/CMakeLists.txt` (REQUIRES journal shared), `include/sync/model/{sync_wire,
  server_address}.h`, `src/model/{sync_wire,server_address}.cpp`
- Modify: `firmware/components/sync/README.md`
- Test: `firmware/tests/host/sync/{sync_wire_test,server_address_test}.cpp`

**Interfaces:**
- Consumes: `journal::encode_record_json`, `journal::decode_record_json`, `shared::parse_json` and getters.
- Produces (namespace `server_sync`):
  - `std::string encode_push_body(const journal::WriterId& writer, int64_t sent_at_ms, std::span<const journal::Record> records);`
  - `struct PushReply { uint64_t acked_seq; int32_t stored; int32_t kept; int32_t future; int64_t server_time_ms; std::string db_id; };`
    `shared::Result<PushReply> parse_push_reply(std::string_view body);` (`protocol_invalid` on a missing or negative
    number; a missing `db_id` is empty; a `db_id` that fails `journal::is_db_id` is `protocol_invalid`)
  - `struct ChangesPage { std::vector<journal::Record> records; int64_t next = 0; bool more = false; std::string db_id; int32_t skipped_count = 0; };`
    `shared::Result<ChangesPage> parse_changes_reply(std::string_view body);` (a record that doesn't decode is
    skipped and counted; `change_no` is ignored; every record's `seq` is set to 0 — a pulled record has none, and one
    a server sent anyway would make the whole pulled append `input_invalid` on every retry)
  - `struct ApiErrorBody { std::string error; std::string detail; std::optional<int32_t> index; };`
    `std::optional<ApiErrorBody> parse_api_error(std::string_view body);`
  - `std::string encode_pair_body(std::string_view code, std::string_view name);`
    `struct PairReply { std::string token; int64_t device_id = 0; };` `shared::Result<PairReply> parse_pair_reply(std::string_view body);` (token must be 64 lower-case hex)
  - `std::string make_changes_path(int64_t since, int32_t limit, const journal::WriterId& exclude_writer);` →
    `"/api/v1/changes?since=25&limit=100&exclude_writer=d1d1…d1"`
  - `inline constexpr int32_t kDefaultServerPort = 8787;` `struct ServerAddress { std::string host; int32_t port =
    kDefaultServerPort; bool operator==(const ServerAddress&) const = default; };`
    `std::optional<ServerAddress> parse_server_address(std::string_view typed);`
    `std::string to_base_url(const ServerAddress&);` (`"http://192.168.8.178:8787"`)
    `std::string to_shown_text(const ServerAddress&);` (`"192.168.8.178:8787"`)

- [ ] **Step 1: Failing tests** (fixtures through `PROTOCOL_DIR`, `record_test_support.h`'s `read_protocol_file`):
  - `sync_wire.push_body_matches_the_fixture`: the three records of `fixtures/push-request.json` decoded, then
    `encode_push_body(d1…d1, 1798106400000, records)` parsed equals the fixture parsed (`cJSON_Compare(…, true)`).
  - `sync_wire.push_reply_reads_the_fixture`: acked 3, stored 3, kept 0, future 0, time 1798106400000, `db_id`
    `"db0000000000000000000000000000d1"`; without `db_id` → empty; `"acked_seq":-1` → `protocol_invalid`.
  - `sync_wire.changes_reply_reads_the_fixture`: 3 records (seq 0, writer d1…), next 25, more false, the db id; with
    the first record's id changed to `"XYZ"` → 2 records, `skipped_count` 1; with `"seq":4` added to a record → its
    `seq` is 0.
  - `sync_wire.error_body_reads_a_record_fault`: `fixtures/error-invalid-record.json` → `invalid_record`, `bad_id`, 57.
  - `sync_wire.pair_body_and_reply`: `encode_pair_body("042917", "SIBYL 4848S040")` parsed equals
    `pair-request.json`; `pair-response.json` → its token, device id 1; a 63-character token → `protocol_invalid`.
  - `sync_wire.changes_path`.
  - server_address_test: `"192.168.8.178"` → host `192.168.8.178`, port 8787, base `http://192.168.8.178:8787`;
    `" http://NAS.local:8080/ "` → `nas.local`, 8080; nullopt for `""`, `"  "`, `"https://nas.local"`, `"nas:0"`,
    `"nas:65536"`, `"nas:80a"`, `"nas/path"`, `"user@nas"`, `"[::1]:8787"`, `"na s"`.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.** Host: letters, digits, `.` and `-`, 1–253 characters, lower-cased; optional `http://`
  (any case) and one trailing `/`; port 1–65535.
- [ ] **Step 4: Run** → pass (`check_purity.py` accepts `sync/model`).
- [ ] **Step 5: Commit** `feat(sync): the wire codec and the server address`.

Ruling: no mDNS discovery; the address is typed — why: `workoutd` doesn't advertise `_workout._tcp` and a container
needs host networking to do so; the Pairing mockup's SET ADDRESS is the path — cost if wrong: one typed address.

### Task 7: Sync rules and the sync state words (pure)

**Files:**
- Create: `firmware/components/sync/include/sync/model/{sync_rules,sync_status}.h`, `src/model/sync_rules.cpp`,
  `include/sync/ui/sync_status_text.h`, `src/ui/sync_status_copy.cpp`
- Modify: `firmware/components/copy/include/copy/copy_table.inc`, `docs/GLOSSARY.md`
- Test: `firmware/tests/host/sync/{sync_rules_test,sync_status_copy_test}.cpp`

**Interfaces:**
- Consumes: Task 6 (`parse_push_reply`, `parse_changes_reply`, `parse_api_error`, `parse_pair_reply`).
- Produces (namespace `server_sync`):
  - Sizes and times: `kPushBatchMax = 50`, `kPullLimit = 100`, `kPulledChunkMax = 25`, `kCycleEveryMs = 900'000`,
    `kOutboxCheckMs = 30'000`, `kLinkUpDelayMs = 2'000`, `kBusyRetryMs = 1'000`, `kReplyDeadlineMs = 60'000`,
    `kRefusedRetryMs = 900'000`, `kPushReplyMaxBytes = 4'096`, `kChangesReplyMaxBytes = 1'048'576`,
    `kPairReplyMaxBytes = 4'096`; `uint32_t get_retry_delay_ms(int32_t failure_count);` (1 → 30 s, 2 → 60 s, 3 →
    120 s, 4 → 300 s, 5 and more → 900 s).
  - `enum class PushVerdict { acked, db_changed, resend_first, skip_first, unpaired, retry, refused };`
    `struct PushJudgement { PushVerdict verdict = PushVerdict::retry; uint64_t acked_seq = 0; std::string db_id; size_t first_count = 0; std::string code; };`
    `PushJudgement judge_push(const shared::Result<shared::HttpResponse>& reply, std::string_view known_db_id, uint64_t batch_last_seq, size_t batch_size);`
  - `enum class PullVerdict { page, db_changed, unpaired, shrink, retry, refused };`
    `struct PullJudgement { PullVerdict verdict = PullVerdict::retry; ChangesPage page; std::string db_id; std::string code; };`
    `PullJudgement judge_pull(const shared::Result<shared::HttpResponse>& reply, std::string_view known_db_id, int64_t since);`
  - `enum class PairResult { paired, wrong_code, no_server, failed };` `struct PairJudgement { PairResult result =
    PairResult::failed; std::string token; };` `PairJudgement judge_pair(const shared::Result<shared::HttpResponse>& reply);`
  - `enum class SyncState { not_paired, paired, synced, offline, refused, journal_full };` (`paired`: no cycle has
    ended this run) `struct SyncStatus { SyncState state = SyncState::not_paired; bool is_rejected = false; uint64_t
    waiting_count = 0; std::optional<int64_t> synced_at_unix_s; int32_t refused_record_count = 0; bool operator==(const SyncStatus&) const = default; };`
  - `std::string make_status_word(const SyncStatus&);` `std::string make_server_value(const SyncStatus&,
    std::string_view synced_clock_text);` (sync_status_text.h, pure)

The judging order, for an implementer the signatures don't bind:

```
judge_push: no response → retry · 401 → unpaired · 2xx: unparsable → retry; reply db_id and known both non-empty and
different → db_changed (db_id = reply's); reply acked_seq < batch_last_seq → retry (code "short_ack": the Contract
acks the batch's highest seq; acking less would resend the same batch in a tight loop); else acked (acked_seq =
batch_last_seq; db_id = reply's, or known when the reply has none) · 422 invalid_record: index 0 → skip_first (code =
detail); 0 < index < batch_size → resend_first (first_count = index); else refused · 429 or ≥ 500 → retry · anything
else → refused (code = error, or "status <n>")
judge_pull: too_large → shrink · other error → retry · 401 → unpaired · 2xx: unparsable → shrink (one record the
device can't parse, such as data nested past cJSON's 32 levels, is cut down to a page of 1 and then refused, instead of
retried forever); db mismatch as above → db_changed; next < since, or more with next == since → refused
("bad_next": either would pull the same page forever); else page (db_id = reply's, or known when the reply has none)
· 429 or ≥ 500 → retry · else refused
judge_pair: no response → no_server · 2xx with a good token → paired · 401 → wrong_code · else failed
```

- Copy rows (sv and zh as the English, like 3b's rows): `status_synced` "SYNCED", `status_waiting` "{0} WAITING",
  `status_offline` "OFFLINE", `status_sync_stopped` "SYNC STOPPED", `sync_not_paired` "Not paired", `sync_paired`
  "Paired", `sync_waiting` "{0} waiting", `sync_unreachable` "Server unreachable", `sync_refused` "Refused by the
  server", `sync_journal_full` "Journal full", `sync_synced_at` "Synced {0}", `sync_synced` "Synced".
- Words: status word — not_paired → `status_not_paired`; refused or journal_full → `status_sync_stopped` (a stopped
  sync can't drain its waiting records; controller ruling, Task 7 fix round 1); else `waiting_count > 0` →
  `status_waiting`; offline → `status_offline`; synced → `status_synced`; paired → empty. Server
  value — not_paired → `sync_not_paired`; offline → `sync_unreachable`; refused → `sync_refused`; journal_full →
  `sync_journal_full`; `waiting_count > 0` → `sync_waiting`; synced → `sync_synced_at` (`sync_synced` without a clock
  text); paired → `sync_paired`.
- GLOSSARY: **Sync state** (what the status word and Settings → Server say: synced, N waiting, offline, not paired,
  sync stopped); **Refused record** (an own record the server refuses with `invalid_record`: skipped, kept in the
  journal, counted on the Server page); "Status word" loses "`NOT PAIRED` until plan 4" and points to Sync state.

- [ ] **Step 1: Failing tests:** sync_rules_test one case per arrow above (`judge_push` with a 422
  `{"error":"invalid_record","detail":"bad_data","index":2}` and batch size 5 → resend_first 2; index 0 → skip_first
  `bad_data`; index 5 → refused; a 200 with `db_id` "a…" known "b…" → db_changed; known empty → acked adopting "a…";
  reply without db id known "b…" → acked keeping "b…"; acked_seq 9 with batch_last 7 → 7; acked_seq 5 with batch_last
  7 → retry; a 413 → refused; a 503 → retry; pull: a page with known empty adopts the reply's db id; `more` true with
  `next` = `since` → refused; a 2xx `{"records":[` (cut) → shrink), `retry_delays` (1..6 → 30, 60, 120, 300, 900, 900 s). sync_status_copy_test: `NOT PAIRED`, `3 WAITING`
  (offline with 3 waiting too), `OFFLINE`, `SYNCED`, `SYNC STOPPED` (refused with 3 waiting too), empty for paired; values `Not paired`,
  `Server unreachable`, `3 waiting`, `Synced 07:30`, `Synced`, `Paired`.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat(sync): reply rules and the sync state words`.

Ruling: a record fault at index 0 skips that record (kept in the journal, logged by seq and code, counted) — why: the
server will refuse it forever and the outbox is one high-water mark; every device-made record passes the server's
checks, so only a firmware bug lands here — cost if wrong: that one version never reaches the server.
Ruling: a 401 makes the device "not paired" and stops syncing; the token stays in NVS until the next pairing or
unpair, and a restart tries once more — why: revocation is the owner's act, but a restored server can also forget a
token — cost if wrong: one wasted request per restart.

### Task 8: `demo::DemoSyncServer`: workoutd in memory

**Files:**
- Create: `firmware/components/demo/include/demo/demo_sync_server.h`, `src/service/demo_sync_server.cpp`
- Modify: `firmware/components/demo/CMakeLists.txt` (REQUIRES sync), `README.md`
- Test: `firmware/tests/host/demo/demo_sync_server_test.cpp`

**Interfaces:**
- Consumes: Task 6's codec, `journal::is_newer`, `journal::get_seed_records()`, `shared::HttpClient`.
- Produces: `class DemoSyncServer final : public shared::HttpClient` answering `POST /api/v1/pair`, `POST
  /api/v1/sync`, `GET /api/v1/changes` under any base URL as the Contract says (statuses, error bodies, batch checks
  the device can trip: token, `invalid_record` by index, acked_seq = the batch's highest seq, R9 per record with
  `change_no` bumped only on a real change, paging `since/limit/next/more`, `exclude_writer`, `db_id` in both
  replies), starting with the 22 seed records as change numbers 1–22. Members:
  - `explicit DemoSyncServer(shared::Scheduler& scheduler);` `std::string pairing_code = "042917";`
    `bool is_reachable = true;` (false: `network_unreachable`) `uint32_t reply_delay_ms = 0;` (0: answered inline)
  - `void fail_next(int32_t count, int32_t status);` (answers that status with `{"error":"internal",…}`, no effect)
    `void lose_next_reply();` (the next request takes effect; its reply is `network_unreachable`)
    `std::optional<journal::RecordId> refused_id;` (a batch holding it → 422 `invalid_record`, `bad_data`, its index)
    `void revoke();` (every token issued so far → 401 `unauthorized`; a later pairing's token works)
    `std::string issue_token();` (a paired device's token, for rigs) `bool has_unstable_db_id = false;` (true: a new
    `db_id` in every reply, as two servers behind one address)
  - `struct Snapshot;` `Snapshot take_snapshot() const;` `void restore(const Snapshot&);` (the snapshot's records and
    change numbers, a new `db_id`) `std::string get_db_id() const;`
  - `void add_web_record(journal::Record record);` (stored as from the web app, next change number)
    `std::vector<journal::Record> get_records() const;` (current version per id, by change number)
    `int64_t get_last_change_no() const;` `std::vector<std::string> get_request_lines() const;` (`"POST /api/v1/sync"`,
    `"GET /api/v1/changes?since=0&limit=100&exclude_writer=…"`; never a body or header)

- [ ] **Step 1: Failing tests:** `pair_with_the_code` (201, a 64-hex token; wrong code → 401 `bad_code`; the 5th wrong
  voids the code: the right one is then 401); `push_needs_a_token`; `push_acks_the_batch` (fixture push → acked 3,
  stored 3, `db_id` = `get_db_id()`); `resend_bumps_nothing` (same batch twice → `kept` 3, last change no unchanged);
  `refused_id_gives_its_index`; `changes_pages_and_excludes` (250 web records → limit 100: next/more per page;
  `exclude_writer` of the web writer leaves them out but advances `next`); `restore_changes_the_db_id`;
  `lost_reply_still_stores`; `unreachable_fails_without_effect`.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement** (with `reply_delay_ms` > 0 the reply is posted on the scheduler after that delay; the
  request takes effect when it arrives, as a real server's commit precedes its reply). It reads push bodies with
  `shared::parse_json` + `journal::decode_record_json` and writes its replies with `shared/model/json.h`; Task 6's
  codec gains no server-side encoders for it.
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat(demo): DemoSyncServer, workoutd in memory`.

Ruling: no adapter test against the real `workoutd` binary — why: the host has no HTTP client adapter to drive it, and
the fixtures already bind both sides; the board task runs the real server in Docker — cost if wrong: a wire bug the
fixtures miss shows first on the board.

### Task 9: `SyncService`: pairing, push, pull, schedule

**Files:**
- Create: `firmware/components/sync/include/sync/service/sync_service.h`, `src/service/sync_service.cpp`,
  `firmware/tests/host/sync_test_support.h`
- Modify: `firmware/components/sync/CMakeLists.txt` (REQUIRES history), `docs/features/sync.md` (new)
- Test: `firmware/tests/host/sync/sync_service_test.cpp`

**Interfaces:**
- Consumes: `JournalWriter::{get_writer, get_sync_marks, read_outbox, write_sync_marks, get_last_seq, get_status}`
  (Task 3), `TrainingStore::store_pulled` (Task 4), `HttpRequest::{method, body, bearer_token}` (Task 5), Task 6's
  codec and `ServerAddress`, Task 7's rules, sizes and `SyncStatus`.
- Produces:

```cpp
namespace server_sync {
struct SyncPorts {
  shared::HttpClient& http;
  journal::JournalWriter& journal;
  history::TrainingStore& training;
  shared::KvStore& store;               // NVS `sync`: `server` (to_shown_text), `token` (64 hex)
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;  // sent_at_ms
  std::string device_name;              // the /pair name
  std::function<void(std::string_view)> log = {};
};
class SyncService {
 public:
  explicit SyncService(SyncPorts ports);
  void start();                 // reads the store and the marks; nothing goes out before set_link_up(true)
  void set_link_up(bool is_up); // up: a cycle after kLinkUpDelayMs
  void sync_now();              // a cycle at once when one may start (ends a backoff)
  SyncStatus get_status() const;
  std::optional<ServerAddress> get_server_address() const;
  // A different address forgets the token (a token is one server's); the same one changes nothing.
  shared::Result<void> set_server_address(const ServerAddress& address);
  void pair(std::string_view code, std::function<void(PairResult)> on_done);  // no address: failed
  shared::Result<void> unpair();  // forgets the token; the journal and its marks stay
  std::function<void()> on_status_changed;
};
}
```

The cycle (one at a time; may start when paired, not rejected, the link up, the journal not `unavailable`):

```
push: read_outbox(marks.acked_seq, kPushBatchMax); busy → again after kBusyRetryMs; other error → log
  "sync: outbox not read: <error>", end(offline); empty → pull. POST /api/v1/sync (background,
  kPushReplyMaxBytes, bearer). judge_push(reply, marks.db_id, last seq of batch, size):
  acked → marks.acked_seq/db_id = judgement; write_sync_marks; push again
  resend_first(i) → POST the batch's first i records alone, judge again
  skip_first → log "sync: record <seq> refused: <code>", refused_record_count++, marks.acked_seq = that seq; write; push
  db_changed → log "sync: server database changed: sending everything again"; marks = {0, new db id, 0}; write; push
    (a second db_changed in one cycle → end(refused, "db_id_unstable"): two servers answering at one address would
    otherwise resend the whole journal in a loop)
  unpaired → is_rejected, state not_paired; end · retry → end(offline) · refused → end(refused)
pull: GET make_changes_path(marks.pull_cursor, limit, writer) (background, kChangesReplyMaxBytes, bearer; limit starts at kPullLimit, halves on shrink down to 1
  then refused; back to kPullLimit after a good page). judge_pull: page → store_pulled in chunks of kPulledChunkMax
  (busy → the same chunk after kBusyRetryMs; storage_full → end(journal_full); unsupported → end(synced, pull skipped);
  other error → end(offline)); then marks.pull_cursor = page.next and marks.db_id = judgement.db_id (a device that
  has never pushed learns the id here, so it notices a restore too); write; more → pull, else end(synced) ·
  db_changed → as in push, then push · unpaired/retry/refused as in push
end: state, synced_at_unix_s (synced, when the clock is set: `record_time()` not approximate, its unix_ms / 1000),
  next cycle after kCycleEveryMs (synced) or get_retry_delay_ms(failures) (offline) or kRefusedRetryMs;
  on_status_changed when the status changed.
```

  Every request: an attempt number and a kReplyDeadlineMs job; past it the attempt ends as `retry` and its late reply
  is dropped; its `is_wanted` is false once its attempt has ended (a queued one is dropped unsent). `unpair()`, a
  changed address and a successful pair end the running cycle the same way (its reply is dropped): a 401 or a
  `db_id` from the old token or server must never reject the new pairing or land in the marks. `on_status_changed`
  and `pair`'s `on_done` always run from a posted job, never inside the call that caused them (they are called from
  LVGL events: the 6th digit, SAVE, UNPAIR; a page closed inside its own event is a use after free). `/pair` is
  `interactive`; a token that can't be written to the store → `failed` (logged `sync: token not saved: <error>`). A
  successful pair starts a cycle at once (as `sync_now`). A failed marks write is logged (`sync: marks not saved: <error>`) and the marks stay in memory for the
  run. Every kOutboxCheckMs: `waiting_count = last_seq − marks.acked_seq`; a change announces the status; waiting > 0
  and no cycle, no backoff → a cycle. A read-only journal pushes (its marks stay in memory) and never pulls. Log lines
  also: `sync: paired`, `sync: pairing refused`, `sync: no server`, `sync: pushed <n>, acked <seq>, stored <s>, kept
  <k>`, `sync: <n> ahead of the server's clock` (future > 0), `sync: pulled <n>, stored <m>, cursor <next>`,
  `sync: unreachable (<error or status>), next in <s> s`, `sync: token refused: not paired`, `sync: refused (<code>)`.

- [ ] **Step 1: Failing tests** (`sync_test_support.h`: a rig of `FakeScheduler`, `MemoryJournalFiles`, `Journal`,
  `InlineJournalWriter`, `TrainingStore` loaded by `history::load_training`, `MemoryKvStore`, `DemoSyncServer`, the log
  lines, `SyncService`; a `restart()` that builds journal, store and service again over the same files and store):
  - `sync.not_paired_sends_nothing` (link up, an hour → no request).
  - `sync.pair_stores_the_token_and_syncs` (address set, `pair("042917")` → paired; store `token` = 64 hex; after
    3 s the server holds the journal's own records; status synced, waiting 0).
  - `sync.wrong_code_is_wrong_code`; `sync.no_server_is_no_server` (`is_reachable` false); `sync.pair_without_address_fails`.
  - `sync.logged_set_goes_within_30_s` (a `log_set` → after 30 s the server has the session and the set; marks ack 2).
  - `sync.pushes_in_batches_of_50` (120 own records → pushes of 50, 50, 20; ack 120).
  - `sync.lost_reply_resends_without_duplicates` (`lose_next_reply`: the ack stays 0 until the retry 30 s later; the
    server holds each record once and its last change number grew only by the first push).
  - `sync.restart_before_the_ack_resends_harmlessly` (journal files' `set_failing(true)` during the ack write, then
    `restart()` → the same batch goes again; server `kept` = batch size; no journal line added).
  - `sync.offline_backs_off` (unreachable: attempts at 2 s, +30 s, +60 s, +120 s, +300 s, +900 s, +900 s; status
    offline; the status word `<n> WAITING`).
  - `sync.bad_record_does_not_block` (5 records, `refused_id` = the 3rd → the server gets 1–2, then 4–5;
    `refused_record_count` 1; the 3rd is still in the journal; the log line names seq 3 and `bad_data`, not its data).
  - `sync.revoked_token_stops` (`revoke()` → not_paired, `is_rejected`; no request in the next hour).
  - `sync.pull_applies_web_changes` (`add_web_record` of a set → in `state.sets`; its line has the web writer, no seq;
    cursor = `get_last_change_no()`).
  - `sync.second_pull_writes_nothing` (two cycles: every month file's size is the same after the second).
  - `sync.pull_pages_by_100` (250 web records, 272 rows with the 22 seeds → pulls `since=0&limit=100`, then from
    each page's `next`: three pages; the cursor ends at `get_last_change_no()`).
  - `sync.db_change_resends_and_repulls` (sync; `restore(snapshot from before)`; `sync_now()` → a push from seq 1
    again and a pull `since=0`; afterwards the server has every own record, the journal no new line, marks' db id the
    new one).
  - `sync.pull_only_device_notices_a_restore` (a journal with no own records; pair, a cycle pulls 3 web records →
    marks' db id is the server's; `restore(snapshot taken before them)`, `add_web_record` of 2 more → `sync_now()`
    pulls `since=0` and the 2 land in `state`).
  - `sync.unreadable_journal_moves_no_ack` (`set_unreadable(true)` on the journal files before a cycle → no POST,
    marks unchanged, status offline; readable again → the next cycle pushes everything).
  - `sync.old_replies_never_touch_a_new_pairing` (`reply_delay_ms` 5'000; a push in flight; `revoke()`, `unpair()`,
    `pair` with a new code → the late 401 is dropped: status synced after the new cycle, `is_rejected` false).
  - `sync.unstable_db_id_stops` (a server whose `db_id` changes on every reply → one full resend, then refused; no
    third push in that cycle).
  - `sync.restart_between_append_and_cursor_writes_nothing` (a cycle pulls 3 web records; put back the old
    `meta.json` text, as if the cursor write was lost; `restart()` and sync → the 3 come again, no line is added).
  - `sync.busy_store_retries_the_chunk` (a `log_set` in flight when the chunk is due → it goes 1 s later; both land).
  - `sync.journal_full_stops_the_pull` (capacity at the edit reserve → state journal_full, cursor unchanged, the push
    went).
  - `sync.read_only_journal_pushes_but_never_pulls`.
  - `sync.late_reply_is_dropped` (`reply_delay_ms` 70'000: at 60 s offline; the late reply changes no marks).
  - `sync.logs_never_hold_the_token_or_code` (pair, push, pull, `revoke`, `unpair`: no log line contains the token,
    `042917`, `Bearer` or `"data"`).
  - `sync.address_change_forgets_the_token`; `sync.unpair_keeps_the_journal_and_marks`;
    `sync.status_changes_are_announced` (one `on_status_changed` per change, none for an unchanged status).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement** `SyncService` as above. docs/features/sync.md: what it does, the cycle, the schedule, the
  marks, the rulings of Tasks 7 and 9, the log lines, where the tests are; and two known limits: the HTTP worker's
  2 s gap between two requests to one host (`shared/model/request_gap.h`) makes a full resend of a large journal
  take minutes (about 2 s per 50 records), and the refused-record count lives for the run only (the log line names
  each refused seq).
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat(sync): SyncService (pairing, push, pull)`.

Ruling: sync runs at link up, 30 s after an append (the 30 s outbox check), and every 15 min; not "after every
finished session" — why: a set reaches the server minutes after it is logged instead of 2 h later (P1), and the 15 min
pull brings the web app's sets (Y11) — cost if wrong: one small request per logged set.
Ruling: a read-only journal still pushes — why: it gets the sets off a flash that just failed — cost if wrong: a
resend each run (its ack can't be saved).
Ruling: the Home Assistant options (`PUT /api/v1/ha-options`) are not sent in plan 4 — why: nothing on the device
lists Home Assistant entities yet (plan 6) — cost if wrong: one request kind added there.

### Task 10: ui_kit: code boxes and the number pad

**Files:**
- Create: `firmware/components/ui_kit/src/ui/code_entry.cpp`
- Modify: `firmware/components/ui_kit/include/ui_kit/{widgets,widget_specs,roles}.h`,
  `src/ui/roles.cpp` (`Size::code_box` = 52), `firmware/sim/scenarios/sim_scenarios_ui_kit.cpp`

**Interfaces:**
- Produces: `struct CodeBoxesSpec { std::string digits; int32_t length = 6; bool is_wrong = false; bool has_caret =
  true; };` (widget_specs.h) `lv_obj_t* make_code_boxes(lv_obj_t* parent, const CodeBoxesSpec&);` `void
  update_code_boxes(lv_obj_t* boxes, const CodeBoxesSpec&);` `lv_obj_t* make_number_pad(lv_obj_t* parent,
  std::function<void(char digit)> on_digit, std::function<void()> on_delete);` `void set_number_pad_enabled(lv_obj_t*
  pad, bool is_enabled);`
- Pairing.dc.html: boxes share the width, `Size::code_box` tall, `Gap::in_line` apart plus `Gap::in_line` more before
  the 4th; digits `Role::title`; borders — wrong: `warn`; the caret box (index = digits' length, with `has_caret` and
  not wrong): `accent` plus a 1 × 24 px accent caret line centred; filled: dim; empty: line. Number pad: 3 columns
  `Gap::in_line` apart, rows `Size::touch` tall, `Gap::in_line` apart, outlined keys, digits `Role::title`, the last
  row empty | 0 | `kIconBackspace`; pressed `accent_fill`; disabled: off outline and dim, no taps.

- [ ] **Step 1: Failing sim scenario** `ui_kit.code_entry` (dark and light): 3 digits + caret, and the wrong state;
  checks: 6 boxes of one width on one row, the gap before the 4th 8 px wider, the pad's 12 keys on a 3-column grid,
  48 px rows; a tap on `7` calls `on_digit('7')`; disabled, a tap calls nothing.
- [ ] **Step 2: Run** `firmware/tools/sim.sh shot 'ui_kit.code_entry'` → FAIL (no such widgets).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; host tests (`check_roles.py`) → pass; look at
  the shots next to `Pairing.dc.html`.
- [ ] **Step 5: Commit** `feat(ui_kit): code boxes and number pad`.

### Task 11: Wiring: the status word, AppPorts, device and simulator

**Files:**
- Modify: `firmware/components/app_shell/include/app_shell/frame.h`, `src/ui/frame.cpp:44`,
  `firmware/components/app/include/app/app.h`, `app/CMakeLists.txt` (REQUIRES sync),
  `app/src/ui/app_controller.{h,cpp}`, `firmware/main/app_main.cpp`, `firmware/main/CMakeLists.txt`,
  `firmware/sim/sim_app.{h,cpp}`, `firmware/sim/scenarios/sim_scenarios_home.cpp`, `firmware/components/app/README.md`
- Test: sim scenarios

**Interfaces:**
- Consumes: `SyncService` (Task 9), `make_status_word` (Task 7), `demo::DemoSyncServer` (Task 8), `EspHttpClient`
  (Task 5).
- Produces: `FrameView::status_word` (std::string, empty: none; `update_frame` sets it in place, `get_frame_key`
  leaves it out); `AppPorts::sync` (`server_sync::SyncService&`); `sim::AppStart::sync` (`struct SyncStart { bool
  is_paired = false; bool is_reachable = true; bool is_acked = false; }`, `is_paired`: address `192.168.8.178:8787`
  and `DemoSyncServer::issue_token()` in the sync store; `is_acked`: marks with ack = last seq written before the
  start); `sim::get_sim_sync_server()`; `SimStores::sync`.
- AppController: `start_normal` sets `sync.on_status_changed` (→ `refresh_frame`, and Task 12's controllers) and calls
  `sync.start()`; `apply_link` calls `sync.set_link_up(state == up)`; the destructor clears the callback; a safe start
  never starts sync. `make_frame_view` sets `status_word = make_status_word(sync.get_status())`.
- app_main: the `Device` gains `shared::EspHttpClient http` (its 12 KB worker), `AppNvsStore sync_store{"sync", …}`
  and the `SyncService` (`device_name` = `network::read_default_device_name()`); `erase_user_data` erases `sync` too.
  The sim: `DemoSyncServer` with `reply_delay_ms` 300, device name `SIBYL-SIM`.

- [ ] **Step 1: Failing sim scenarios:** `home` unchanged (`NOT PAIRED` at the status bar's right, x ≤ 460);
  `home.synced` (`is_paired`; 3 s → `SYNCED`); `home.waiting` (`is_paired`, unreachable → `<n> WAITING`, n = the
  demo journal's records); `home.sync_offline` (`is_paired`, `is_acked`, unreachable, after 3 s → `OFFLINE`); the
  word never overlaps the session pill (`home.running` with `is_paired`).
- [ ] **Step 2: Run** `firmware/tools/sim.sh shot 'home*'` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; `firmware/tools/device.sh build` → ok, note the app
  partition's free %.
- [ ] **Step 5: Commit** `feat(app): sync wired in; the status word`.

### Task 12: Settings → Server, pairing and the address page

**Files:**
- Create: `firmware/components/sync/include/sync/model/pairing_entry.h`, `src/model/pairing_entry.cpp`,
  `include/sync/ui/{server_view,server_page}.h`, `src/ui/{server_view_copy,server_page,pairing_page,address_page}.cpp`,
  `firmware/components/app/src/ui/server_controller.{h,cpp}`, `firmware/sim/scenarios/sim_scenarios_server.cpp`
- Modify: the CONNECTIONS builder (3c; see "Consumed from plan 3c"), `app/src/ui/settings_controller.cpp`,
  `app/src/ui/app_controller.cpp`, `firmware/components/sync/CMakeLists.txt` (REQUIRES ui_kit copy),
  `firmware/components/copy/include/copy/copy_table.inc`, `docs/GLOSSARY.md`, `docs/features/sync.md`
- Test: `firmware/tests/host/sync/{pairing_entry_test,server_view_copy_test}.cpp`

**Interfaces:**
- Consumes: `SyncService` (Task 9), `make_server_value` (Task 7), `parse_server_address`, `to_shown_text` (Task 6),
  `make_code_boxes`, `make_number_pad` (Task 10), `ui_kit::open_confirm`, `make_keyboard`, `make_text_field`,
  `add_list_row`, `make_button`, 3c's Settings row kinds and sub-page pattern.
- Produces:
  - `enum class PairingStep { typing, pairing, wrong, no_server, failed };` `struct PairingEntry { std::string digits;
    PairingStep step = PairingStep::typing; };` `PairingEntry press_digit(PairingEntry, char digit);` (ignored while
    pairing or at 6 digits; after wrong, no_server or failed it starts again from this digit) `PairingEntry
    press_delete(PairingEntry);` (ignored while pairing; after wrong clears all) `bool is_ready_to_pair(const
    PairingEntry&);` (6 digits, typing)
  - `struct ServerView { std::string address_text; std::string status_text; std::optional<std::string> notice; bool
    is_paired = false; };` `ServerView make_server_view(const SyncStatus&, std::optional<ServerAddress>,
    std::string_view synced_clock_text);` `struct PairingView { CodeBoxesSpec boxes; std::string message; bool
    is_message_warn = false; bool shows_set_address = false; bool is_pad_enabled = true; };` `PairingView
    make_pairing_view(const PairingEntry&);`
- Screens (each a 3c Settings sub-page: status bar, Pairing header, back → the page before):
  - Settings CONNECTIONS gains `Server` after Wi-Fi: value `make_server_value(…)` ›, refreshed on `on_status_changed`.
  - Server page (header `Server`): rows `Address` (value `to_shown_text` or `not_set` ›) and `Status` (value, no ›);
    the notice in `Tone::warn` under the list — rejected: `pairing_ended`; refused records > 0: `records_refused`;
    then `PAIR` (`ButtonStyle::filled`) when not paired, else `UNPAIR` (`ButtonStyle::plain`) → `open_confirm`
    (`unpair_confirm`, action `unpair`, `ButtonStyle::destructive`). PAIR without an address opens the Address page
    first, then Pairing.
  - Pairing page (Pairing.dc.html; header `pair_title`, `set_address` button at the header's end only when
    `shows_set_address`): `pairing_code` label, the boxes, the message line (typing `pairing_hint` dim, pairing
    `pairing_busy` dim, wrong `pairing_wrong` warn, no_server `pairing_no_server` warn, failed `pairing_failed` warn),
    the pad at the bottom. The 6th digit pairs at once (no button); paired → back to the Server page.
  - Address page (header `server_address_title`): a text field (the shown address or empty; placeholder
    `server_address_hint`), the keyboard pinned with return key `save` enabled when `parse_server_address` accepts
    the text; `address_invalid` under the field (warn) only after a refused save; SAVE writes through
    `set_server_address` and goes back (or on to Pairing when opened by PAIR).
- Copy: `server` "Server", `server_address` "Address", `sync_status` "Status", `not_set` "Not set", `pair` "Pair",
  `unpair` "Unpair", `unpair_confirm` "Unpair this screen? Changes not yet sent stay on it.", `pairing_ended` "The
  server no longer accepts this screen. Pair it again.", `records_refused` "{0} changes were refused by the server and
  stay on this screen.", `pair_title` "Pair with the server", `pairing_code` "Pairing code", `pairing_hint` "Find it
  in the web app under Settings", `pairing_wrong` "Wrong code. Get a new one in the web app", `pairing_no_server`
  "Server not found on this network", `pairing_busy` "Pairing…", `pairing_failed` "Pairing failed. Try again",
  `set_address` "Set address", `server_address_title` "Server address", `server_address_hint` "192.168.1.20:8787",
  `address_invalid` "Not a server address".
- GLOSSARY "Device screens": **Server page** (Settings → Server: the address, the sync state, PAIR or UNPAIR);
  "Data and sync": **Server address** (the server's host and port as typed on the device; plain HTTP).

- [ ] **Step 1: Failing tests:** pairing_entry_test (`417` + `2` → `4172`; 6 digits + `1` unchanged; wrong + `3` →
  `3` typing; wrong + delete → empty; pairing ignores both; ready only at 6 typing); server_view_copy_test (not paired,
  no address → `Not set`, `Not paired`, PAIR; rejected → notice `pairing_ended`; 2 refused → `2 changes were refused…`;
  pairing view per step: message, warn, SET ADDRESS only for no_server, pad disabled while pairing, boxes wrong on
  wrong). Sim (`sim_scenarios_server.cpp`, dark and light): `server.not_paired`, `server.paired` (Synced 09:41),
  `server.unpair_confirm`, `server.address` (keyboard up, SAVE disabled for `nas/x`), `pairing` (3 digits),
  `pairing.wrong` (type 6 wrong digits), `pairing.no_server` (SET ADDRESS in the header), `pairing.done` (type
  `042917`: back on the Server page, status `Paired` then `Synced 09:41`, the status word `SYNCED`),
  `settings.server_row` (the row's value right-aligned at 459 like Wi-Fi's), `server.address_saved` (type an
  address, tap SAVE by its key centre: the Server page shows it and the run goes on). Checks: header and rows as 3c's
  sub-pages, nothing below the pad, the message line one line.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement** (`ServerController` owns the three pages' state; every reply and status callback checks
  its alive token and that its page is still the one shown; every page change — SAVE going back or on to Pairing,
  the 6th digit's pairing view, paired → Server page, UNPAIR → the rebuilt Server page — runs from a posted job, never
  inside the tap's own LVGL event, which belongs to an object the change deletes).
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at `pairing*` next to `Pairing.dc.html` (typing,
  wrong, noserver) and `settings.server_row` next to `Settings.dc.html`.
- [ ] **Step 5: Commit** `feat(sync): Settings → Server, pairing and the address page`.

Ruling: the Server page is a list (Address, Status) plus one PAIR or UNPAIR button; no mockup draws it — why:
DESIGN-LANGUAGE "rare actions … a list of what exists plus one button" — cost if wrong: one page's layout.
Ruling: saving a different address forgets the token (shown as not paired) — why: a token belongs to one server —
cost if wrong: a re-pair after fixing a typo in a working address.

### Task 13: On the board, the real server, and the docs

**Files:**
- Modify: `ARCHITECTURE.md` (the `sync` slice, `DemoSyncServer`), `docs/DEVELOPMENT.md` (sync scenarios, the
  local-server check), `docs/RESUME.md`, `firmware/components/{sync,journal,shared,demo,app}/README.md`,
  `server/tools/smoke.sh` (the `db_id` checks)

- [ ] **Step 1: Run** host tests, both shot runs → 0 failed; `firmware/tools/device.sh build` → ok; `cargo test
  --locked` → ok.
- [ ] **Step 2: The server in Docker**, never on the compose volume `workout-data` (the owner's database: records are
  never removed, so a fixture push or a throwaway account there would stay in the owner's history and reach the
  board). `server/tools/vendor.sh`, `server/tools/docker-build.sh`; extend `server/tools/smoke.sh` (its own container
  `workoutd-smoke`, volume and port 18787, removed at the end; it already pairs and pushes the fixture): its push and
  its pull carry the same 32-hex `db_id`, and after its restart the `db_id` is unchanged. Run it through the shared
  test queue (`docs/DEVELOPMENT.md`, "Server") → every line `ok:`. Then `docker compose -f server/compose.yaml up -d`
  only to leave the real server running for the owner's step below (no account, pairing or push in it), and `curl -s
  http://127.0.0.1:8787/api/v1/health` → `"ok":true`. Stop if Docker or the build fails: report it, do not work
  around it.
- [ ] **Step 3: Commit first**, then on the board (direct, only `ESPPORT=/dev/cu.usbserial-16`; gone → stop and
  report; never erase; no serial taps that log sets, edit or pair — the journal is the owner's and the owner types
  the address and code): `firmware/tools/device.sh flash`, `firmware/tools/device.sh monitor 60` → the boot heading,
  `journal: ok, <n> records`, `app: home`, no crash, no line with `sync:` naming a token, no network name; the memory
  line after the HTTP worker exists (report internal free and its lowest).
- [ ] **Step 4: Docs.** ARCHITECTURE's component table; DEVELOPMENT's scenario list (`server*`, `pairing*`,
  `home.synced`, `home.waiting`, `home.sync_offline`); RESUME: plan 4 done, and "👉 Owner: in Settings → Server type
  `<Mac's LAN address>:8787` and a pairing code (the curl steps to get one, without the token), then log a set and
  watch the status word go `1 WAITING` → `SYNCED`". Carried on: a clock set back keeps a session running (3b Task 4
  m5: no clock work in this plan); `device_run.py`'s Wi-Fi waits and an automated "no network name in the boot log"
  check (tools); the queue job's `--cmd` text (parked); dropping acknowledged months when the journal nearly fills.
- [ ] **Step 5: Commit** `docs: firmware sync on the board`.
