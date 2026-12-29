# Server feature slices with owners: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Split `server/src` into feature slices that each own their tables and are their only writer, with HTTP
handlers as thin adapters, without changing a byte of the `/api/v1` contract.

**Architecture:** `src/slices/<slice>/` per feature; `mod.rs` is the public face, `model.rs` the pure rules,
`store.rs` the private SQL. `slices/db` keeps the one `Mutex<Connection>`, `StoreError`, the daily backup and the
sealed `Credential`; `Store::lock()` ends up `pub(in crate::slices)` and panics when taken twice on one thread.
Writes take a `&dyn Credential` that the owner re-checks inside its lock. `server/tests/slice_boundaries.rs` checks
what the compiler can't.

**Tech Stack:** Rust 1.100 (Homebrew), axum 0.8, rusqlite 0.37 (bundled), tokio. No new crate.

**Spec:** `docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md` (sections "Layout after plan 1",
"Slices, their tables and entry points", "Credentials", "Dependency rules", "Test seams", "Locking and
transactions", "Migration steps").

## Global Constraints

- Start from main **after** branch `backup-changed` has landed (daily copy skipped when nothing changed since the
  newest, by a digest without bookkeeping; 7 kept, oldest first). Rebase `server-slices` onto it before Task 1. Its
  behaviour and tests are part of the frozen contract.
- The `/api/v1` contract is frozen: `protocol/README.md`, `protocol/fixtures/` and every assertion in
  `server/tests/*.rs` stay. A task may change a test's imports and setup, never what a reply or a backup file is
  asserted to be. A failing assertion means the refactor is wrong.
- One `Mutex<Connection>` (owner: one home). No new crate, no dependency change, no schema change.
- Lock order (spec): Home Assistant's `pending` → the store → one of {stream hub, pairing code, HA session-file lock}.
  Never hold a lock across `.await` (R29); a poisoned lock is recovered.
- Fault order of every route stays as `protocol/README.md` lists it: pure shape checks before the lock, the credential
  re-check first inside it. Board `POST /sync` and `PUT /ha-options` keep having no re-check (spec G2).
- An entry point reads `now` from its slice's clock once and passes that same `now` to `is_live` and every check.
- **Every commit compiles:** `cargo test --locked --no-run` passes on each one. A "move" commit holds the `git mv` and
  only the path, `mod` and `use` fixes that make it compile; behaviour-neutral edits come in the next commit.
- New terms go into `docs/GLOSSARY.md` first (CLAUDE.md).
- Fast checks per task, in `server/`: the named test files one at a time (`cargo test --locked --test <name>`),
  `cargo test --locked --lib <module path>`, `cargo test --locked --no-run`,
  `cargo clippy --locked --all-targets -- -D warnings`, `cargo fmt --check`. A whole `cargo test` and everything heavy
  run once, in Task 11, through the shared test queue (owner, 2026-12-27).
- Never touch the live server (port 8787), its compose project or volume; never read or print `server/.env`.

## Review Focus

1. A web write whose session ends while its body is read stores nothing and answers 401: pinned by
   `records::tests::write_web_refuses_an_ended_credential` (Task 4).
2. Two web writes on one record with the same `base_change_no` at once: one stores, the other is 409 `stale`: pinned
   by `web_records::two_writes_on_one_base_store_one` (Task 4).
3. The changes channel is told once per committed change, in order, and not for a push that stored nothing or a seed
   that changed nothing: pinned by `records::tests::changes_told_after_commit_only` (Task 4).
4. A plan closure or a credential check that calls an entry point (a second store lock on one thread) panics in tests
   instead of deadlocking: pinned by `db::tests::a_second_lock_on_one_thread_panics` (Task 3).
5. An edge laundered past the boundary test (an alias, a bare `use crate::slices;`, a `pub use` re-export, SQL in a
   slice's `mod.rs` through `lock().execute`, a `format!`ed table name): pinned by the rule 2 and rule 4 fixtures of
   `slice_boundaries` (Task 2).
6. A web session that expired (not removed) between auth and write is refused, as `require_session` did with its
   `now`: pinned by `accounts::tests::an_expired_session_is_not_live` (Task 6).
7. A route lost or re-methoded in the move: pinned by `contract_routes::every_documented_endpoint_is_routed` (Task 1).
8. A lock poisoned by a panicking writer still serves the next request (R29): pinned by
   `db::tests::lock_recovers_after_a_panic` (Task 3).

---

## File map

| Now | After | Task |
| --- | --- | --- |
| `src/store/mod.rs`, `store/backup.rs` | `src/slices/db/{mod.rs, backup.rs, credential.rs, seams.rs}` | 3 |
| `src/error.rs` | `src/slices/db/error.rs` (`StoreError`), `src/api/error.rs` (`ApiError`) | 3 |
| `src/stats/days.rs` | `src/day.rs` (kernel) | 3 |
| `src/store/records.rs`, `src/conflict.rs`, `src/seed.rs`, `protocol.rs` (`validate`, `data_depth`, `is_how`, `is_set_in_range`, `is_kind`) | `src/slices/records/{mod.rs, store.rs, conflict.rs, model.rs, seed.rs, seams.rs}` | 4 |
| `src/stream_hub.rs` | `src/slices/streams/mod.rs` | 5 |
| `src/store/accounts.rs`, `src/auth.rs` (argon2, limiter, `constant_time_eq`, `dummy_hash`) | `src/slices/accounts/{mod.rs, model.rs, password.rs, store.rs, seams.rs}` | 6 |
| `src/auth.rs` (cookie, bearer, extractors) | `src/api/auth.rs` | 6, 7 |
| `src/store/devices.rs`, `src/pairing.rs` | `src/slices/devices/{mod.rs, pairing.rs, store.rs, seams.rs}` | 7 |
| `src/store/pictures.rs` | `src/slices/pictures/{mod.rs, store.rs, seams.rs}` | 8 |
| `src/stats/` | `src/slices/stats/` | 8 |
| `src/sounds.rs` | `src/slices/sounds/mod.rs` | 8 |
| `src/ha/`, `src/store/ha_options.rs` | `src/slices/home_assistant/` (+ `store.rs`) | 9 |
| `src/api/*.rs` | same files, thin | 4–9 |
| `src/api/mod.rs` `AppState` | holds `Slices` | 4–10 |

---

### Task 1: Contract guard

**Files:**
- Create: `server/tests/contract_routes.rs`

**Interfaces:**
- Consumes: `tests/common/mod.rs` (`TestApp` and its router), `protocol/README.md` "Endpoints" table.
- Produces: `documented_endpoints() -> Vec<(Method, String)>` (in `tests/common/mod.rs`, so plan 2 reuses it); the
  test must pass after every task.

- [ ] **Step 1: Write `every_documented_endpoint_is_routed`.** Take every row of the "Endpoints" table whose first
  cell starts with `` `GET ``, `` `POST ``, `` `PUT `` or `` `DELETE ``; method and path are its first backticked
  words; drop the query; fill path params (`{username}` → `nobody`; `{id}` → `1` under `/devices/`, else 32 × `a`;
  `{sound}/{seconds}.wav` → `chime/1.wav`). Send each with no credential and an empty JSON object as body where the
  method takes one. Assert: at least 40 rows; no reply is 405; no reply is a 404 whose JSON `detail` is `no such path`;
  `GET /api/v1/sounds/chime/1.wav` is 200.
- [ ] **Step 2: Run** `cargo test --locked --test contract_routes` → PASS (it guards today; a failure means the
  parser is wrong, not the router).
- [ ] **Step 3: Commit** `test(server): every documented endpoint is routed`.

### Task 2: Glossary words and the boundary test

**Files:**
- Modify: `docs/GLOSSARY.md` (the section that holds "Device token")
- Create: `server/tests/slice_boundaries.rs`, `server/tests/boundaries/mod.rs`

**Interfaces:**
- Produces: `boundaries::check(files: &[SourceFile], migrations: &[SourceFile]) -> Vec<String>`;
  `pub struct SourceFile { pub path: String /* relative to server/ */, pub text: String }`;
  `boundaries::string_literals(text: &str) -> Vec<String>` (normal and raw strings, escapes kept, whitespace runs
  normalised to one space) and `boundaries::strip_comments(text: &str) -> String`;
  `const ALLOWED: &[(&str, &[&str])]` (the spec's graph; `api` → every slice);
  `const OWNERS: &[(&str, &str)]` (`meta` → `db`, `records` → `records`, `accounts` and `web_sessions` →
  `accounts`, `devices` → `devices`, `pictures` → `pictures`, `ha_options` → `home_assistant`);
  `const READ_ALL: &[&str] = &["src/slices/db/backup.rs"]` (with the spec's reason beside it);
  `const LEGACY: &[&str]` (paths still allowed to break rules 1–4 and 8 while they move).

- [ ] **Step 1: Glossary.** Add, before any code uses them: **Server slice** (a feature's folder under
  `server/src/slices/`: its rules, its tables, its entry points; the only writer of its tables), **Slice owner** (the
  slice that owns a table; every change to it goes through the owner's entry points, which check the input, hold the
  lock for the whole change, apply the conflict rule, save and tell the changes channel), **Credential check** (an
  owner's second look, inside its lock, that the web session, device or MCP token that authorised a request still
  exists and has not expired).
- [ ] **Step 2: Write the checker's tests** in `slice_boundaries.rs`, each on a passing and a failing fixture, each
  message naming file and rule:
  `rule1_refuses_an_edge_not_in_the_graph` (`src/slices/records/mod.rs` naming `crate::slices::accounts::X` →
  `"src/slices/records/mod.rs: records may not use accounts"`);
  `rule2_refuses_grouped_aliased_bare_and_reexported_slice_paths` (`crate::slices::{a, b}`, `use crate::slices as s;`,
  `use crate::slices::records as r;`, `use crate::slices;`, `pub use crate::slices::records::Records;` in `stats`,
  `super::super::accounts` in a slice);
  `rule3_refuses_a_table_outside_its_owners_store` (`"SELECT x FROM devices"` in `src/slices/devices/mod.rs` →
  `"… names table devices outside src/slices/devices/store.rs"`; the same in `devices/store.rs` passes; a comment
  `// FROM devices` passes);
  `rule3_lets_the_backup_read_every_table_and_write_none` (`SELECT … FROM devices` in `db/backup.rs` passes;
  `"UPDATE devices SET …"` there fails);
  `rule4_refuses_sql_and_rusqlite_outside_store_files` (`lock().execute("UPDATE records SET …")` in
  `records/mod.rs`; `format!("SELECT {} FROM {}", a, b)` in `stats/mod.rs`; `use rusqlite::Connection` in
  `records/mod.rs`; all fail; the same in `records/store.rs` and `db/mod.rs` pass);
  `rule5_refuses_a_public_store_module`; `rule6_refuses_seams_in_src`; `rule7_refuses_a_table_without_an_owner`;
  `rule4_lets_identifiers_that_start_like_sql_pass` (`"updated_at_ms"`, `"create_entry"`, `"Update the list"`
  pass; `"UPDATE records SET"` fails);
  `rule8_refuses_appstate_api_mcp_and_config_in_slices_and_slices_in_the_kernel` (`AppState` in `src/mcp/tools.rs`;
  `crate::api::`, `crate::mcp::`, `crate::config::` in a slice; `crate::slices::` in `src/day.rs`; `src/lib.rs`
  declaring `pub mod slices;` passes);
  `legacy_files_are_exempt_from_rules_1_to_4_and_8`.
- [ ] **Step 3: Run** `cargo test --locked --test slice_boundaries` → FAIL to compile.
- [ ] **Step 4: Implement `check`** with plain string scanning (no regex crate). A file's slice is the path segment
  after `src/slices/`; `src/api/`, `src/main.rs` and `src/config.rs` (the environment `main` reads; it names
  Home Assistant's login types) are the adapter `api`; `src/mcp/` the adapter `mcp`; anything else is
  kernel. Rules 1, 2, 8 run on `strip_comments(text)`; rules 3, 4 on `string_literals(text)` (the keyword in upper case
  followed by whitespace, as all of the server's SQL is written; for rule 3 then the table name followed by a
  non-identifier character). `src/lib.rs` is exempt from the kernel part of rule 8.
- [ ] **Step 5: Add `the_server_keeps_its_slice_boundaries`** (walks `server/src/**/*.rs` and
  `server/migrations/*.sql`; asserts `check` is empty) and `legacy_entries_name_existing_paths`. `LEGACY` starts as:
  `src/store/`, `src/api/`, `src/ha/`, `src/stats/`, `src/auth.rs`, `src/pairing.rs`, `src/seed.rs`,
  `src/stream_hub.rs`, `src/conflict.rs`, `src/protocol.rs`, `src/sounds.rs`, `src/error.rs`, `src/main.rs`.
- [ ] **Step 6: Run** `cargo test --locked --test slice_boundaries` → PASS.
- [ ] **Step 7: Commit** `test(server): slice boundary check, with the files still to move`.

### Task 3: `slices/db`, `StoreError`, `Day`, the sealed credential, the double-lock guard

**Files:**
- Create: `server/src/slices/mod.rs`, `server/src/slices/db/{mod.rs, credential.rs, seams.rs}`, `server/src/api/error.rs`
- Move: `src/store/backup.rs` → `src/slices/db/backup.rs`; `src/error.rs` → `src/slices/db/error.rs` (then
  `ApiError` and `From<StoreError> for ApiError` out into `src/api/error.rs`); `src/stats/days.rs` → `src/day.rs`
- Modify: `src/store/mod.rs` (keeps `StoreGuard` and re-exports `slices::db` until Task 4), `src/lib.rs`,
  `src/main.rs`, every `use crate::error::…` and `use crate::stats::days::…`, `server/tests/{backup.rs,
  store_open.rs, ha_session_file.rs, stats.rs}` (paths), `server/tests/boundaries/mod.rs` (`LEGACY`)

**Interfaces:**
- Produces (in `crate::slices::db`):
  - `pub struct Store`: `pub fn open(&Path) -> Result<Store, StoreError>`, `pub fn open_in_memory()`,
    `pub fn lock(&self) -> Locked<'_>` (`pub` until Task 10, then `pub(in crate::slices)`), `pub fn db_id(&self)`,
    `pub fn server_writer(&self)`; `pub const SCHEMA_VERSION: i64 = 2`.
  - `pub struct Locked<'a>`: derefs to `Connection`; made by `lock()`, which panics with
    `"store lock taken twice on one thread"` when this thread already holds this store (a `thread_local!`
    `RefCell<Vec<usize>>` of the held stores' addresses; the guard removes its own in `Drop`). The change-number telling stays in `store::StoreGuard` until Task 4.
  - `pub use error::StoreError;` (same variants as today).
  - The backup: `backup-changed`'s public functions keep their names; one taking a `&Connection` or a lock closure
    takes `&Store` instead and locks inside; `private_files`, `private_or_safe_dir`, `prune` stay `pub`.
  - `pub struct Reader<'a>`: `pub(in crate::slices) fn new(c: &'a Connection) -> Reader<'a>`,
    `pub(in crate::slices) fn conn(&self) -> &Connection`.
  - `pub trait Credential: sealed::Sealed + Send + Sync { fn is_live(&self, r: &Reader<'_>, now_ms: i64) ->
    Result<bool, StoreError>; fn id_scope(&self) -> String; }`, `sealed` declared `pub(crate)` now and
    `pub(in crate::slices)` from Task 10 (the legacy extractors in `src/auth.rs` implement it until Tasks 6–7).
  - `pub(in crate::slices) fn db_id_in(c: &Connection)`, `server_writer_in`, `meta_get`, `meta_set`.
  - `pub mod seams { pub fn with_connection<T>(s: &Store, f: impl FnOnce(&Connection) -> T) -> T; }`
  - The full lock order (spec) as the first doc comment of `slices/db/mod.rs`.
  - `crate::day::Day` (was `stats::days::Day`); `crate::api::error::ApiError`.

- [ ] **Step 1: Write unit tests in `slices/db/mod.rs`:** `lock_recovers_after_a_panic` (a thread panics holding
  `lock()`; the next `lock()` answers `SELECT 1`); `a_second_lock_on_one_thread_panics` (`#[should_panic(expected =
  "store lock taken twice on one thread")]`); `two_threads_lock_in_turn` and `two_stores_on_one_thread_pass` (no false alarm); `db_id_is_made_once`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::db` → FAIL (module missing).
- [ ] **Step 3: Move** backup, `error.rs`, `stats/days.rs` with the path fixes that make it compile; run
  `cargo test --locked --no-run`; commit `refactor(server): move the backup, StoreError and Day out of the way of
  the slices`.
- [ ] **Step 4: Implement** `Store`, `Locked` with its guard, `Reader`, `Credential`, seams; migrations,
  `schema_version`, `meta_*`, `db_id`, `server_writer` into `db/mod.rs`. Remove the moved paths from `LEGACY`.
- [ ] **Step 5: Run** `--lib slices::db`; `--test` `backup`, `store_open`, `ha_session_file`, `stats`,
  `slice_boundaries`, `contract_routes`; `--no-run`; clippy; fmt → PASS. `backup-changed`'s assertions pass as they
  are.
- [ ] **Step 6: Commit** `refactor(server): slices/db holds the store, its errors, the backup and the credential`.

### Task 4: `records` owns the records table

**Files:**
- Create: `server/src/slices/records/{mod.rs, model.rs, seams.rs}`
- Move: `src/store/records.rs` → `slices/records/store.rs`; `src/conflict.rs` → `slices/records/conflict.rs`;
  `src/seed.rs` → `slices/records/seed.rs`
- Modify: `src/protocol.rs` (loses `validate`, `data_depth`, `is_how`, `is_set_in_range`, `is_kind`, and
  `Record::version()`, so the kernel names no slice; `conflict::Version::of(&Record)` replaces it), `src/store/mod.rs`
  (drop `StoreGuard`; `lock()` returns `Locked`), `src/api/{mod.rs, sync.rs, records.rs, stream.rs, stats.rs}`,
  `src/auth.rs` (legacy `AccountAuth` implements `Credential` with `require_session`'s query and `now`),
  `src/ha/client.rs` (`spawn` takes `Arc<Records>`; `watched` uses `records.get`), `src/stats/history.rs`
  (`History::load(&Records)`), `src/main.rs` (`records.apply_seed()`)
- Test: `server/tests/{store_records.rs, seed.rs, backup.rs, ha_api.rs, protocol_fixtures.rs, web_records.rs,
  sync_api.rs, stream.rs}`

**Interfaces:**
- Consumes: Task 3's `Store`, `Locked`, `Reader`, `Credential`.
- Produces (in `crate::slices::records`):
  - `pub struct Records`; `pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> Result<Records, StoreError>`.
  - `pub fn push(&self, req: &PushRequest) -> Result<PushResponse, PushError>` (today's validation order; the
    server's writer is `bad_writer` 422; `server_time_ms` = the `now` read at the start; no credential re-check).
  - `pub fn write_web(&self, req: &WebWriteRequest, who: &dyn Credential) -> Result<WebWriteResponse, WriteError>`
  - `pub fn edit<F>(&self, who: &dyn Credential, plan: F) -> Result<WebWriteResponse, WriteError>
     where F: FnOnce(&RecordsView<'_>) -> Result<Vec<WebWrite>, Refusal>`
  - `pub struct RecordsView<'a>`: `get(&self, id: &str) -> Result<Option<PulledRecord>, StoreError>`,
    `all_of_kind(&self, kind: &str) -> Result<Vec<PulledRecord>, StoreError>`.
  - `pub struct Refusal { pub code: &'static str, pub detail: String }`
  - `pub enum PushError { Invalid(Invalid), Store(StoreError) }`
  - `pub enum WriteError { Invalid(Invalid), Unauthorized, Stale { index: usize }, KindMismatch { index: usize },
     LoggedRecord { index: usize }, Refused(Refusal), Store(StoreError) }`
  - `pub fn apply_seed(&self) -> Result<usize, StoreError>`
  - `pub fn changes(&self, since: i64, limit: usize, exclude_writer: Option<&str>) -> Result<ChangesResponse, StoreError>`
  - `pub fn get(&self, id: &str) -> Result<Option<PulledRecord>, StoreError>`;
    `pub fn all_of_kinds<const N: usize>(&self, kinds: [&str; N]) -> Result<[Vec<PulledRecord>; N], StoreError>`
    (one lock; `stats` maps to `.record`); `pub fn max_change_no(&self)`, `pub fn count(&self)`,
    `pub fn subscribe_changes(&self) -> watch::Receiver<i64>`.
  - `pub use conflict::{Version, wins};` `pub use model::data_depth;`
  - `pub mod seams { pub fn apply_versions(r: &Records, records: &[Record]) -> Result<(usize, usize), StoreError>; }`
  - `AppState` gains `pub records: Arc<Records>`.

- [ ] **Step 1: Write the failing tests.** In `slices/records/mod.rs`: `write_web_refuses_an_ended_credential` (a
  test credential answering false → `WriteError::Unauthorized`, `count()` unchanged; the test credential lives in a
  `#[cfg(test)]` module inside `slices`, so it may implement the sealed trait); `edit_plan_sees_its_own_transaction`
  (the plan reads a record; its `Refusal` stores nothing and comes back as `WriteError::Refused`);
  `edit_runs_the_web_write_rules` (a planned `set` over a stored set with other `data` → `LoggedRecord { index: 0 }`);
  `edit_gives_records_with_their_change_no` (the view's `get` has the stored `change_no`);
  `changes_told_after_commit_only` (a push that stores → one change to the new `max_change_no`; the same push again →
  none; `apply_seed` on a seeded store → none). In `server/tests/web_records.rs`: `two_writes_on_one_base_store_one`
  (two `tokio::spawn`ed writes of one new id, base 0, different `data`: one 200, one 409 `stale` with `index` 0).
- [ ] **Step 2: Run** `cargo test --locked --lib slices::records` → FAIL.
- [ ] **Step 3: Move** the three files with the fixes that compile (`--no-run`); commit `refactor(server): move the
  records store, conflict rule and seed into slices/records`.
- [ ] **Step 4: Implement** the entry points over the moved functions; `write_web` = shape check, then
  `edit(who, |_| Ok(writes))`; every write ends with `tell_changes(&conn)` before the guard drops. `store`, `model`,
  `conflict`, `seed` are private modules. `api/sync.rs` `push` and `api/records.rs` `write` become extract → call →
  map (`Invalid` → today's `invalid()`, `Stale` → 409 `stale` with index, …). The listed tests switch their setup to
  `records.*` or `records::seams::apply_versions`. Moved files leave `LEGACY`.
- [ ] **Step 5: Run** `--lib slices::records`; `--test` `web_records`, `sync_api`, `store_records`, `seed`, `backup`,
  `protocol_fixtures`, `stream`, `ha_api`, `slice_boundaries`, `contract_routes`; `--no-run`; clippy; fmt → PASS.
- [ ] **Step 6: Commit** `refactor(server): records is the only writer of records`.

### Task 5: `streams` with a credential-checked open

**Files:**
- Move: `src/stream_hub.rs` → `src/slices/streams/mod.rs`
- Modify: `src/api/stream.rs` (`open_place` goes), `src/api/{accounts.rs, pairing.rs, mod.rs}` (`hub` → `streams`),
  `src/auth.rs` (legacy `DeviceAuth` implements `Credential` with the `devices::is_live` query until Task 7)
- Test: `server/tests/stream.rs`

**Interfaces:**
- Produces: `pub struct Streams`; `pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> Streams`;
  `pub fn open(self: &Arc<Self>, owner: Owner, who: &dyn Credential) -> Result<Place, OpenError>` (store lock,
  `who.is_live(&reader, now)`, then the hub's lock); `pub enum OpenError { Unauthorized, Busy, Store(StoreError) }`;
  `close_session(&str)`, `close_device(i64)`, `open_streams()`, `Owner`, `Place`, `MAX_STREAMS` unchanged.

- [ ] **Step 1: Write** `streams::tests::open_refuses_an_ended_credential`, `open_refuses_past_the_cap` (the 65th is
  `Busy`).
- [ ] **Step 2: Run** `cargo test --locked --lib slices::streams` → FAIL.
- [ ] **Step 3: Move (compiling commit), then implement `open`;** `api/stream.rs` maps `Unauthorized` → 401, `Busy`
  → 503 `busy`. `src/stream_hub.rs` leaves `LEGACY`.
- [ ] **Step 4: Run** `--lib slices::streams`; `--test` `stream`, `accounts`, `pairing`, `slice_boundaries`;
  `--no-run`; clippy; fmt → PASS.
- [ ] **Step 5: Commit** `refactor(server): streams opens a place only for a live credential`.

### Task 6: `accounts`

**Files:**
- Create: `src/slices/accounts/{mod.rs, model.rs, password.rs, seams.rs}`, `src/api/auth.rs`
- Move: `src/store/accounts.rs` → `slices/accounts/store.rs`
- Modify: `src/auth.rs` (keeps only the device extractor until Task 7), `src/api/{accounts.rs, mod.rs, records.rs,
  pictures.rs, ha.rs, stream.rs, pairing.rs}`, `src/ha/mod.rs` (`is_alive` takes `&dyn Credential` and `now`)
- Test: `server/tests/{accounts.rs, session_gone.rs, argon2_busy.rs}`

**Interfaces:**
- Consumes: `Store`, `Reader`, `Credential` (Task 3), `Streams` (Task 5).
- Produces (in `crate::slices::accounts`):
  - `pub struct WebSession` (private fields; getters `account_id() -> i64`, `username() -> &str`,
    `session_hash() -> &str`, `expires_at_ms() -> i64`; made only by `authenticate`); implements `Credential`
    (`is_live`: the session row exists and `expires_at_ms > now_ms`; `id_scope`: `web:<account_id>`).
  - `pub struct SessionHash` (private; `pub(in crate::slices) fn new(hash: String)`), implements `Credential` (the
    pairing code's session; it never writes, so `id_scope` is `web-session:<first 16 hex of the hash>`).
  - `pub struct Opened { pub token: String, pub username: String, pub expires_at_ms: i64 }`
  - `pub struct Accounts`; `pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>, streams: Arc<Streams>,
     setup_token_env: Option<String>) -> Result<Accounts, StoreError>`; `pub fn setup_token_to_print(&self) -> Option<String>`;
    `pub fn needs_setup(&self) -> Result<bool, StoreError>`;
    `pub async fn setup(&self, username: String, password: String, setup_token: Option<String>, old_cookie: Option<&str>) -> Result<Opened, AccountError>`;
    `pub async fn login(&self, username: String, password: String, old_cookie: Option<&str>) -> Result<Opened, AccountError>`;
    `pub fn logout(&self, cookie_token: &str) -> Result<(), StoreError>`;
    `pub fn authenticate(&self, cookie_token: &str) -> Result<Option<WebSession>, StoreError>`;
    `pub fn list(&self) -> Result<Vec<String>, StoreError>`;
    `pub async fn create(&self, who: &WebSession, username: String, password: String) -> Result<String, AccountError>`;
    `pub async fn change_password(&self, who: &WebSession, current: String, new: String) -> Result<(), AccountError>`;
    `pub fn remove(&self, who: &WebSession, username: &str) -> Result<(), AccountError>`.
  - `pub enum AccountError { AlreadySetUp, BadSetupToken, BadUsername, BadPassword, RateLimited, BadLogin,
     UsernameTaken, CannotRemoveSelf, NotFound, Unauthorized, Busy, Internal }`
  - `pub use model::LoginLimiter; pub use password::ARGON2_SLOTS; pub const SESSION_MS: i64 = 2_592_000_000;`
  - `pub mod seams`: `find`, `remove_now`, `create_now`, `set_hash_now`, `session_exists` (one store call under one
    lock each, for the race tests) and `web_session(&Accounts, cookie_token) -> WebSession` (for tests that call
    entry points with a session).
  - `api/auth.rs`: `SESSION_COOKIE`, `session_cookie`, `cleared_cookie`, `cookie_value`, `is_token`, `bearer`, and
    the extractors `FromRequestParts<AppState> for WebSession` (via a newtype `Web(pub WebSession)` if the orphan rule
    needs it) and `AnyAuth`.
  - `AppState` gains `pub accounts: Arc<Accounts>`, loses `login_limiter`, `setup_token`, `setup_token_generated`.

- [ ] **Step 1: Write unit tests in `slices/accounts`:** `remove_rechecks_the_session_under_the_lock`,
  `change_password_after_removal_writes_nothing`, `an_expired_session_is_not_live` (a session whose
  `expires_at_ms` is now → `is_live(.., now)` false); move `LoginLimiter`'s pure tests beside it.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::accounts` → FAIL.
- [ ] **Step 3: Move** `store/accounts.rs` (compiling commit).
- [ ] **Step 4: Implement** from today's handler bodies (`open_session`, `replace_password`, `check_credentials`,
  `name_is_possible` move as they are; argon2 off the lock, re-check under it). Handlers: extract → call → map
  (`AccountError` → today's status and code; cookies built in the adapter from `Opened`). The races in
  `tests/accounts.rs` (around lines 800–910) and `session_gone.rs` use `accounts::seams`. Moved files leave `LEGACY`.
- [ ] **Step 5: Run** `--lib slices::accounts`; `--test` `accounts`, `session_gone`, `argon2_busy`, `web_records`,
  `pictures`, `ha_api`, `ha_login`, `stream`, `pairing`, `slice_boundaries`, `contract_routes`; `--no-run`; clippy;
  fmt → PASS.
- [ ] **Step 6: Commit** `refactor(server): accounts owns accounts and web sessions`.

### Task 7: `devices` with pairing

**Files:**
- Move: `src/store/devices.rs` → `slices/devices/store.rs`; `src/pairing.rs` → `slices/devices/pairing.rs`
- Create: `src/slices/devices/{mod.rs, seams.rs}`
- Modify: `src/api/{pairing.rs, auth.rs, mod.rs, stream.rs}`; delete `src/auth.rs`
- Test: `server/tests/{pairing.rs, stream.rs}`

**Interfaces:**
- Consumes: `WebSession`, `SessionHash` (Task 6), `Streams` (Task 5).
- Produces: `pub struct Devices`; `pub fn new(db, clock, streams: Arc<Streams>) -> Devices`;
  `pub fn issue_code(&self, who: &WebSession) -> Result<(String, i64), DeviceError>` (session check and the code under
  one store lock; order store, pairing);
  `pub fn pair(&self, code: &str, name: &str) -> Result<(String, i64), DeviceError>` (name first; redeem, then
  `SessionHash::new(hash).is_live` and the insert under one lock);
  `pub fn authenticate(&self, bearer: &str) -> Result<Option<DeviceAuth>, StoreError>` (lookup, `last_seen_ms`);
  `pub fn name(&self, id: i64) -> Result<Option<String>, StoreError>`, `pub fn list(&self) -> Result<Vec<DeviceRow>, StoreError>`,
  `pub fn revoke(&self, id: i64) -> Result<bool, StoreError>` (then `streams.close_device`);
  `pub struct DeviceAuth` (private `device_id`, getter `device_id() -> i64`) implements `Credential`
  (`id_scope`: `device:<id>`); `pub enum DeviceError { BadName, BadCode, Unauthorized, Store(StoreError) }`;
  `seams::device_auth(&Devices, token) -> DeviceAuth`. `AppState` gains `pub devices`, loses `pairing`.

- [ ] **Step 1: Write** `devices::tests::pair_refuses_a_code_whose_session_ended`,
  `revoke_closes_the_device_streams`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::devices` → FAIL.
- [ ] **Step 3: Move (compiling commit). Step 4: Implement;** thin `api/pairing.rs`; the bearer extractor calls
  `devices.authenticate`. Moved files and `src/auth.rs` leave `LEGACY`.
- [ ] **Step 5: Run** `--lib slices::devices`; `--test` `pairing`, `stream`, `sync_api`, `pictures`, `stats`,
  `slice_boundaries`, `contract_routes`; `--no-run`; clippy; fmt → PASS.
- [ ] **Step 6: Commit** `refactor(server): devices owns devices and the pairing code`.

### Task 8: `pictures`, `stats`, `sounds`

**Files:**
- Move: `src/store/pictures.rs` → `slices/pictures/store.rs`; `src/stats/` → `slices/stats/`;
  `src/sounds.rs` → `slices/sounds/mod.rs`
- Create: `src/slices/pictures/{mod.rs, seams.rs}`; `Stats` in `slices/stats/mod.rs`
- Modify: `src/api/{pictures.rs, stats.rs, sounds.rs, mod.rs}`, `src/main.rs`
- Test: `server/tests/{pictures.rs, stats.rs, sounds.rs, backup.rs}`

**Interfaces:**
- Produces: `Pictures::new(db, clock)`;
  `pub fn upload(&self, bytes: &[u8], who: &dyn Credential) -> Result<(String, bool), PictureError>` (JPEG markers;
  then under one lock `is_live`, the total, the insert); `pub fn read(&self, id: &str) -> Result<Option<Vec<u8>>, StoreError>`;
  `pub enum PictureError { BadPicture, Full, Unauthorized, Store(StoreError) }`; `pictures::seams::{put_now, total_bytes}`.
  `Stats::new(records: Arc<Records>, clock)`;
  `pub fn training_days(&self, range: Range, today: Option<Day>) -> Result<TrainingDays, StoreError>`, the same for
  `muscle_groups`, `exercise_list`, and `exercise_series(&self, id: &str, range, today) -> Result<Option<ExerciseSeries>, StoreError>`;
  `pub fn is_readable_exercise(data: &Value) -> bool` (from `history.rs`, made public for plan 2); `Range` stays `pub`.
  `sounds::{prepare, sound}` keep their shape. `AppState` gains `pub pictures`, `pub stats`.

- [ ] **Step 1: Write** `pictures::tests::upload_refuses_an_ended_credential`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::pictures` → FAIL.
- [ ] **Step 3: Move (compiling commit). Step 4: Implement,** thin handlers; moved paths leave `LEGACY`.
- [ ] **Step 5: Run** `--lib slices::pictures`, `--lib slices::stats`; `--test` `pictures`, `stats`, `sounds`,
  `backup`, `slice_boundaries`, `contract_routes`; `--no-run`; clippy; fmt → PASS.
- [ ] **Step 6: Commit** `refactor(server): pictures, stats and sounds are slices`.

### Task 9: `home_assistant`

**Files:**
- Move: `src/ha/` → `src/slices/home_assistant/`; `src/store/ha_options.rs` → `slices/home_assistant/store.rs`
- Modify: `slices/home_assistant/{mod.rs, client.rs}`, `src/api/{ha.rs, sync.rs, stream.rs, mod.rs}`, `src/main.rs`
- Test: `server/tests/{ha_api.rs, ha_client.rs, ha_login.rs, ha_session_file.rs, sync_api.rs}`, `tests/common/`

**Interfaces:**
- Consumes: `Records` (`get`, `subscribe_changes`), `WebSession` (`Credential`), `Store`.
- Produces: `HaState::new(db: Arc<Store>, records: Arc<Records>, data_dir: Option<PathBuf>, env_login: Option<HaEnvLogin>)`;
  today's `WebSession<'a> { store, hash }` becomes `&accounts::WebSession` in `login`, `code`, `logout`, `retry`,
  `options`, `action`, `rest_alarm_test` (each `who.is_live(&reader, now)` under the store lock where `is_alive` was;
  `claim` keeps the order `pending` → store; `save` and `logout` keep store → file lock);
  `pub fn put_device_options(&self, v: &Value) -> Result<(), HaOptionsError>` (`NotAnObject` → 422 `bad_options`);
  `pub fn device_options(&self) -> Result<Option<(Value, i64)>, StoreError>`; `client::spawn(ha, records, clock)`.
  `workoutd::ha::…` becomes `workoutd::slices::home_assistant::…`.

- [ ] **Step 1: Move** (`git mv src/ha src/slices/home_assistant`; fix `crate::ha` paths and the tests' `use`
  lines); `cargo test --locked --no-run`; commit `refactor(server): move ha into slices/home_assistant`.
- [ ] **Step 2: Pin the session re-check:** name the existing `tests/ha_login.rs` test that proves a login or logout
  of an ended web session saves and erases nothing; if none does, write
  `home_assistant::tests::logout_after_the_web_session_ended_erases_nothing`.
- [ ] **Step 3: Implement** the swaps; `ha_options` behind its two entry points; thin `api/ha.rs` and the two
  `ha-options` handlers. `src/ha/` and `src/store/ha_options.rs` leave `LEGACY`.
- [ ] **Step 4: Run** `--lib slices::home_assistant`; `--test` `ha_api`, `ha_client`, `ha_login`, `ha_session_file`,
  `sync_api`, `stream`, `slice_boundaries`, `contract_routes`; `--no-run`; clippy; fmt → PASS.
- [ ] **Step 5: Commit** `refactor(server): home_assistant owns ha_options and the session file`.

### Task 10: `AppState` holds the slices; only slices reach the store

**Files:**
- Modify: `src/slices/mod.rs` (`Slices`), `src/api/mod.rs`, `src/main.rs`, `src/lib.rs`, `src/slices/db/{mod.rs,
  credential.rs}` (`lock` and `sealed` → `pub(in crate::slices)`), `server/tests/common/mod.rs`, every test still
  naming `state.store`
- Delete: what is left of `src/store/`
- Test: `server/tests/slice_boundaries.rs` (`LEGACY` removed)

**Interfaces:**
- Produces: `pub struct Slices { pub db: Arc<Store>, pub records: Arc<Records>, pub stats: Arc<Stats>,
  pub accounts: Arc<Accounts>, pub devices: Arc<Devices>, pub pictures: Arc<Pictures>, pub ha: Arc<HaState>,
  pub streams: Arc<Streams> }`;
  `Slices::new(store: Store, clock: Arc<dyn Clock>, ha: HaConfig, setup_token_env: Option<String>) -> Result<Slices, StoreError>`
  with `pub struct HaConfig { pub data_dir: Option<PathBuf>, pub env_login: Option<HaEnvLogin>, pub public_url: Option<String> }`.
  `AppState { pub slices: Slices, pub clock: Arc<dyn Clock>, pub ha_client: HaHandle }`; `AppState::new(store, clock)`,
  `with_ha`, `start_ha` kept for the harness and `main`.

- [ ] **Step 1: Tighten** `Store::lock` and `sealed` to `pub(in crate::slices)` and delete `LEGACY` (and its legacy
  test cases); run `cargo test --locked --no-run` → FAIL: the errors list every adapter or test still locking the
  store or implementing `Credential`.
- [ ] **Step 2: Fix each** with the slice's entry point, or a seam in a test. No assertion changes.
- [ ] **Step 3: Run** `--test slice_boundaries`, `--test contract_routes`, `--test` each file the errors named,
  `--no-run`, clippy, fmt → PASS.
- [ ] **Step 4: Commit** `refactor(server): only slices reach the store`.

### Task 11: Docs and the merge check

**Files:**
- Modify: `ARCHITECTURE.md` ("Server modules"), `server/README.md` (the `src/` row), `docs/RESUME.md`, the spec's
  status line

- [ ] **Step 1: Write the docs.** ARCHITECTURE's server table: kernel (`clock`, `day`, `ids`, `config`, `protocol`),
  the adapter (`api/`), one row per slice with what it owns and its entry points (the spec's table, the backup under
  `db`), the dependency graph, the lock order, and "a new table needs an owner in `server/tests/slice_boundaries.rs`".
- [ ] **Step 2: Commit** `docs: server slices in ARCHITECTURE and the server README`.
- [ ] **Step 3: The full merge check through the shared test queue** (committed HEAD; `docs/DEVELOPMENT.md`):

```bash
Q=~/.claude/skills/caw-orchestrator/scripts/test-queue
id=$($Q enqueue --repo "$(git rev-parse --show-toplevel)" --commit HEAD --label server-slices-merge \
  --setup "server/tools/vendor.sh && (cd server/web && npm ci)" \
  --cmd "firmware/tools/test-host.sh && firmware/tools/sim.sh shots && firmware/tools/device.sh build && \
(cd server && cargo test --locked && cargo clippy --locked --all-targets -- -D warnings && cargo fmt --check) && \
(cd server/web && npm run check && npm run build && npm run e2e) && server/tools/docker-build.sh && server/tools/smoke.sh")
$Q wait "$id" --tail 60
```

Expected: every step passes; `smoke.sh` walks setup, pairing, sync, `db_id`, stats, restart and backup as before.

- [ ] **Step 4: Report** to the repo orchestrator for the merge (never merge or push from the worker).
