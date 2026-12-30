# Data safety before production (plan 1 of 2): Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A restore from any covered daily copy brings back everything written since it (web, MCP, board, pictures,
accounts, devices, MCP tokens), keeps revoked things revoked, never deletes anything, never swaps in a partial
replay, and runs as one command for Docker and the plain binary.

**Architecture:** The `db` slice gains a change log (`<data>/changes/<log id>/<day>.jsonl`). Every owner commits
through `Locked::write`, which appends the owner's changes (write-ahead, fsync) and records the last entry's number in
the new table `change_log_state` (database version 4) in the same transaction; outside the log's helpers the
connection is `query_only`, and bookkeeping runs under an SQLite authorizer. A new `restore` slice (no tables) builds
the restored database beside the live one, replays the log through each owner's `replay` entry point and swaps it in
by `rename`. `workoutd --restore` does the restore; `server/tools/restore.sh` lists, asks, stops, runs it, starts and
waits for health. A server lock keeps restore and downgrade away from a running server.

**Tech Stack:** Rust 1.100 (`File::try_lock` is std), rusqlite 0.37 with its `hooks` feature (a feature of the vendored
crate, no new dependency; `Connection::authorizer`, `Connection::total_changes`), serde_json, sha2; bash for
`restore.sh`; Python 3 for the drill driver.

**Spec:** `docs/superpowers/specs/2026-12-30-data-safety-design.md`: everything marked [plan 1]. Plan 2
(`docs/superpowers/plans/2026-12-30-data-safety-2.md`) holds `--until`, reassert, dropped ranges, undoing a restore and
`--list-changes`; nothing here builds them.

## Global Constraints

- No new crate. `Cargo.toml`: `rusqlite` features `["bundled", "hooks"]`; `server/tools/vendor.sh` needs no rerun
  (same crate, same sources), and the task checks `Cargo.lock` is unchanged.
- **`PRAGMA synchronous = FULL` stays** (spec D8); one connection under one mutex stays.
- `SCHEMA_VERSION = 4`; migration `0004_change_log.sql`: `CREATE TABLE change_log_state (id INTEGER PRIMARY KEY CHECK
  (id = 1), log_id TEXT NOT NULL, n INTEGER NOT NULL);`, down file `DROP TABLE change_log_state;`.
- Log files: `<data>/changes/` 0700, `<data>/changes/<log id>/` 0700 (32 lowercase hex), `<YYYY-MM-DD>.jsonl` 0600;
  one JSON object per line: `n`, `at_ms`, `by`, `owner`, `kind`, `body` (spec table "Files"). `n` is never used twice;
  `at_ms = max(last at_ms, now)`; day file = `max(last file's day, UTC day of now)`.
- Write-ahead, then commit; a failed append rolls back and fails; a failed commit leaves a pending `void` that blocks
  every logged write until written; a closure that changed rows and returned no change fails with
  `StoreError::Internal("unlogged write")`.
- Bookkeeping (never logged) is exactly `BOOKKEEPING_TABLES` = `web_sessions`, `change_log_state` and
  `BOOKKEEPING_COLUMNS` = `devices.last_seen_ms`, `ha_options.updated_at_ms`, `mcp_tokens.last_used_ms`.
- `db_id` and `server_writer` are made at open, never lazily.
- Names: safety copy `workout-before-restore-<YYYYMMDDTHHMMSSZ>.db`; damaged files `backup/damaged-<stamp>/`;
  restored build `workout.db.restore`; lock `<data>/workoutd.lock`.
- `--restore` exit codes: 0 restored; 1 refused, nothing changed; 2 failed before the swap, nothing changed; 3 restored
  with `--accept-partial` and failed entries left out. `restore.sh` adds 4: health did not come within its wait.
- Times printed as `2026-12-30 20:15 UTC (21:15 local)`, local from `WORKOUTD_LOCAL_OFFSET` (`+HHMM`, as `date +%z`);
  without it, UTC only.
- New terms go into `docs/GLOSSARY.md` first (Task 1).
- Every commit compiles (`cargo test --locked --no-run`).
- Fast checks only, per task: in `server/`, `cargo test --locked --lib <module>`, `--test <file>` one at a time,
  `--bin workoutd`, `--no-run`, `cargo clippy --locked --all-targets -- -D warnings`, `cargo fmt --check`; `bash -n`
  and `shellcheck` for the scripts. No full suite, no Docker build, no smoke: the orchestrator runs the merge check and
  drill run D through the shared test queue.
- Never port 8787, the `workout-data` volume, `server/.env`, the board or a serial port. Throwaway servers on your own
  port and a scratchpad data folder; stop what you start by pid.

## Review Focus

1. **An entry never committed is never replayed** (review I1): a crash then a restore with no start between; a failed
   `void` followed by a successful write. Pinned by `restore::tests::restore_after_a_crash_does_not_replay_the_uncommitted_tail`
   (Task 10), `db::change_log::tests::a_failed_void_blocks_the_next_logged_write` (Task 2) and
   `db::change_log::tests::an_entry_ahead_of_the_database_is_void_at_start` (Task 3).
2. **No write reaches the database outside the log's helpers** (review I2): an autocommit write through `Locked`, a
   bookkeeping call that touches `records`. Pinned by `db::change_log::tests::a_write_outside_write_is_refused_at_runtime`
   and `bookkeeping_cannot_touch_records` (Task 2).
3. **The first write on a fresh or restored database is not an "unlogged write"** (review I3), and a restored copy keeps
   the log's server writer. Pinned by `records::tests::the_first_repeated_push_on_a_new_database_is_not_an_unlogged_write`
   (Task 4) and `restore::tests::a_copy_without_a_writer_gets_the_logs` (Task 10).
4. **A replay that fails half way never swaps** (review I4): pinned by `restore::tests::a_failed_entry_stops_the_swap`
   and `a_failure_before_the_swap_changes_nothing` (Task 10), and `restore.sh` starting the service on every exit code
   (Task 12).
5. **An older server writing without the log** (after a downgrade) must not leave old copies wrongly "covered": pinned
   by `db::change_log::tests::a_database_without_state_starts_a_new_log` (Task 3) and
   `tests/store_open.rs::a_newer_database_is_refused` (Task 2).

---

### Task 1: Words, the server lock, and the downgrade behind it

**Files:**
- Modify: `docs/GLOSSARY.md` (server section, beside "Database id"): **Change log** (the server's append-only file of
  every change its owners commit, `<data>/changes/`, replayed after a restore; not the board's journal), **Change log
  entry** (one line: number, time, who, owner, kind, body), **Replay** (applying the entries newer than a copy through
  the owners), **Safety copy** (the copy of the live database a restore makes first, `workout-before-restore-…`),
  **Server lock** (`workoutd.lock`, held while the server runs), **Covered** (a copy whose place is in the current
  change log with no gap after it). Fix "Outbox": drop "only acknowledged months may be dropped when the journal
  fills" (not built; drill "The board").
- Create: `server/src/slices/db/lock.rs`
- Modify: `server/src/slices/db/mod.rs` (`mod lock; pub use lock::{ServerLock, LockError};`; `downgrade` takes the lock
  and goes down several versions), `server/src/main.rs` (take the lock before `open_for_server`; `--downgrade-to`
  takes it)
- Test: unit tests in `lock.rs` and `db/mod.rs`

**Interfaces:**
- Produces: `pub struct ServerLock` (holds the `File`; released on drop);
  `pub fn ServerLock::take(data_dir: &Path) -> Result<ServerLock, LockError>`;
  `pub enum LockError { Running, Io(std::io::Error) }`, `Display` for `Running`: "the server is running: stop it first";
  `pub fn downgrade(path: &Path, to: i64, lock: &ServerLock) -> Result<(), StoreError>` (the down files from the
  current version to `to` in one transaction; refuses `to >= current` or `to < 2`).

- [ ] **Step 1: Write the failing tests.** `lock::tests::a_second_take_is_refused_while_the_first_lives` (take, take →
  `Err(Running)`; drop the first; take → Ok); `lock::tests::the_lock_file_is_0600`;
  `db::tests::downgrade_needs_the_lock` (the new signature); keep `downgrade_from_3_keeps_every_record` and
  `downgrade_refuses_other_versions` passing.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::db` → FAIL (no `lock`).
- [ ] **Step 3: Implement.** `OpenOptions` with `create(true).write(true).mode(0o600)`, then `File::try_lock()`;
  `TryLockError::WouldBlock` → `Running`. `main`: `let _lock = ServerLock::take(&config.data_dir)?` right after
  `private_or_safe_dir`, held until `main` returns; `--downgrade-to` on `Running` prints
  `downgrade of <path> refused: the server is running: stop it first`, exit 1.
- [ ] **Step 4: Run** `--lib slices::db`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): server lock; downgrade refuses while the server runs`.

### Task 2: Database version 4, `Locked::write`, and the runtime guards

**Files:**
- Create: `server/migrations/0004_change_log.sql`, `server/migrations/0004_change_log.down.sql`,
  `server/src/slices/db/change_log.rs` (the writer part)
- Modify: `server/Cargo.toml` (`hooks` feature), `server/src/slices/db/mod.rs` (`SCHEMA_VERSION = 4`, `MIGRATIONS`,
  `DOWNGRADES`; `Store` holds `Mutex<Inner { conn, log: Option<ChangeLog> }>`; `query_only = 1` after init;
  `Locked::{write, replay, bookkeeping}`; `db_id` and `server_writer` made in `init`, `db_id_in`/`server_writer_in`
  read only), `server/src/slices/db/backup.rs` (`pub const BOOKKEEPING_TABLES` gains `change_log_state`; both lists
  `pub`; copies turn `query_only` off for their scope), `server/tests/boundaries/mod.rs` (`OWNERS`:
  `("change_log_state", "db")`)
- Test: unit tests in `change_log.rs` and `db/mod.rs`; `server/tests/store_open.rs`

**Interfaces:**
- Produces (`pub(in crate::slices)` unless marked `pub`):
  `pub enum Owner { Records, Pictures, Accounts, Devices, McpAccess, HomeAssistant, Log }` (serde `snake_case`);
  `pub struct Change { pub owner: Owner, pub kind: &'static str, pub by: String, pub body: serde_json::Value }`;
  `pub struct LoggedChange { pub n: i64, pub at_ms: i64, pub by: String, pub owner: Owner, pub kind: String, pub body: Value }`;
  `pub struct WriteTx<'a>` (derefs to `rusqlite::Transaction<'a>`); `pub struct Bookkeeping<'a>` (derefs to
  `Connection`, authorizer installed for its life);
  `fn Locked::write<T, E: From<StoreError>>(&mut self, now_ms: i64, f: impl FnOnce(&WriteTx<'_>) -> Result<(T, Vec<Change>), E>) -> Result<T, E>`;
  `fn Locked::replay<E: From<StoreError>>(&mut self, n: i64, f: impl FnOnce(&WriteTx<'_>) -> Result<(), E>) -> Result<(), E>`;
  `fn Locked::bookkeeping<T>(&mut self, f: impl FnOnce(&Bookkeeping<'_>) -> Result<T, StoreError>) -> Result<T, StoreError>`;
  `struct ChangeLog` with `fn append(&mut self, now_ms: i64, changes: &[Change]) -> Result<Vec<i64>, StoreError>` and
  the pending void; `Store::open` and `open_in_memory` attach no log (`write` appends nothing, leaves `n` alone, the
  guards still run).
- The steps of `write` are the spec's "Writing" 1–6, in that order.

- [ ] **Step 1: Write the failing tests** in `change_log.rs`:
  `entries_get_consecutive_numbers_and_one_line_each`;
  `a_write_that_changes_rows_without_a_change_is_refused` (closure inserts a `meta` row, returns `vec![]` →
  `Internal("unlogged write")`, the row absent);
  `a_write_outside_write_is_refused_at_runtime` (`lock().execute("INSERT INTO meta …")` → `SQLITE_READONLY`);
  `bookkeeping_cannot_touch_records` (an `UPDATE records SET hidden = 1` inside `bookkeeping` → `SQLITE_AUTH`; an
  `UPDATE devices SET last_seen_ms = 1` passes; `UPDATE devices SET name = 'x'` fails);
  `the_state_row_moves_with_each_commit`;
  `a_failed_append_rolls_back` (log folder made read-only → `Err(Io)`, the row absent, that `n` not used again);
  `a_failed_void_blocks_the_next_logged_write` (force a commit failure and a void failure → the next `write` fails;
  restore the folder → the next `write` appends the void first, then its own entry with a higher `n`);
  `a_number_is_never_used_twice`;
  `a_clock_step_back_stays_in_the_newest_file` (`now_ms` a day earlier than the last entry → same file,
  `at_ms` = the last one's);
  `a_new_day_starts_a_new_file_and_fsyncs_the_folder`; `files_are_0600_and_folders_0700`;
  `replay_sets_n_and_appends_nothing`;
  `a_disk_full_append_leaves_no_partial_line` (an append that fails part way, then the next write: every line parses,
  the void covers the lost numbers);
  `a_cached_records_update_is_refused_in_bookkeeping` (an `UPDATE records …` prepared cached in `write`, reused in
  `bookkeeping` → `SQLITE_AUTH`); `query_only_is_back_on_after_a_failed_write` (a closure that errors, and one that
  panics under `catch_unwind` → a plain `execute` afterwards is `SQLITE_READONLY`).
  In `db/mod.rs`: `the_store_runs_with_synchronous_full` (`PRAGMA synchronous` = 2 after `open`, `open_for_server`);
  `db_id_and_writer_are_made_at_open` (both rows present right after `open`; reading them changes no row).
  In `tests/store_open.rs`: `a_version_3_database_opens_as_4_with_a_copy_before`; `a_newer_database_is_refused`
  (`user_version` 5 → "database is version 5, this server knows up to 4": the same check makes a version-3 server
  refuse version 4); `downgrade_from_4_to_2_keeps_every_record`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::db` → FAIL.
- [ ] **Step 3: Implement.** Append: serialize all lines, one `write_all`, `sync_data`; `sync_all` on the folder when
  the file or folder was created. The guard compares `total_changes()` before and after the closure. Authorizer:
  allow every read; `Insert`/`Delete` only on `BOOKKEEPING_TABLES`; `Update` on a `BOOKKEEPING_TABLES` table or a
  `(table, column)` in `BOOKKEEPING_COLUMNS`; deny other writes. Before every append, cut the file back to its last `\n`; note the
  length; on an append error `set_len(old)` and `sync_data` (best effort). The authorizer is installed on entry to
  `bookkeeping` and removed on exit; `query_only` comes back through a drop guard. Enforcement of `query_only` sits
  behind `pub(in crate::slices) const ENFORCE_QUERY_ONLY: bool = false;` (re-review R4): with it false the store stays
  writable outside the helpers, so the writers that still use `lock()` directly keep working until Tasks 4–6 move
  them; the guard tests build their store through `Store::enforcing_for_tests()` (a `#[cfg(test)]` constructor that
  turns it on).
- [ ] **Step 4: Run** `--lib slices::db`, `--test store_open`, `--no-run`, clippy, fmt; `git diff --exit-code
  Cargo.lock` → PASS.
- [ ] **Step 5: Commit** `feat(server): database version 4, write-ahead change log writes, query_only and the authorizer`.

### Task 3: The start check, the reader and coverage

**Files:**
- Modify: `server/src/slices/db/change_log.rs` (start check, `LogReader`, `place_of_copy`, coverage),
  `server/src/slices/db/mod.rs` (`open_for_server` gains `changes_dir`; `open_for_restore`),
  `server/src/slices/db/backup.rs` (`private_files` also tightens `changes/`), `server/src/config.rs`
  (`pub fn changes_dir(&self) -> PathBuf` = `data_dir/changes`), `server/src/main.rs` (pass it)
- Test: unit tests in `change_log.rs`; `server/tests/backup.rs`

**Interfaces:**
- Produces: `pub fn Store::open_for_server(path: &Path, backup_dir: &Path, changes_dir: &Path, day: &str) -> Result<Store, StoreError>`;
  `pub fn Store::open_for_restore(path: &Path, changes_dir: &Path, server_writer: &str) -> Result<Store, StoreError>`
  (migrations without a copy; `synchronous = OFF` set after `init`; sets `meta.server_writer` when absent; attaches
  the given log without the start check);
  `pub struct Place { pub log_id: String, pub n: i64 }`;
  `pub fn place_of_copy(copy: &Path, reader: &LogReader) -> Result<Option<Place>, StoreError>` (its row, or `n` 0 when
  the log's `started.covers_copy` is this file's name);
  `pub struct LogReader` with `pub fn open_current(changes_dir: &Path, live_log_id: &str) -> Result<LogReader, StoreError>`,
  `pub fn log_id(&self) -> &str`, `pub fn server_writer(&self) -> &str`, `pub fn last_n(&self) -> i64`,
  `pub fn after(&self, n: i64) -> Vec<LoggedChange>` (void ranges left out), `pub fn covers(&self, place: &Place) -> Coverage`;
  `pub enum Coverage { Covered { entries: usize }, OtherLog, Gap { missing_from: i64 } }`.
- Start check exactly as the spec's table "Starting"; entry 1 of every new log is `log/started {server_writer,
  covers_copy, reason}`.

- [ ] **Step 1: Write the failing tests:** `an_entry_ahead_of_the_database_is_void_at_start`; `a_torn_tail_is_cut_at_start`;
  `a_database_without_state_starts_a_new_log` (delete the row, reopen → a new folder, entry 1 `started`);
  `a_log_behind_the_database_starts_a_new_log`; `the_first_start_on_4_covers_the_pre_v4_copy` (`covers_copy` =
  `workout-pre-v4-<day>.db`; `place_of_copy` of that file → `n` 0, `Covered`);
  `the_reader_skips_a_partial_last_line_without_cutting_it` (file length unchanged after reading);
  `the_reader_sorts_by_n_and_refuses_a_duplicate`; `the_reader_refuses_a_gap_no_void_explains`;
  `the_reader_leaves_out_void_ranges`. In `tests/backup.rs`: `a_copy_carries_its_place_in_the_log`,
  `the_state_table_does_not_count_as_a_change`.
- [ ] **Step 2: Run** `--lib slices::db::change_log` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `--lib slices::db`, `--test backup`, `--test store_open`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): change log start check, reader and coverage`.

### Task 4: The records owner writes through the log; its replay

**Files:**
- Modify: `server/src/slices/records/{mod.rs, store.rs}`
- Test: unit tests in `records/mod.rs`; `server/tests/{sync_api.rs, web_records.rs, seed.rs, store_records.rs}`

**Interfaces:**
- Consumes: Task 2's `Locked::write`, `Locked::replay`, `Change`, `Owner`, `WriteTx`, `LoggedChange`.
- Produces: `push`, `write_web`, `edit`, `apply_seed` unchanged in signature, each through `Locked::write` with one
  `Change { owner: Records, kind: "versions", by, body: {"records": [the stored versions]} }` when anything was stored
  (`by`: `device-writer:<writer>` for a push, `who.id_scope()` for web and MCP, `seed`);
  `pub(in crate::slices) fn Records::replay(&self, e: &LoggedChange, only_kinds: Option<&[&str]>) -> Result<usize, StoreError>`
  (returns how many versions it applied; `None` = all);
  `store::{apply_batch, apply_records_in, apply_web_writes}` take `&WriteTx` and return the stored `Record`s.

- [ ] **Step 1: Write the failing tests:** `a_push_logs_the_versions_it_stored` (a push of 2 where 1 loses → one entry
  with 1 record); `a_repeated_push_logs_nothing`;
  `the_first_repeated_push_on_a_new_database_is_not_an_unlogged_write` (a fresh store, a push that stores nothing →
  Ok); `a_web_write_logs_its_server_version`; `replay_of_an_entry_stores_the_same_version` (fresh store, replay → `get`
  equals the original's kind, hidden, data, writer, `changed_at_ms`); `replay_twice_is_a_tie`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::records` → FAIL.
- [ ] **Step 3: Implement.** `tell_changes` after each logged commit, as today.
- [ ] **Step 4: Run** `--lib slices::records`, `--lib slices::training`, `--test sync_api`, `--test web_records`,
  `--test seed`, `--test store_records`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): records commit through the change log; replay`.

### Task 5: Accounts, devices and MCP tokens through the log

**Files:**
- Modify: `server/src/slices/accounts/{mod.rs, store.rs}`, `server/src/slices/devices/{mod.rs, store.rs}`,
  `server/src/slices/mcp_access/{mod.rs, store.rs}`
- Test: unit tests in each `mod.rs`; `server/tests/{accounts.rs, pairing.rs, mcp_tokens.rs, mcp_access.rs, session_gone.rs}`

**Interfaces:**
- Produces: logged writes (spec table "Files"): `accounts` `created` (setup, create), `password` (change_password),
  `removed` (remove); `devices` `paired`, `revoked`; `mcp_access` `created`, `revoked`. Bookkeeping through
  `Locked::bookkeeping`: `create_session`, `delete_session`, `purge_expired_sessions`, `devices::touch`,
  `mcp_access::touch`; `delete_other_sessions` runs inside the password change's `write` (it returns a change).
  `pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError>` on `Accounts`, `Devices`,
  `McpAccess`; `pub(in crate::slices) fn Accounts::end_all_logins(&self) -> Result<usize, StoreError>` (bookkeeping);
  `pub(in crate::slices) fn McpAccess::revoke_all(&self, by: &str) -> Result<usize, StoreError>` (one logged `revoked`
  per token). Store functions that write a logged table take `&WriteTx`, bookkeeping ones `&Bookkeeping`.

- [ ] **Step 1: Write the failing tests:** per slice, `<write>_logs_<kind>` for each write above (the body has the
  spec's keys and the hash, never the password or token); `replay_<kind>_matches_the_original` (fresh store: the row
  equals the original's, ids kept); `a_login_logs_nothing`; `a_device_request_logs_nothing`; `an_mcp_call_logs_nothing`;
  `replay_of_removed_takes_its_tokens_along`; `end_all_logins_ends_every_session`; `revoke_all_logs_one_entry_per_token`.
- [ ] **Step 2: Run** `--lib slices::accounts`, `--lib slices::devices`, `--lib slices::mcp_access` → FAIL.
- [ ] **Step 3: Implement.** Replay inserts with the logged ids; `revoked` keeps an earlier `revoked_at_ms`.
- [ ] **Step 4: Run** the three `--lib` filters and the five `--test` files above, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): accounts, devices and MCP tokens commit through the change log`.

### Task 6: Pictures and the board's HA options through the log

**Files:**
- Modify: `server/src/slices/pictures/{mod.rs, store.rs, model.rs}` (base64, hand-written), 
  `server/src/slices/home_assistant/{mod.rs, store.rs}`
- Test: unit tests; `server/tests/{pictures.rs, ha_api.rs, backup.rs}`

**Interfaces:**
- Produces: `pictures` `added` (only when new; bytes base64, standard alphabet with padding); `home_assistant`
  `options` only when the body differs from the stored one, else bookkeeping. `store::put` splits into
  `put_body(&WriteTx, body, now)` and `touch(&Bookkeeping, now)`.
  `pub(in crate::slices) fn Pictures::replay(&self, e: &LoggedChange) -> Result<(), StoreError>` (refuses an id that is
  not the bytes' id; no size limit); `pub(in crate::slices) fn HaState::replay(&self, e: &LoggedChange) -> Result<(), StoreError>`.

- [ ] **Step 1: Write the failing tests:** `a_new_picture_logs_its_bytes`; `the_same_picture_again_logs_nothing`;
  `replay_restores_the_bytes_over_the_limit` (a store at `MAX_PICTURES_BYTES`, replay of one more → stored);
  `replay_refuses_bytes_that_are_not_the_id`; `base64_round_trips` (0, 1, 2, 3 and 1000 bytes);
  `the_same_ha_options_log_nothing`; `changed_ha_options_log_the_body`; `replay_of_ha_options_stores_the_body`.
- [ ] **Step 2: Run** `--lib slices::pictures`, `--lib slices::home_assistant` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 3b: Turn `query_only` on:** `ENFORCE_QUERY_ONLY = true` (re-review R4), now that every writer has moved.
- [ ] **Step 4: Run** both `--lib` filters, `--lib slices`, `--test pictures`, `--test ha_api`, `--test backup`,
  `--test sync_api`, `--test web_records`, `--test accounts`, `--test mcp_tools`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): pictures and HA options commit through the change log; query_only on`.

### Task 7: Boundary rules 9–12

**Files:**
- Modify: `server/tests/boundaries/mod.rs` (rules 9–12; `ALLOWED` gains `("restore", &["db", "records", "pictures",
  "accounts", "devices", "mcp_access", "home_assistant"])`, and `api` gains `restore`), `server/tests/slice_boundaries.rs`
- Test: `server/tests/slice_boundaries.rs`

**Interfaces:**
- Rules exactly as the spec's "Enforcement" item 3. Rule 10's scan: after `strip_comments`, collect module-level
  `const`/`static` items whose literal is a write statement; find each `fn` item, its parameter list to the matching
  `)` and its body by brace matching; a body holding a write literal or naming one of those items needs `&WriteTx` or
  `&Bookkeeping` among the parameters. Rule 11 resolves `use … as` aliases of `std::fs`, `std::fs::File`,
  `std::fs::OpenOptions` and `tokio::fs` before matching.

- [ ] **Step 1: Write the failing fixtures:** `rule9_refuses_a_transaction_or_query_only_outside_db`
  (`c.transaction()` and `"PRAGMA query_only = 0"` in `src/slices/records/store.rs` fail; in `src/slices/db/mod.rs`
  pass); `rule10_refuses_a_write_without_writetx` (`fn f(c: &Connection) { c.execute("UPDATE records SET hidden = 1", []) }`
  fails; with `tx: &WriteTx<'_>` passes); `rule10_sees_a_module_level_const`
  (`const Q: &str = "UPDATE records SET hidden = 1"; fn f(c: &Connection) { c.execute(Q, []) }` fails);
  `rule11_refuses_a_file_write_outside_its_files` (`std::fs::write`, `use std::fs as f; f::write(…)`,
  `std::fs::File::options()`, `tokio::fs::write` in `src/slices/records/mod.rs` fail; `std::fs::write` in
  `src/slices/db/change_log.rs` passes); `rule12_refuses_replay_outside_restore` (`records.replay(&e)` in
  `src/slices/training/mod.rs` fails, in `src/slices/restore/mod.rs` passes; a `fn replay` definition passes anywhere).
- [ ] **Step 2: Run** `cargo test --locked --test slice_boundaries` → FAIL on the new fixtures.
- [ ] **Step 3: Implement** the rules; fix what `the_server_keeps_its_slice_boundaries` reports in `src/`.
- [ ] **Step 4: Run** `--test slice_boundaries`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `test(server): boundary rules for the change log (transactions, writes, files, replay)`.

### Task 8: The first copy of a day stays; the log is pruned with the backups

**Files:**
- Modify: `server/src/slices/db/backup.rs` (`Backup::Kept`), `server/src/slices/db/change_log.rs` (`prune`),
  `server/src/main.rs` (`backup` calls `change_log::prune` after `prune`; message
  `backup skipped: workout-<day>.db is kept; later changes are in the change log`)
- Test: `server/tests/backup.rs`, unit tests in `change_log.rs`

**Interfaces:**
- Produces: `pub enum Backup { Written(PathBuf), Skipped { newest: String }, Kept { today: String } }`;
  `pub fn change_log::prune(changes_dir: &Path, backup_dir: &Path) -> std::io::Result<usize>` (spec "Keeping and
  pruning"; returns files and folders removed).

- [ ] **Step 1: Write the failing tests:** `backup.rs`: `a_second_backup_on_one_day_keeps_the_first` (change, back up,
  change, back up the same day → `Kept`, sha256 unchanged); `a_change_on_the_next_day_is_written`;
  `a_restart_after_a_bad_change_keeps_the_days_copy`. `change_log.rs`:
  `prune_keeps_every_file_after_the_oldest_backups_place`; `prune_removes_a_file_all_at_or_below_it`;
  `prune_keeps_todays_file`; `prune_removes_folders_of_other_logs_no_backup_names`;
  `prune_without_any_placed_backup_keeps_8_days`.
- [ ] **Step 2: Run** `--test backup`, `--lib slices::db::change_log` → FAIL.
- [ ] **Step 3: Implement.** `Kept` is decided before the digest.
- [ ] **Step 4: Run** the same, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): keep the first copy of each day; prune the change log with the backups`.

### Task 9: `db::files`: resolve, check, the live place, safety copy, build, swap, remove

**Files:**
- Create: `server/src/slices/db/files.rs`
- Modify: `server/src/slices/db/mod.rs` (`mod files;`)
- Test: unit tests in `files.rs`

**Interfaces:**
- Produces (`pub(in crate::slices)`):
  `fn resolve_copy(backup_dir: &Path, name: &str) -> Result<PathBuf, Refusal>` (a day, `before-restore-…`,
  `pre-v<N>-<day>` or a whole file name; `/` and `..` refused);
  `pub struct CopyFacts { pub name: String, pub made_ms: i64, pub bytes: u64, pub records: i64, pub sets: i64, pub pictures: i64, pub accounts: i64, pub place: Option<Place> }`;
  `fn check_copy(copy: &Path) -> Result<CopyFacts, Refusal>` (immutable; `integrity_check` = `ok`; version ≤
  `SCHEMA_VERSION`);
  `fn live_place(db: &Path) -> Result<Option<Place>, StoreError>` (`Ok(None)` when the database cannot be read);
  `pub enum SafetyCopy { Copy(PathBuf), Damaged(PathBuf) }`;
  `fn safety_copy(db: &Path, backup_dir: &Path, stamp: &str) -> Result<SafetyCopy, StoreError>` (as a backup: `.tmp`,
  `VACUUM INTO`, no `db_id`, 0600, rename, folder `fsync`; when the database cannot be read, its four files copied into
  `damaged-<stamp>/`);
  `fn build_beside(copy: &Path, db: &Path) -> Result<PathBuf, StoreError>` (`workout.db.restore`, 0600, `fsync`);
  `fn swap_in(built: &Path, db: &Path) -> Result<(), StoreError>` (remove leftover `-wal`, `-shm`, `-journal`; rename;
  folder `fsync`); `fn discard(built: &Path)`;
  `fn remove_copy(backup_dir: &Path, name: &str) -> Result<u64, Refusal>` (only `before-restore-…`, `pre-v…`,
  `damaged-…`; returns the bytes removed);
  `pub struct Refusal(pub String)` (the line printed, exit 1).

- [ ] **Step 1: Write the failing tests:** `names_resolve_and_paths_are_refused` (`2026-12-29`,
  `before-restore-20261230T201500Z`, `pre-v4-2026-12-30`, `workout-2026-12-29.db`; `../x`, `a/b` refused);
  `a_damaged_copy_is_refused` (bytes flipped in a page → `Refusal`); `a_newer_copy_is_refused`;
  `live_place_reads_the_state_row`; `live_place_of_garbage_is_none`; `the_safety_copy_has_no_db_id_and_its_place`;
  `a_damaged_live_database_is_kept_as_its_files`; `swap_in_replaces_and_leaves_no_wal`;
  `remove_copy_refuses_a_daily_copy`.
- [ ] **Step 2: Run** `--lib slices::db::files` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `--lib slices::db`, `--test slice_boundaries`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): db files for the restore: checks, safety copy, build and swap`.

### Task 10: The restore slice

**Files:**
- Create: `server/src/slices/restore/{mod.rs, model.rs}`
- Modify: `server/src/slices/mod.rs` (`pub mod restore;`)
- Test: unit tests in `restore/`; `server/tests/restore.rs` (new)

**Interfaces:**
- Consumes: every owner's `replay`, `Accounts::end_all_logins`, `McpAccess::revoke_all`, `LogReader`,
  `place_of_copy`, `Coverage`, `Store::open_for_restore`, Task 9's `files`, `ServerLock`.
- Produces: `pub enum Mode { Default, NoReplay }`;
  `pub struct RestoreRequest { pub data_dir: PathBuf, pub copy: String, pub mode: Mode, pub accept_partial: bool, pub now_ms: i64 }`;
  `pub struct RestoreReport { pub copy: String, pub safety: SafetyCopy, pub db_id: String, pub replayed: BTreeMap<Owner, usize>, pub not_replayed_server_edits: usize, pub failed: Vec<(i64, Owner, String)>, pub live_unreadable: bool, pub covered: bool, pub new_log: bool, pub accounts: Vec<String>, pub devices: Vec<DeviceRow>, pub mcp_tokens: Vec<TokenRow> }`;
  `pub enum RestoreError { Refused(Refusal), BeforeSwap { error: String, failed: Vec<(i64, Owner, String)> } }` (exit 1, 2);
  `pub fn run(req: RestoreRequest, lock: &ServerLock) -> Result<RestoreReport, RestoreError>`;
  `pub struct BackupRow { pub facts: CopyFacts, pub coverage: Coverage }`;
  `pub fn list_backups(data_dir: &Path) -> Result<Vec<BackupRow>, StoreError>` (also the `damaged-…` folders, with
  their size);
  `pub fn remove_copy(data_dir: &Path, name: &str) -> Result<u64, Refusal>`;
  `model::plan(entries: &[LoggedChange], mode: Mode, covered: bool, server_writer: &str) -> ReplayPlan`
  (pure; `apply: Vec<i64>`, `skipped_server_edits: usize`).
- `run` follows the spec's "Restore" steps 1–6 in order; `NoReplay` and an uncovered copy start a new log
  (`started.reason = "partial restore"`) on the build and leave `workout-after-restore-<stamp>.db`; the uncovered case
  revokes every MCP token. Records' replay takes a kind filter: `Records::replay(&self, e: &LoggedChange, only_kinds:
  Option<&[&str]>)`, `Some(&["set", "session"])` for server-written entries under `NoReplay`.

- [ ] **Step 1: Write the failing tests.** `model.rs`: `plan_default_replays_everything_after_the_copy`;
  `plan_no_replay_skips_only_server_written_records` (device records, pictures, accounts, devices, tokens, HA options
  kept); `no_replay_keeps_web_and_mcp_sets` (server-written `set` and `session` versions replayed, a server-written
  `exercise` edit not; re-review R1); `plan_uncovered_replays_nothing`. `mod.rs`: `a_running_server_is_refused`;
  `an_uncovered_copy_needs_no_replay`; `restore_after_a_crash_does_not_replay_the_uncommitted_tail` (append an entry
  above the live `n` by hand, no start → restore → that entry not applied, a `void` for it in the log);
  `an_unreadable_live_database_replays_the_tail_and_says_so`; `a_failed_entry_stops_the_swap` (a corrupt body for one
  entry → `BeforeSwap` listing it; live sha256 unchanged; no `workout.db.restore` left); `accept_partial_swaps_and_lists_it`;
  `a_failure_before_the_swap_changes_nothing` (the data folder made read-only after the safety copy);
  `no_replay_makes_an_after_restore_copy_covered_by_the_new_log` (re-review R5);
  `an_unreadable_live_database_names_the_log_it_replayed` (re-review R6);
  `a_copy_without_a_writer_gets_the_logs` (a copy with its `server_writer` row deleted → after the restore
  `server_writer` equals the log's `started.server_writer`); `no_replay_starts_a_new_log`;
  `uncovered_no_replay_revokes_every_mcp_token`; `the_safety_copy_restores_back`.
  `tests/restore.rs`: `every_write_comes_back_after_a_restore` — a store with a log in a temp folder; seed; setup and a
  second account; a pairing; a board push; a web write; `training` `log_set`, `correct_set`, `save_exercise`; a
  picture; HA options; an MCP token; `backup_once`; then all of those again with new values, a password change, an
  account removed, a device revoked, an MCP token revoked; snapshot every table less bookkeeping and the digest;
  `run(Default)`; reopen → equal snapshot and digest, the removed account and revoked token stay so, no web session;
  `a_restore_of_todays_copy_keeps_todays_copy` (sha256 of `workout-<today>.db` unchanged after the restore and a
  start's backup).
- [ ] **Step 2: Run** `--lib slices::restore`, `--test restore` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `--lib slices::restore`, `--lib slices::db`, `--test restore`, `--test slice_boundaries`,
  `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): the restore slice: replay through the owners, stop before a partial swap`.

### Task 11: `workoutd --restore`, `--list-backups`, `--remove-copy`

**Files:**
- Modify: `server/src/main.rs` (`enum Command { Serve, Downgrade(i64), ListBackups, RemoveCopy(String), Restore { copy:
  String, mode: Mode, accept_partial: bool } }`; printing; exit codes; for `Restore`, the data folder must be owned by
  the effective user, else exit 1 "run as the server's user")
- Test: unit tests in `main.rs`; `server/tests/restore_cli.rs` (new; runs `env!("CARGO_BIN_EXE_workoutd")` with
  `WORKOUT_DATA_DIR` in a temp folder and `WORKOUT_LISTEN=127.0.0.1:<free port>`)

**Interfaces:**
- Consumes: Task 10's `run`, `list_backups`, `remove_copy`, `Mode`.
- Arguments: `--restore <copy> [--no-replay] [--accept-partial]`, `--list-backups`, `--remove-copy <name>`,
  `--downgrade-to <n>`; anything else → exit 1 with the usage line.
- Output: `--list-backups` one row per copy, newest first, columns `NAME  MADE  SIZE  RECORDS  SETS  PICTURES
  ACCOUNTS  CHANGE LOG`; `MADE` as the Global Constraints' time format; `CHANGE LOG` `covered: <k> changes after it`
  or `not covered: restores as it was`. `--restore` prints the spec's step 6 summary, ending
  `every web login has ended: log in again`; on exit 2 every failed entry and `nothing was changed`.

- [ ] **Step 1: Write the failing tests:** parsing: `restore_with_no_replay_parses`, `an_unknown_argument_is_refused`,
  `remove_copy_needs_a_name`; `local_offset_formats_both_times` (`+0100` → `2026-12-30 20:15 UTC (21:15 local)`; no
  offset → UTC only). `restore_cli.rs`: `restore_while_the_server_runs_exits_1` (serve, `--restore` → 1, stderr "the
  server is running"; stop by pid); `downgrade_while_the_server_runs_exits_1`; `list_backups_runs_while_the_server_runs`;
  `a_restore_exits_0_and_the_server_starts_on_it` (serve, stop, `--restore <today>` → 0, serve → health 200).
- [ ] **Step 2: Run** `cargo test --locked --bin workoutd`, `--test restore_cli` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** the same, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): workoutd --restore, --list-backups and --remove-copy`.

### Task 12: `server/tools/restore.sh`

**Files:**
- Create: `server/tools/restore.sh` (0755), `server/tools/restore.test.sh` (plain-binary mode only)
- Test: `server/tools/restore.test.sh`

**Interfaces:**
- Consumes: Task 11's commands and exit codes.
- Behaviour as the spec's "`server/tools/restore.sh`": usage lines; Docker mode `docker compose -f <compose-file>
  [-p <project>]` (default `server/compose.yaml` beside the script's folder), service `workoutd`; passes
  `-e WORKOUTD_LOCAL_OFFSET=$(date +%z)` (Docker) or the env (binary); asks `Restore <copy>? The server stops for it.
  [y/N]` unless `--yes`; always starts the service again after `--restore`; health by `exec -T workoutd wget -qO-
  http://127.0.0.1:8787/api/v1/health`, 60 s; `--remove <name>` runs `--remove-copy`; plain-binary mode never stops or
  starts, waits 120 s for `<url>/api/v1/health` with `--url`. `set -euo pipefail`; nothing written outside the volume
  or `--data`.

- [ ] **Step 1: Write the failing test script:** `restore.test.sh` uses `target/debug/workoutd` (`cargo build
  --locked`), makes a data folder in `$TMPDIR`, serves on a free port, checks `--list-backups` shows today's copy,
  `restore.sh --binary … --data … <today> --yes` exits 1 while serving, stops the server, runs it again → 0, starts the
  server, `--url` health → 0, `--remove before-restore-<stamp>` → 0 and the file gone, and `git status --porcelain` is
  unchanged.
- [ ] **Step 2: Run** `bash server/tools/restore.test.sh` → FAIL (no script).
- [ ] **Step 3: Implement** `restore.sh`.
- [ ] **Step 4: Run** `bash -n` on both, `shellcheck` on both (skip with a note when not installed),
  `bash server/tools/restore.test.sh` → PASS.
- [ ] **Step 5: Commit** `feat(server): restore.sh for Docker and the plain binary`.

### Task 13: The README, the slices spec and ARCHITECTURE

**Files:**
- Modify: `server/README.md` ("Data and backups", "Restore"),
  `docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md` ("Upgrade and rollback": the line "Restoring a
  backup stays only for a damaged file …" points to the data-safety spec), `ARCHITECTURE.md` (the `db` row: version 4,
  the change log, the server lock; a `restore` row; `main.rs`'s commands)
- Test: `git diff --check`

**Interfaces:**
- "Data and backups" adds: the first copy of a day stays; the change log (where, what it holds: the same secrets as
  the database, hashes only; kept as long as the oldest backup needs it); **a remote copy needs `changes/` beside
  `backup/`: a copy without its log restores only as it was**; the server lock; the bookkeeping list gains "an MCP
  token's last-used time" (finding 11).
- "Restore", in this order: **Bring back a damaged or lost database** (`server/tools/restore.sh` lists, with sizes;
  `restore.sh <day>`; what comes back: with the change log nothing written since the copy is lost, the board resends
  its own records anyway, every web login ends — findings 1, 3); `--no-replay` and what it does not bring back; a copy
  the log does not cover (MCP tokens end, accounts and devices to check); a replay that fails changes nothing, and
  `--accept-partial`; **Undo a restore** (`restore.sh before-restore-<stamp> --no-replay`); **Safety copies** (never
  pruned; `restore.sh --remove <name>`); the plain binary; **What the tool does** (the safety copy first, inside the
  volume, never in the repo — findings 5, 7; files made as the server's user, no hand copy — finding 6; the start after
  it keeps today's copy — finding 4); **Back to an older server** (`--downgrade-to 3`, or `2`; refused while the server
  runs; **always before starting an older image**, which refuses a version-4 database and under `unless-stopped`
  restarts again and again). The old "From a backup" block, the `data-before-restore` copy and the `sqlite3` line go.

- [ ] **Step 1: Write the sections.** Every command in them is one the tool or the binary accepts (Tasks 11, 12).
- [ ] **Step 2: Check** each of the drill's findings 1, 3, 4, 5, 6, 7, 11 against the new text (one line each in the
  commit body); `git diff --check` → clean.
- [ ] **Step 3: Commit** `docs(server): restore with the change log; README errors from the restore drill fixed`.

### Task 14: The drill as the end-to-end proof (runs A and D)

**Files:**
- Modify: `docs/walks/2026-12-30-restore-drill/drill.py` (new commands below; `cmd_change` also changes `late`'s
  password through its own login)
- Create: `docs/walks/2026-12-31-restore-drill-change-log.md` (results)
- Test: the drill itself

**Interfaces:**
- New drill commands: `restore <copy> [flags…]` (runs `server/tools/restore.sh --binary <bin> --data <dir> <copy>
  --yes [flags…]`; `DRILL_BIN`, `DRILL_DATA` env); `verify-full <snap>` (exit 1 on any difference between the
  snapshot and now: records by kind, hidden, data, writer, `changed_at_ms`; pictures byte for byte; accounts; devices;
  MCP token list; HA options); `security-check` (exit 1 unless: revoked MCP token 401, the new one 200, `guest` login
  401, `late` with its new password 200 and its old one 401, the old cookie 401); `board-view-diff --expect-none`
  (exit 1 when the board and the server differ).

- [ ] **Step 1: Run A (plain binary, own port, scratchpad data):** `setup`, `populate`, restart (backup), `change`,
  `board-sync`, `snapshot before-restore`, stop the server, `restore <today>`, start, `verify-full before-restore` →
  0, `security-check` → 0, `board-sync`, `board-view-diff --expect-none` → 0. Then a crash case: kill the server with
  SIGKILL during a `change` loop, `restore <today>` without starting, start: every write the server answered 200 before the kill (the drill
  records each id it got a reply for) is present, and nothing it got no reply for is half there (a set without its
  session).
- [ ] **Step 2: Ask the orchestrator to queue Run D** (Docker): Run A's first part with `restore.sh --compose-file
  <temp compose: the image from docker-build.sh, port 18798, volume restore-drill-data>`; the orchestrator runs it
  through the shared test queue and hands back the log.
- [ ] **Step 3: Write the walk doc** with each run's numbers (as the first drill's tables) and commit
  `docs(walks): restore drill with the change log, 2026-12-31`.
