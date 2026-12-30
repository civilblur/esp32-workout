# Data safety before production: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A restore from any kept daily copy brings back everything written since it (web, MCP, board, pictures,
accounts, devices, MCP tokens), keeps revoked things revoked, never deletes anything, and runs as one command for
Docker and the plain binary.

**Architecture:** The `db` slice gains a change log (`<data>/changes/<log id>/<day>.jsonl`): every owner commits through
`Locked::write`, which appends the owner's changes (write-ahead, fsync) and records the last entry's number in the new
table `change_log_state` (database version 4) in the same transaction. A new `restore` slice (no tables) builds the
restored database beside the live one, replays the log through each owner's `replay` entry point and swaps it in by
`rename`. `workoutd --restore` does the restore; `server/tools/restore.sh` lists, asks, stops, runs it, starts and
waits for health. A server lock keeps restore and downgrade away from a running server.

**Tech Stack:** Rust 1.100 (`File::try_lock` is std), rusqlite 0.37 (`Connection::total_changes`), serde_json, sha2;
bash for `restore.sh`; Python 3 for the drill driver. No new crate.

**Spec:** `docs/superpowers/specs/2026-12-30-data-safety-design.md` (all of it; "Enforcement" for Task 6, "Restore" for
Tasks 8–10).

## Global Constraints

- No new crate (`server/tools/vendor.sh` and the offline Docker build untouched). No API, board, firmware or web change.
- `SCHEMA_VERSION = 4`; migration `0004_change_log.sql`: `CREATE TABLE change_log_state (id INTEGER PRIMARY KEY CHECK
  (id = 1), log_id TEXT NOT NULL, n INTEGER NOT NULL);`, down file `DROP TABLE change_log_state;`.
- Log files: `<data>/changes/` 0700, `<data>/changes/<log id>/` 0700 (32 lowercase hex), `<YYYY-MM-DD>.jsonl` 0600,
  UTC day of `at_ms`; one JSON object per line: `n`, `at_ms`, `by`, `owner`, `kind`, `body` (spec table "Files").
- Write-ahead, then commit: append + `fsync` before `commit`; a failed append rolls back and fails the write; a
  closure that changed rows and returned no change fails with `StoreError::Internal("unlogged write")`.
- Bookkeeping (never logged) is exactly `BOOKKEEPING_TABLES` = `web_sessions`, `change_log_state` and
  `BOOKKEEPING_COLUMNS` = `devices.last_seen_ms`, `ha_options.updated_at_ms`, `mcp_tokens.last_used_ms`.
- Only server-written record versions are ever dropped by a restore; device record versions, pictures, accounts,
  devices, MCP tokens and HA options are always replayed. A dropped record not stored comes back **hidden**.
- Names: safety copy `workout-before-restore-<YYYYMMDDTHHMMSSZ>.db`; damaged files `backup/damaged-<stamp>/`;
  restored build `workout.db.restore`; lock `<data>/workoutd.lock`.
- `--restore` exit codes: 0 restored; 1 refused, nothing changed; 2 failed before the swap, nothing changed; 3 restored,
  some entries not replayed. `restore.sh` adds 4: health did not come within its wait.
- Times on screen and in `--until`: UTC, `YYYY-MM-DDTHH:MM[:SS]Z`.
- New terms go into `docs/GLOSSARY.md` first (Task 1).
- Every commit compiles (`cargo test --locked --no-run`).
- Fast checks only, per task: in `server/`, `cargo test --locked --lib <module>`, `--test <file>` one at a time,
  `--no-run`, `cargo clippy --locked --all-targets -- -D warnings`, `cargo fmt --check`; `bash -n` and `shellcheck` for
  the script. No full suite, no Docker build, no smoke: the orchestrator runs the merge check and the Docker drill
  through the shared test queue (Task 12 says which run is queued).
- Never port 8787, the `workout-data` volume, `server/.env`, the board or a serial port. Throwaway servers on your own
  port and a scratchpad data folder; stop what you start by pid.

## Review Focus

1. **A crash between the log append and the commit** must not make a replay invent a write: the entry is `void` at the
   next start. Pinned by `db::change_log::tests::an_entry_ahead_of_the_database_is_void_at_start` (Task 2).
2. **A restore that fails half way** leaves the live database untouched and the server startable: pinned by
   `restore::tests::a_failure_before_the_swap_changes_nothing` (Task 8) and `restore.sh` starting the service on every
   exit code (Task 10).
3. **A server-written set logged after `--until`** is kept hidden, and the board's copy of a dropped edit loses to the
   reasserted version: pinned by `records::tests::reassert_beats_every_dropped_version` and
   `restore::tests::until_keeps_a_later_web_set_hidden` (Tasks 3, 8).
4. **An older server writing without the log** (after a downgrade) must not leave old copies wrongly "covered": pinned
   by `db::change_log::tests::a_database_without_state_starts_a_new_log` and
   `tests/store_open.rs::a_newer_database_is_refused` (Task 2).
5. **A second restore after a `--until` restore** keeps the first one's dropped writes dropped: pinned by
   `restore::tests::an_earlier_restores_dropped_entries_stay_dropped` (Task 8).

---

### Task 1: Words, the server lock, and the downgrade behind it

**Files:**
- Modify: `docs/GLOSSARY.md` (server section, beside "Database id"): **Change log** (the server's append-only file of
  every change its owners commit, `<data>/changes/`, replayed after a restore; not the board's journal), **Change log
  entry** (one line: `n`, time, who, owner, kind, body), **Replay** (applying the entries newer than a copy through
  the owners), **Safety copy** (the copy of the live database a restore makes first, `workout-before-restore-…`),
  **Server lock** (`workoutd.lock`, held while the server runs), **Covered** (a copy whose place is in the current
  change log with no gap after it). Fix "Outbox": drop "only acknowledged months may be dropped when the journal
  fills" (not built; drill "The board").
- Create: `server/src/slices/db/lock.rs`
- Modify: `server/src/slices/db/mod.rs` (`mod lock; pub use lock::{ServerLock, LockError};`, `downgrade` takes the
  lock and goes down several versions), `server/src/main.rs` (take the lock before `open_for_server`; `--downgrade-to`
  takes it)
- Test: `server/src/slices/db/lock.rs` (unit), `server/src/slices/db/mod.rs` (unit)

**Interfaces:**
- Produces: `pub struct ServerLock` (holds the `File`; released on drop);
  `pub fn ServerLock::take(data_dir: &Path) -> Result<ServerLock, LockError>`;
  `pub enum LockError { Running, Io(std::io::Error) }` with `Display` "the server is running: stop it first";
  `pub fn downgrade(path: &Path, to: i64, lock: &ServerLock) -> Result<(), StoreError>` (runs the down files from
  `SCHEMA_VERSION` to `to` in one transaction; refuses `to >= current` or `to < 2`).

- [ ] **Step 1: Write the failing tests.** `lock::tests::a_second_take_is_refused_while_the_first_lives` (take, take →
  `Err(Running)`; drop first; take → Ok); `lock::tests::the_lock_file_is_0600`;
  `db::tests::downgrade_needs_the_lock` (signature: a `&ServerLock`); keep `downgrade_from_3_keeps_every_record` and
  `downgrade_refuses_other_versions` passing with the new signature.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::db` → FAIL (no `lock`).
- [ ] **Step 3: Implement.** `OpenOptions::new().create(true).write(true).mode(0o600)`, then `File::try_lock()`;
  `TryLockError::WouldBlock` → `Running`. `main`: `let _lock = ServerLock::take(&config.data_dir)?` right after
  `private_or_safe_dir`, held until `main` returns; `--downgrade-to` takes it and on `Running` prints
  `downgrade of <path> refused: the server is running: stop it first`, exit 1.
- [ ] **Step 4: Run** `--lib slices::db`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): server lock; downgrade refuses while the server runs`.

### Task 2: Database version 4 and the change log

**Files:**
- Create: `server/migrations/0004_change_log.sql`, `server/migrations/0004_change_log.down.sql`,
  `server/src/slices/db/change_log.rs`
- Modify: `server/src/slices/db/mod.rs` (`SCHEMA_VERSION = 4`, `MIGRATIONS`, `DOWNGRADES`; `Store` holds
  `Mutex<Inner { conn, log: Option<ChangeLog> }>`; `Locked::{write, replay, bookkeeping}`; `open_for_server` gains
  `changes_dir`; `open_for_restore`; `server_writer` made in `init`, never lazily), `server/src/slices/db/backup.rs`
  (`pub const BOOKKEEPING_TABLES` gains `change_log_state`; both lists `pub`; `private_files` also tightens
  `changes/`), `server/src/config.rs` (`pub fn changes_dir(&self) -> PathBuf` = `data_dir/changes`),
  `server/src/main.rs` (pass `config.changes_dir()`), `server/tests/boundaries/mod.rs` (`OWNERS`:
  `("change_log_state", "db")`)
- Test: `server/src/slices/db/change_log.rs` (unit), `server/tests/store_open.rs`, `server/tests/backup.rs`

**Interfaces:**
- Produces (all `pub(in crate::slices)` unless marked `pub`):
  `pub enum Owner { Records, Pictures, Accounts, Devices, McpAccess, HomeAssistant, Log }` (serde `snake_case`);
  `pub struct Change { pub owner: Owner, pub kind: &'static str, pub by: String, pub body: serde_json::Value }`;
  `pub struct LoggedChange { pub n: i64, pub at_ms: i64, pub by: String, pub owner: Owner, pub kind: String, pub body: Value }`;
  `pub struct WriteTx<'a>` (derefs to `rusqlite::Transaction<'a>`), `pub struct Bookkeeping<'a>` (derefs to
  `Connection`);
  `fn Locked::write<T, E: From<StoreError>>(&mut self, now_ms: i64, f: impl FnOnce(&WriteTx<'_>) -> Result<(T, Vec<Change>), E>) -> Result<T, E>`;
  `fn Locked::replay<E: From<StoreError>>(&mut self, n: i64, f: impl FnOnce(&WriteTx<'_>) -> Result<(), E>) -> Result<(), E>` (commits with `change_log_state.n = n`, appends nothing);
  `fn Locked::advance_to_log_end(&mut self) -> Result<i64, StoreError>`;
  `fn Locked::bookkeeping(&self) -> Bookkeeping<'_>`;
  `pub fn Store::open_for_server(path: &Path, backup_dir: &Path, changes_dir: &Path, day: &str) -> Result<Store, StoreError>`;
  `pub fn Store::open_for_restore(path: &Path, changes_dir: &Path) -> Result<Store, StoreError>`;
  `pub struct Place { pub log_id: String, pub n: i64 }`;
  `pub fn change_log::place_of_copy(copy: &Path) -> Result<Option<Place>, StoreError>` (immutable read);
  `pub struct LogReader` with `pub fn open(changes_dir: &Path) -> Result<LogReader, StoreError>` (the current log from
  the newest folder named by the live database, read-only), `pub fn log_id(&self) -> &str`,
  `pub fn after(&self, n: i64) -> Result<Vec<LoggedChange>, StoreError>`,
  `pub fn covers(&self, place: &Place) -> Coverage`;
  `pub enum Coverage { Covered { entries: usize }, OtherLog, Gap { missing_from: i64 } }`;
  `pub fn change_log::prune(changes_dir: &Path, backup_dir: &Path) -> std::io::Result<usize>` (body in Task 7).
- `Store::open` and `open_in_memory` attach no log: `write` then appends nothing and leaves `n` alone, but the
  unlogged-write guard still runs.

- [ ] **Step 1: Write the failing tests** in `change_log.rs`:
  `entries_get_consecutive_numbers_and_one_line_each`;
  `a_write_that_changes_rows_without_a_change_is_refused` (closure `INSERT INTO meta … ` returning `vec![]` →
  `Internal("unlogged write")`, row absent);
  `the_state_row_moves_with_each_commit` (`change_log_state.n` equals the last line's `n`);
  `a_failed_append_rolls_back` (log folder made read-only → `Err(Io)`, the row absent);
  `an_entry_ahead_of_the_database_is_void_at_start` (append one line by hand with `n` = state + 1, reopen → last line
  is `{"owner":"log","kind":"void","body":{"from":k,"to":k}}`);
  `a_torn_tail_is_cut_at_start`;
  `a_database_without_state_starts_a_new_log` (delete the row, reopen → a new folder, `n` 0);
  `a_log_behind_the_database_starts_a_new_log`;
  `replay_sets_n_and_appends_nothing`;
  `files_are_0600_and_folders_0700`;
  `a_new_day_starts_a_new_file` (two `now_ms` a day apart).
  In `tests/store_open.rs`: `a_version_3_database_opens_as_4_with_a_copy_before`,
  `a_newer_database_is_refused` (`Store::open` on a file with `user_version` 5 → error text "database is version 5,
  this server knows up to 4"; the same check is what makes a version-3 server refuse a version-4 database),
  `downgrade_from_4_to_2_keeps_every_record`.
  In `tests/backup.rs`: `a_copy_carries_its_place_in_the_log` (`place_of_copy` = the state at copy time),
  `the_state_table_does_not_count_as_a_change`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::db::change_log` → FAIL.
- [ ] **Step 3: Implement.** Append: serialize each line, `write_all` all lines, `sync_data`; `sync_all` on the folder
  when the file was created. The guard compares `total_changes()` before and after the closure. Start check as the
  spec's table "Starting". Existing callers of `Store::lock()` that write keep compiling here; Tasks 3–5 move them.
  `content_digest` leaves out `change_log_state` through `BOOKKEEPING_TABLES`.
- [ ] **Step 4: Run** `--lib slices::db`, `--test store_open`, `--test backup`, `--test slice_boundaries`, `--no-run`,
  clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): database version 4 and the change log (write-ahead, then commit)`.

### Task 3: The records owner writes through the log; replay and reassert

**Files:**
- Modify: `server/src/slices/records/{mod.rs, store.rs}`
- Test: `server/src/slices/records/mod.rs` (unit), `server/tests/sync_api.rs`, `server/tests/web_records.rs`,
  `server/tests/seed.rs`

**Interfaces:**
- Consumes: Task 2's `Locked::write`, `Locked::replay`, `Change`, `Owner`, `WriteTx`, `LoggedChange`.
- Produces: `push`, `write_web`, `edit`, `apply_seed` unchanged in signature, each through `Locked::write` with one
  `Change { owner: Records, kind: "versions", by, body: {"records": [the stored versions]} }` when anything was stored
  (`by`: `device-writer:<writer>` for a push, `who.id_scope()` for web/MCP, `seed`);
  `pub(in crate::slices) fn Records::replay(&self, e: &LoggedChange) -> Result<(), StoreError>`;
  `pub(in crate::slices) fn Records::reassert(&self, dropped: &[Record]) -> Result<usize, StoreError>` (one logged
  write, `by` `restore`; returns how many versions it wrote);
  `pub(in crate::slices) fn Records::server_writer(&self) -> Result<String, StoreError>`;
  `store::{apply_batch, apply_records_in, apply_web_writes}` take `&WriteTx` and return the stored `Record`s.

- [ ] **Step 1: Write the failing tests:** `a_push_logs_the_versions_it_stored` (a push of 2 where 1 loses → one entry
  with 1 record); `a_repeated_push_logs_nothing`; `a_web_write_logs_its_server_version` (writer = server writer,
  `changed_at_ms` as stored); `replay_of_an_entry_stores_the_same_version` (fresh store, replay → `get` equals the
  original's kind, hidden, data, writer, `changed_at_ms`); `replay_twice_is_a_tie`;
  `reassert_beats_every_dropped_version` (stored v1, dropped v2 newer from the server → after `reassert(&[v2])` the
  stored data is v1's and `wins(stored, v2)`); `reassert_of_a_record_not_stored_stores_it_hidden`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::records` → FAIL.
- [ ] **Step 3: Implement.** Reassert time: `max(now, newest dropped changed_at_ms + 1, stored changed_at_ms + 1)`,
  writer the server's, `seq` none; for a stored record its data and hidden, else the newest dropped version's data with
  `hidden: true`. `tell_changes` after each logged commit as today.
- [ ] **Step 4: Run** `--lib slices::records`, `--test sync_api`, `--test web_records`, `--test seed`, `--no-run`,
  clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): records commit through the change log; replay and reassert`.

### Task 4: Accounts, devices and MCP tokens through the log

**Files:**
- Modify: `server/src/slices/accounts/{mod.rs, store.rs}`, `server/src/slices/devices/{mod.rs, store.rs}`,
  `server/src/slices/mcp_access/{mod.rs, store.rs}`
- Test: unit tests in each `mod.rs`; `server/tests/{accounts.rs, pairing.rs, mcp_tokens.rs, session_gone.rs}`

**Interfaces:**
- Produces: logged writes (spec table "Files"): `accounts` `created` (setup, create), `password` (change_password),
  `removed` (remove); `devices` `paired`, `revoked`; `mcp_access` `created`, `revoked`. Bookkeeping through
  `Locked::bookkeeping()`: `create_session`, `delete_session`, `purge_expired_sessions`, `delete_other_sessions` (inside
  the password change's `write`, allowed: it returns a change), `devices::touch`, `mcp_access::touch`.
  `pub(in crate::slices) fn Accounts::replay(&self, e: &LoggedChange) -> Result<(), StoreError>`, same for `Devices`
  and `McpAccess`; `pub(in crate::slices) fn Accounts::end_all_logins(&self) -> Result<usize, StoreError>`;
  `pub(in crate::slices) fn McpAccess::revoke_all(&self) -> Result<usize, StoreError>` (one logged `revoked` per token).
- Store functions that write a logged table take `&WriteTx`; bookkeeping ones take `&Bookkeeping` (Task 6's rule 10
  checks this).

- [ ] **Step 1: Write the failing tests:** per slice, `<write>_logs_<kind>` for each write above (the body has the
  spec's keys, the hash and never the password or token); `replay_<kind>_matches_the_original` (fresh store: the row
  equals the original's, ids kept); `a_login_logs_nothing`; `a_device_request_logs_nothing`;
  `an_mcp_call_logs_nothing`; `replay_of_removed_takes_its_tokens_along`; `end_all_logins_ends_every_session`;
  `revoke_all_logs_one_entry_per_token`.
- [ ] **Step 2: Run** `--lib slices::accounts`, `slices::devices`, `slices::mcp_access` → FAIL.
- [ ] **Step 3: Implement.** Replay inserts with the logged ids; `revoked` keeps an earlier `revoked_at_ms`.
- [ ] **Step 4: Run** the three `--lib` filters, `--test accounts`, `--test pairing`, `--test mcp_tokens`,
  `--test session_gone`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): accounts, devices and MCP tokens commit through the change log`.

### Task 5: Pictures and the board's HA options through the log

**Files:**
- Modify: `server/src/slices/pictures/{mod.rs, store.rs}`, `server/src/slices/home_assistant/{mod.rs, store.rs}`
- Test: unit tests; `server/tests/{pictures.rs, ha_api.rs}`

**Interfaces:**
- Produces: `pictures` `added` (only `is_new`; body bytes base64, standard alphabet with padding, hand-written in
  `pictures/model.rs` or an existing helper: no crate); `home_assistant` `options` only when the body differs from the
  stored one, else `store::touch(&Bookkeeping, now)` (updated_at only). `store::put` splits into
  `put_body(&WriteTx, body, now)` and `touch(&Bookkeeping, now)`.
  `pub(in crate::slices) fn Pictures::replay(&self, e: &LoggedChange) -> Result<(), StoreError>` (refuses an id that is
  not the bytes' id; no size limit); `pub(in crate::slices) fn HaState::replay(&self, e: &LoggedChange) -> Result<(), StoreError>`.

- [ ] **Step 1: Write the failing tests:** `a_new_picture_logs_its_bytes`; `the_same_picture_again_logs_nothing`;
  `replay_restores_the_bytes_over_the_limit` (a store at `MAX_PICTURES_BYTES`, replay of one more → stored);
  `replay_refuses_bytes_that_are_not_the_id`; `the_same_ha_options_log_nothing`; `changed_ha_options_log_the_body`;
  `replay_of_ha_options_stores_the_body`.
- [ ] **Step 2: Run** `--lib slices::pictures`, `--lib slices::home_assistant` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** both `--lib` filters, `--test pictures`, `--test ha_api`, `--test backup`, `--no-run`, clippy,
  fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): pictures and HA options commit through the change log`.

### Task 6: Boundary rules 9–12

**Files:**
- Modify: `server/tests/boundaries/mod.rs` (rules 9–12; `ALLOWED` gains `("restore", &["db", "records", "pictures",
  "accounts", "devices", "mcp_access", "home_assistant"])` and `api` gains `restore`), `server/tests/slice_boundaries.rs`
  (fixtures)
- Test: `server/tests/slice_boundaries.rs`

**Interfaces:**
- Consumes: `workoutd::slices::db::backup::{BOOKKEEPING_TABLES, BOOKKEEPING_COLUMNS}` (Task 2).
- Rules exactly as the spec's "Enforcement" item 2. Rule 10's function scan: after `strip_comments`, find each `fn`
  item, its parameter list up to the matching `)`, its body by brace matching; a body holding a rule-4 write statement
  literal needs `&WriteTx` or `&Bookkeeping` in the parameters; for `&Bookkeeping`, the statement's table (after
  `INTO`, `UPDATE`, `FROM`) is in `BOOKKEEPING_TABLES`, or it is `UPDATE <t> SET <c> =` with `(t, c)` in
  `BOOKKEEPING_COLUMNS`.

- [ ] **Step 1: Write the failing fixtures:** `rule9_refuses_a_transaction_outside_db`
  (`src/slices/records/store.rs`: `c.transaction()` fails; `src/slices/db/mod.rs` passes);
  `rule10_refuses_a_write_without_writetx` (`fn f(c: &Connection) { c.execute("UPDATE records SET hidden = 1", []) }`
  fails; with `tx: &WriteTx<'_>` passes; `fn t(b: &Bookkeeping<'_>) { b.execute("UPDATE devices SET last_seen_ms = 1", []) }`
  passes; the same with `SET name = 1` fails); `rule11_refuses_a_file_write_outside_its_files`
  (`std::fs::write` in `src/slices/records/mod.rs` fails, in `src/slices/db/change_log.rs` passes);
  `rule12_refuses_replay_outside_restore` (`records.replay(&e)` in `src/slices/training/mod.rs` fails, in
  `src/slices/restore/mod.rs` passes; a `fn replay` definition passes anywhere).
- [ ] **Step 2: Run** `cargo test --locked --test slice_boundaries` → FAIL on the new fixtures.
- [ ] **Step 3: Implement** the rules; fix what `the_server_keeps_its_slice_boundaries` reports in `src/` (Tasks 3–5
  should leave nothing).
- [ ] **Step 4: Run** `--test slice_boundaries`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `test(server): boundary rules for the change log (transactions, writes, files, replay)`.

### Task 7: The first copy of a day stays; the log is pruned with the backups

**Files:**
- Modify: `server/src/slices/db/backup.rs` (`Backup::Kept { today: String }`), `server/src/slices/db/change_log.rs`
  (`prune`), `server/src/main.rs` (`backup` calls `change_log::prune` after `prune`; message
  `backup skipped: workout-<day>.db is kept; later changes are in the change log`)
- Test: `server/tests/backup.rs`, `server/src/slices/db/change_log.rs` (unit)

**Interfaces:**
- Produces: `pub enum Backup { Written(PathBuf), Skipped { newest: String }, Kept { today: String } }`;
  `pub fn change_log::prune(changes_dir: &Path, backup_dir: &Path) -> std::io::Result<usize>` (rules in the spec's
  "Keeping and pruning"; returns files and folders removed).

- [ ] **Step 1: Write the failing tests:** `backup.rs`: `a_second_backup_on_one_day_keeps_the_first`
  (`backup_if_changed(day)`, change, again same day → `Kept`, file sha256 unchanged);
  `a_change_on_the_next_day_is_written`; `a_restart_after_a_bad_change_keeps_the_days_copy`.
  `change_log.rs`: `prune_keeps_every_file_after_the_oldest_backups_place`; `prune_removes_a_file_all_at_or_below_it`;
  `prune_keeps_todays_file`; `prune_removes_folders_of_other_logs_no_backup_names`;
  `prune_without_any_placed_backup_keeps_8_days`.
- [ ] **Step 2: Run** `--test backup`, `--lib slices::db::change_log` → FAIL.
- [ ] **Step 3: Implement.** `Kept` is checked before the digest (no need to read the copy).
- [ ] **Step 4: Run** the same, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): keep the first copy of each day; prune the change log with the backups`.

### Task 8: The restore slice

**Files:**
- Create: `server/src/slices/db/files.rs`, `server/src/slices/restore/{mod.rs, model.rs}`
- Modify: `server/src/slices/db/mod.rs` (`mod files;`), `server/src/slices/mod.rs` (`pub mod restore;`)
- Test: `server/src/slices/restore/mod.rs` (unit), `server/tests/restore.rs` (new)

**Interfaces:**
- Consumes: every `replay`, `Records::reassert`, `Accounts::end_all_logins`, `McpAccess::revoke_all`, `LogReader`,
  `place_of_copy`, `Coverage`, `Store::open_for_restore`, `ServerLock`.
- Produces in `db::files` (`pub(in crate::slices)`):
  `fn resolve_copy(backup_dir: &Path, name: &str) -> Result<PathBuf, RestoreRefusal>` (day, `before-restore-…`,
  `pre-v<N>-<day>` or a whole file name; `/` and `..` refused);
  `fn check_copy(copy: &Path) -> Result<CopyFacts, RestoreRefusal>` (`integrity_check` = `ok`, version ≤
  `SCHEMA_VERSION`, its `Place`, counts of records, sets, pictures, accounts);
  `fn safety_copy(db: &Path, backup_dir: &Path, stamp: &str) -> Result<SafetyCopy, StoreError>` (`VACUUM INTO` as a
  backup, else the raw files into `damaged-<stamp>/`);
  `fn build_beside(copy: &Path, db: &Path) -> Result<PathBuf, StoreError>` (`workout.db.restore`, 0600);
  `fn swap_in(built: &Path, db: &Path) -> Result<(), StoreError>` (remove leftover `-wal`, `-shm`, `-journal`; rename);
  `fn discard(built: &Path)`.
  `pub enum SafetyCopy { Copy(PathBuf), Damaged(PathBuf) }`.
- Produces in `restore`:
  `pub enum Mode { Default, Until(i64), NoReplay, ReplayAll }`;
  `pub struct RestoreRequest { pub data_dir: PathBuf, pub copy: String, pub mode: Mode, pub now_ms: i64 }`;
  `pub struct RestoreReport { pub copy: String, pub safety: SafetyCopy, pub db_id: String, pub replayed: BTreeMap<Owner, usize>, pub dropped: usize, pub reasserted: usize, pub failed: Vec<(i64, Owner, String)>, pub accounts: Vec<String>, pub devices: Vec<DeviceRow>, pub mcp_tokens: Vec<TokenRow>, pub covered: bool }`;
  `pub enum RestoreError { Refused(RestoreRefusal), BeforeSwap(StoreError) }` (exit 1 and 2);
  `pub fn run(req: RestoreRequest, lock: &ServerLock) -> Result<RestoreReport, RestoreError>`;
  `pub fn list_backups(data_dir: &Path) -> Result<Vec<BackupRow>, StoreError>`;
  `pub fn list_changes(data_dir: &Path, copy: &str) -> Result<Vec<ChangeRow>, RestoreError>`;
  `model::plan(entries: &[LoggedChange], copy_n: i64, mode: Mode, server_writer: &str) -> ReplayPlan`
  (pure: `apply: Vec<i64>`, `dropped: Vec<[i64; 2]>` as ranges, `dropped_records: Vec<Record>`).
- `run` follows the spec's "Restore" steps 1–5 in order; the mode default for a `before-restore-…` copy is `NoReplay`.

- [ ] **Step 1: Write the failing tests.** `model.rs` unit: `plan_replays_everything_after_the_copy`;
  `plan_skips_void_ranges`; `plan_until_drops_only_server_written_records_after_it`;
  `plan_keeps_device_records_pictures_and_security_after_until`;
  `an_earlier_restores_dropped_entries_stay_dropped`; `plan_no_replay_on_a_before_restore_copy_by_default`.
  `mod.rs` unit: `a_running_server_is_refused` (lock held → `Refused`), `a_damaged_copy_is_refused`,
  `an_uncovered_copy_needs_no_replay`, `a_name_with_a_slash_is_refused`,
  `a_failure_before_the_swap_changes_nothing` (make `build_beside` fail via a read-only data folder after the safety
  copy: live database sha256 unchanged, no `workout.db.restore` left, exit kind `BeforeSwap`),
  `until_keeps_a_later_web_set_hidden`, `the_safety_copy_is_in_the_volume_and_restores_back`.
  `tests/restore.rs`: `every_write_comes_back_after_a_restore` — a server store with a log in a temp folder; seed;
  setup + a second account; a pairing; a board push; a web write; one MCP-style `training` command
  (`log_set`, `correct_set`, `save_exercise`); a picture; HA options; an MCP token; `backup_once`; then after it: all
  of those again with new values, a password change, an account removed, a device revoked, an MCP token revoked;
  snapshot every table less bookkeeping and the content digest; `run(Default)`; reopen → equal snapshot and digest, the
  removed account and revoked token stay so, no web session left; `a_restore_of_todays_copy_keeps_todays_copy`
  (sha256 of `workout-<today>.db` unchanged after the restore and a start's backup).
- [ ] **Step 2: Run** `--lib slices::restore`, `--test restore` → FAIL.
- [ ] **Step 3: Implement.** Replay failures are collected, not raised (spec "Replay"); `quick_check` before closing
  the build; the summary's lists read through the owners after the swap.
- [ ] **Step 4: Run** `--lib slices::restore`, `--lib slices::db`, `--test restore`, `--test slice_boundaries`,
  `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): the restore slice: safety copy, replay through the owners, atomic swap`.

### Task 9: `workoutd --restore`, `--list-backups`, `--list-changes`

**Files:**
- Modify: `server/src/main.rs` (argument parsing into `enum Command { Serve, Downgrade(i64), ListBackups,
  ListChanges(String), Restore { copy: String, mode: Mode } }`; printing; exit codes; the data folder must be owned by
  the effective user for `Restore`, else exit 1 "run as the server's user")
- Test: `server/src/main.rs` unit tests for parsing; `server/tests/restore_cli.rs` (new; runs
  `env!("CARGO_BIN_EXE_workoutd")` with `WORKOUT_DATA_DIR` in a temp folder, `WORKOUT_LISTEN=127.0.0.1:0`)

**Interfaces:**
- Consumes: Task 8's `run`, `list_backups`, `list_changes`, `Mode`.
- Arguments: `--restore <copy> [--until <YYYY-MM-DDTHH:MM[:SS]Z> | --no-replay | --replay-all]`, `--list-backups`,
  `--list-changes <copy>`, `--downgrade-to <n>`; anything else → exit 1 with the usage line.
- Output: `--list-backups` one row per copy, columns `NAME  SIZE  RECORDS  SETS  PICTURES  ACCOUNTS  CHANGE LOG`
  (`covered: <k> changes after it` / `not covered: restores as it was`); `--list-changes` lines
  `<n>  <UTC time>  <who>  <owner>  <summary>`; `--restore` the spec's step 5 summary, ending with
  `every web login has ended: log in again`.

- [ ] **Step 1: Write the failing tests:** parsing: `restore_with_until_parses_utc`,
  `until_without_z_is_refused`, `two_modes_are_refused`, `an_unknown_argument_is_refused`.
  `restore_cli.rs`: `restore_while_the_server_runs_exits_1` (start the binary serving, then `--restore` → exit 1,
  stderr "the server is running"; stop it by pid); `downgrade_while_the_server_runs_exits_1`;
  `list_backups_runs_while_the_server_runs`; `a_restore_exits_0_and_the_server_starts_on_it` (serve, write through
  HTTP is not needed: the start's backup and the seed are enough; stop; `--restore <today>` → 0; serve again → health
  200).
- [ ] **Step 2: Run** `cargo test --locked --bin workoutd`, `--test restore_cli` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** the same, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): workoutd --restore, --list-backups and --list-changes`.

### Task 10: `server/tools/restore.sh`

**Files:**
- Create: `server/tools/restore.sh` (mode 0755)
- Test: `server/tools/restore.test.sh` (new; plain-binary mode only, against a temp data folder and a server on a free
  port started and stopped by pid)

**Interfaces:**
- Consumes: Task 9's commands and exit codes.
- Behaviour exactly as the spec's "`server/tools/restore.sh`": usage lines; Docker mode uses
  `docker compose -f <compose-file> [-p <project>]` (default `server/compose.yaml` relative to the script), service
  `workoutd`; asks `Restore <copy>? The server stops for it. [y/N]` unless `--yes`; always starts the service again
  after `--restore` whatever its code; health by `exec -T workoutd wget -qO- http://127.0.0.1:8787/api/v1/health`,
  60 s; plain-binary mode never stops or starts, waits 120 s for `<url>/api/v1/health` when `--url` is given. `set -euo
  pipefail`; no file written outside the volume or `--data`.

- [ ] **Step 1: Write the failing test script:** `restore.test.sh` builds nothing (uses `target/debug/workoutd` from
  `cargo build --locked`), makes a data folder, serves on a free port, makes a change (`--list-backups` shows today's
  copy), checks `restore.sh --binary … --data … today --yes` exits 1 while serving, stops the server, runs it again →
  0, starts the server, `--url` health → 0, and that `git status --porcelain` in the repo is unchanged.
- [ ] **Step 2: Run** `bash server/tools/restore.test.sh` → FAIL (no script).
- [ ] **Step 3: Implement** `restore.sh`.
- [ ] **Step 4: Run** `bash -n server/tools/restore.sh`, `shellcheck server/tools/restore.sh server/tools/restore.test.sh`
  (skip with a note when not installed), `bash server/tools/restore.test.sh` → PASS.
- [ ] **Step 5: Commit** `feat(server): restore.sh for Docker and the plain binary`.

### Task 11: The README, the slices spec and ARCHITECTURE

**Files:**
- Modify: `server/README.md` ("Data and backups", "Restore"), `docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md`
  ("Upgrade and rollback": the line "Restoring a backup stays only for a damaged file …" points to the data-safety
  spec), `ARCHITECTURE.md` (the `db` row: version 4, the change log, the server lock; a new `restore` row; `main.rs`'s
  commands)
- Test: none (docs); `git diff --check`

**Interfaces:**
- "Data and backups" adds: the first copy of a day stays; the change log (where, what it holds: the same secrets as the
  database, hashes only; kept as long as the oldest backup needs it; copy it with the backups); the server lock;
  the bookkeeping list gains "an MCP token's last-used time" (finding 11).
- "Restore" is rewritten in this order: **Undo wrong data or a damaged file** (`server/tools/restore.sh` with no
  argument lists; `restore.sh <day>`; what comes back and what does not: the board resends its own records; every web
  login ends; with the change log nothing written since the copy is lost — findings 1, 3); `--until` with
  `--changes` to pick the time; `--no-replay`; **Undo a restore** (`restore.sh before-restore-<stamp>`); the plain
  binary; **what the tool does** (the safety copy first, inside the volume, never in the repo — findings 5, 7; the
  files are made as the server's user, no hand copy — finding 6; the start after it keeps today's copy — finding 4); a
  copy the log does not cover (MCP tokens end, accounts and devices to check); **Back to an older server**
  (`--downgrade-to 3`, or `2`; refused while the server runs). The old `From a backup` block, the `data-before-restore`
  copy and the `sqlite3` line are removed.

- [ ] **Step 1: Write the sections.** Every command in them is one the tool or the binary accepts (Tasks 9, 10).
- [ ] **Step 2: Check** each of the drill's findings 1, 3, 4, 5, 6, 7, 11 against the new text (one line each in the
  commit body); `git diff --check` → clean.
- [ ] **Step 3: Commit** `docs(server): restore with the change log; README errors from the restore drill fixed`.

### Task 12: The drill as the end-to-end proof

**Files:**
- Modify: `docs/walks/2026-12-30-restore-drill/drill.py` (new commands below; `cmd_change` also changes `late`'s
  password through its own login)
- Create: `docs/walks/2026-12-31-restore-drill-change-log.md` (results)
- Test: the drill itself

**Interfaces:**
- New drill commands: `restore <copy> [mode…]` (runs `server/tools/restore.sh --binary <bin> --data <dir> <copy>
  --yes [mode…]`; `DRILL_BIN`, `DRILL_DATA` env), `verify-full <snap>` (exit 1 on any difference between the snapshot
  and now: records by kind, hidden, data, writer, `changed_at_ms`; pictures byte for byte; accounts; devices; MCP token
  list; HA options), `security-check` (exit 1 unless: revoked MCP token 401, the new one 200, `guest` login 401, `late`
  with its new password 200 and its old 401, the old cookie 401), `bad-mcp-run` (MCP renames 3 exercises and logs 2
  sets, prints the UTC time before it), `verify-until <snap>` (the 3 exercises as in the snapshot, the 2 MCP sets
  present and hidden, every board set present and shown), `board-view-diff --expect-none` (exit 1 when the board and
  the server differ).

- [ ] **Step 1: Run A (plain binary, on your own port, scratchpad data):** `setup`, `populate`, restart (backup),
  `change`, `board-sync`, `snapshot before-restore`, stop the server, `restore <today>`, start, `verify-full
  before-restore` → exit 0, `security-check` → 0, `board-sync`, `board-view-diff --expect-none` → 0.
- [ ] **Step 2: Run B (`--until`):** `snapshot clean`, `bad-mcp-run` (note its time T), `board-sync` with 2 new board
  sets, stop, `restore <today> --until T`, start, `board-sync`, `verify-until clean` → 0,
  `board-view-diff --expect-none` → 0.
- [ ] **Step 3: Run C (undo):** stop, `restore before-restore-<stamp of run B>`, start, the 3 exercises carry the bad
  MCP names again, `board-view-diff --expect-none` after `board-sync` → 0.
- [ ] **Step 4: Ask the orchestrator to queue Run D** (Docker): Run A's steps with `restore.sh --compose-file <temp
  compose: image from docker-build.sh, port 18798, volume restore-drill-data>`; the orchestrator runs it through the
  shared test queue and gives back the log.
- [ ] **Step 5: Write the walk doc** with each run's numbers (as the first drill's tables) and commit
  `docs(walks): restore drill with the change log, 2026-12-31`.
