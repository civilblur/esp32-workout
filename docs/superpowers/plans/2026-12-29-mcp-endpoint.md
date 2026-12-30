# Read-write MCP endpoint: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `POST /mcp` on `workoutd`: MCP tools that read and write the training records through the slice owners,
reached only with a named, revocable MCP token made and removed in the web app's Settings; and the records owner
stopping invalid characters and sizes for every web and MCP write.

**Architecture:** Two new slices: `mcp_access` (owner of `mcp_tokens`) and `training` (typed views and commands, no
tables; every write through `records.edit`). The records owner gains content rules run in `edit`. A new adapter
`src/mcp/` is its own `Router` with its own state (`McpState`: `mcp_access`, `training`, `stats` only) and serves both
MCP eras statelessly (2026-07-28 per-request `_meta`; 2025-11-25 and 2025-06-18 `initialize`), hand-rolled JSON-RPC,
JSON replies. The web app gets an MCP token card in Settings.

**Tech Stack:** Rust 1.100, axum 0.8, serde_json, sha2, rusqlite; React + TypeScript (the `Sb` design system). No new
crate, no new npm package.

**Spec:** `docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md` ("Owner questions", "Content rules of
the records owner", "MCP endpoint (plan 2)" and its subsections, "Credentials", "Dependency rules").

## Global Constraints

- Starts only after plan 1 (`docs/superpowers/plans/2026-12-29-server-slices.md`) is merged to main. Uses its names:
  `Records::edit`, `RecordsView`, `Refusal`, `WriteError`, `Invalid`, `Credential` (sealed; `is_live(r, now_ms)`,
  `id_scope()`), `Reader`, `WebSession`, `Slices`, `Stats`, `stats::is_readable_exercise`, `crate::day::Day`,
  `documented_endpoints()` (tests).
- Owner questions Q1–Q6 are built with the spec's defaults; each default lives in one place named in its task.
- The existing `/api/v1` contract changes only by additions: the token rows, and the content faults `bad_text` and
  `bad_value` with their `field` key on `POST /api/v1/records`. Board pushes keep today's checks (Q6).
- No new crate (`server/tools/vendor.sh` and the offline Docker build untouched), no new npm package.
- MCP token: `sibyl_mcp_` + 64 lowercase hex; SHA-256 of the whole string stored; shown once; name 1–64 characters
  after trimming, no control characters; at most 20 live.
- An MCP token belongs to the account that made it (orchestrator ruling after the security review, 2026-12-29):
  `account_id` (cascade) and `account_stamp`; removing the account or changing its password ends its tokens; the list
  has `created_by`; the remove-account confirm says so (Task 11).
- Protocol versions: modern `2026-07-28`; legacy `2025-11-25`, `2025-06-18`. `2025-03-26` is not served.
- Checked against modelcontextprotocol.io on 2026-12-29 (Task 1): 2026-07-28 is still the newest revision. A modern
  request missing a required `_meta` key (`protocolVersion`, `clientCapabilities`) is `400` with `-32602`; the other
  codes (`-32020`, `-32021` unused here, `-32022`, `404`/`-32601`, `-32602` for an unknown tool) and the result fields
  (`resultType`, `ttlMs`, `cacheScope`, `_meta` `serverInfo`) are as the spec's "Transport" says.
- `/mcp` body limit 65536 bytes; any `Origin` header → 403.
- Every MCP write goes through `training` → `records.edit` with the caller's `McpAuth`; every create derives its id
  from `request_id` (spec "Retry-safe creates"): a stored id is a repeat only with matching content within
  `RETRY_WINDOW_MS = 900_000`, else `request_id_used`.
- Content rules allow `\n` only in an exercise's `how` and in an exercise's or routine's `note` (the board's codec
  was checked: it takes the note as text).
- The daily backup's digest leaves out `mcp_tokens.last_used_ms` (`BOOKKEEPING_COLUMNS`), and counts the rest.
- Every word on a web screen comes from `server/web/src/app/copy.ts`; new terms go into `docs/GLOSSARY.md` first; the
  Settings card is built only after its mockup passed caw-ux-review.
- Every commit compiles (`cargo test --locked --no-run`).
- Fast checks per task: in `server/`, named test files one at a time, `cargo test --locked --lib <module>`,
  `--no-run`, clippy, fmt; in `server/web/`, `npm run check`. Heavy runs (e2e, Docker, smoke, the full merge check)
  through the shared test queue.
- Never the live server (port 8787) or `server/.env`; never the chrome-devtools MCP or the owner's browser.

## Review Focus

1. A retried `log_set` (same `request_id`, after a lost reply) stores one set, not two: pinned by
   `training::tests::a_retried_log_set_stores_one_set` (Task 5).
2. A `request_id` reused next week (or with other numbers) is refused, never answered with last week's set: pinned by
   `training::tests::a_reused_request_id_with_other_numbers_is_refused` and
   `a_request_id_reused_after_the_window_is_refused` (Task 5).
3. A token removed while a write is on its way writes nothing: pinned by
   `training::tests::a_write_after_the_token_was_removed_stores_nothing` (Task 5).
4. Two `log_set` calls at once with no running session start one session: pinned by
   `training::tests::two_log_sets_at_once_start_one_session` (Task 5).
5. `src/mcp/` cannot reach `AppState` (and so accounts, devices, Home Assistant): pinned by the compiler
   (`mcp::routes(McpState) -> Router`) and `slice_boundaries` rule 8 (Task 7).
6. A web save of a record stored before the content rules (an old long name) still works when it changes another
   field: pinned by `web_records::an_unchanged_old_field_is_not_checked` (Task 4).
7. A rollback after the upgrade keeps every set: pinned by `db::tests::downgrade_from_3_keeps_every_record` (Task 2).
8. A client's OAuth discovery after a 401 gets JSON, not the web page: pinned by
   `web::well_known_paths_are_json_404` (Task 7).
9. An MCP token on any `/api/v1` route, and a device token or cookie on `/mcp`, are refused: pinned by
   `mcp_tokens::an_mcp_token_opens_no_api_route` (Task 3) and `mcp_transport::only_an_mcp_token_opens_mcp` (Task 7).

---

### Task 1: Read the MCP spec again; the words

**Files:**
- Modify: `docs/GLOSSARY.md`; the spec's "Transport" only if the MCP spec changed since 2026-12-29

- [ ] **Step 1: Read** modelcontextprotocol.io, revision 2026-07-28 (and any newer one): "Transports" → Streamable
  HTTP (headers, Server Validation, Backward Compatibility), "Versioning", `server/discover`, "Tools", the changelog.
  Check every rule of the spec's "Transport" against it (codes `-32020`, `-32022`, `404` for unknown methods,
  `resultType`, `ttlMs`, `cacheScope`, `_meta` keys, the base64 sentinel). Read the schema's list of required
  request `_meta` keys and the error code for a missing one, and write them into the spec's "Modern" rules. Write any
  difference into the spec and this plan's Global Constraints before going on, and commit that with the words.
- [ ] **Step 2: Glossary.** **MCP endpoint** (`/mcp` on the server: the tools an AI assistant uses to read and write
  the training records; the owner's word: MCP); **MCP token** (the named secret, `sibyl_mcp_…`, an assistant sends to
  the MCP endpoint; made and removed in the web app's Settings, shown once; never the web password or a device token;
  it opens nothing but the MCP endpoint); **Request id** (the id an assistant gives a call that creates something;
  sent again on a retry, so the record is made once).
- [ ] **Step 3: Commit** `docs: glossary words for the MCP endpoint, token and request id`.

### Task 2: `mcp_tokens`, `mcp_access`, the copy before a migration and the downgrade

**Files:**
- Create: `server/migrations/0003_mcp_tokens.sql`, `server/migrations/0003_mcp_tokens.down.sql`,
  `server/src/slices/mcp_access/{mod.rs, model.rs, store.rs, seams.rs}`
- Modify: `server/src/slices/db/{mod.rs, backup.rs}` (`MIGRATIONS`, `SCHEMA_VERSION = 3`, `open_for_server`,
  `downgrade`, `BOOKKEEPING_COLUMNS` gains `("mcp_tokens", "last_used_ms")`), `server/src/main.rs`
  (`--downgrade-to <n>`; `open_for_server`), `server/src/slices/mod.rs` (`Slices` gains `pub mcp_access`),
  `server/tests/boundaries/mod.rs` (`OWNERS`: `mcp_tokens` → `mcp_access`; `ALLOWED`: `mcp_access` → `accounts`, `db`),
  `server/README.md` ("Restore": the downgrade comes first)
- Test: `server/tests/{store_open.rs, backup.rs}`

**Interfaces:**
- Produces (in `crate::slices::db`):
  `pub fn open_for_server(path: &Path, backup_dir: &Path, day: &str) -> Result<Store, StoreError>` (when
  `0 < user_version < SCHEMA_VERSION`, writes `backup_dir/workout-pre-v<SCHEMA_VERSION>-<day>.db`, 0600, before the
  first migration, as `backup_once` writes (a stale `.tmp` removed, `VACUUM INTO` the `.tmp`, renamed over);
  `is_backup_name` does not match it);
  `pub fn downgrade(path: &Path, to: i64) -> Result<(), StoreError>` (only `to == 2` from version 3: one transaction
  running `include_str!("../../../migrations/0003_mcp_tokens.down.sql")` (`DROP TABLE mcp_tokens;`) and
  `PRAGMA user_version = 2`, so no table name is in a Rust string; anything else is `StoreError::Migration` with the
  versions).
  `main`: `workoutd --downgrade-to 2` runs `downgrade` on `config.db_path()`, prints one line, exits 0 (1 on error)
  without serving.
- Produces (in `crate::slices::mcp_access`): `pub struct McpAccess`; `pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> McpAccess`;
  `pub fn create(&self, who: &WebSession, name: &str) -> Result<NewToken, AccessError>`;
  `pub fn list(&self) -> Result<Vec<TokenRow>, StoreError>` (live, by id);
  `pub fn revoke(&self, who: &WebSession, id: i64) -> Result<bool, AccessError>` (false: no such id; a second revoke
  keeps the first time and is true);
  `pub fn authenticate(&self, bearer: &str) -> Result<Option<McpAuth>, StoreError>` (form check, hash lookup of a
  live token, `last_used_ms` = now);
  `pub struct McpAuth` (private `token_id`, getter `token_id() -> i64`) implements `Credential` (`is_live`: not
  revoked; `id_scope`: `mcp:<token_id>`); `seams::mcp_auth(&McpAccess, token: &str) -> McpAuth`;
  `pub struct NewToken { pub id: i64, pub name: String, pub token: String, pub created_at_ms: i64 }`;
  `#[derive(Serialize)] pub struct TokenRow { pub id: i64, pub name: String, pub created_at_ms: i64, pub last_used_ms: Option<i64> }`;
  `pub enum AccessError { BadName, TooMany, Unauthorized, Store(StoreError) }`;
  `pub const TOKEN_PREFIX: &str = "sibyl_mcp_"; pub const MAX_TOKENS: usize = 20;`
  `model::is_mcp_token(s: &str) -> bool`, `model::clean_name(s: &str) -> Option<String>`.

- [ ] **Step 1: Write tests.** In `slices/mcp_access`: `a_token_is_its_prefix_and_64_hex`; `only_the_hash_is_stored`
  (`db::seams::with_connection`: no row holds the token text); `a_removed_token_authenticates_nothing`;
  `names_are_trimmed_and_checked` (`"  Claude  "` → `"Claude"`; `""`, 65 characters, `"a\u{0007}b"` → `BadName`);
  `the_21st_live_token_is_refused`; `create_needs_a_live_session`. In `slices/db`:
  `downgrade_from_3_keeps_every_record` (a version-3 database with records, accounts, devices and a token →
  `downgrade(path, 2)` → `user_version` 2, no `mcp_tokens`, every other row equal); `downgrade_refuses_other_versions`
  (from 2, to 1, to 3 → errors, nothing changed); `a_migration_is_preceded_by_a_copy` (a version-2 file opened with
  `open_for_server` → `workout-pre-v3-<day>.db` exists, is at version 2 and holds the same records; a new empty file
  makes no copy; `prune` leaves the copy); `a_second_upgrade_on_one_day_replaces_the_copy` (upgrade, downgrade,
  upgrade on one day → the server opens, one copy, at version 2). In `tests/store_open.rs`: `a_version_2_database_opens_as_3`. In
  `tests/backup.rs`: `using_a_token_alone_makes_no_new_backup`, `a_new_token_makes_a_new_backup`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::mcp_access` and `--lib slices::db` → FAIL.
- [ ] **Step 3: Implement.** Migration: `CREATE TABLE mcp_tokens (id INTEGER PRIMARY KEY, name TEXT NOT NULL,
  token_hash TEXT NOT NULL UNIQUE, created_at_ms INTEGER NOT NULL, last_used_ms INTEGER, revoked_at_ms INTEGER);`
  The count and the insert under one lock with `who.is_live`. Token: prefix + `random_hex(32)`. README "Restore"
  starts with the way back to an older server, in this order: stop; `docker compose -f server/compose.yaml run --rm
  --no-deps workoutd --downgrade-to 2` with the current image; `server/tools/docker-build.sh` at the older commit;
  `docker compose -f server/compose.yaml up -d`. A restore is for a damaged file only (it loses what was synced since
  the copy).
- [ ] **Step 4: Run** `--lib slices::mcp_access`, `--lib slices::db`; `--test` `store_open`, `backup`,
  `slice_boundaries`; `--no-run`; clippy; fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): MCP tokens, a copy before every migration, and the downgrade to 2`.

### Task 3: The token routes

**Files:**
- Create: `server/src/api/mcp_tokens.rs`, `server/tests/mcp_tokens.rs`
- Modify: `server/src/api/mod.rs` (routes; 4 KiB body limit on POST), `protocol/README.md` (three Endpoints rows, an
  "MCP tokens" paragraph)

**Interfaces:**
- Consumes: `McpAccess` (Task 2); the `WebSession` extractor (plan 1).
- Produces: `GET /api/v1/mcp-tokens` → `{"tokens":[TokenRow]}`; `POST /api/v1/mcp-tokens` `{"name"}` → 201
  `{"id","name","token","created_at_ms"}` with `Cache-Control: no-store`; `DELETE /api/v1/mcp-tokens/{id}` → 204;
  errors 422 `bad_name`, 409 `too_many_tokens`, 404 `not_found`, 401 `unauthorized`, 413 `too_large`, 415 `not_json`.

- [ ] **Step 1: Write `server/tests/mcp_tokens.rs`:** `tokens_need_a_web_session` (no cookie, a device token, an MCP
  token → 401 on each route); `made_listed_and_removed` (POST 201 with the fields and `no-store`; GET lists it
  without `token`; DELETE 204; GET empty; DELETE again 204; DELETE 999 → 404); `bad_names_are_422`;
  `twenty_one_is_409`; `a_name_body_over_4_kib_is_413`; `a_cross_site_form_makes_no_token` (`Content-Type:
  text/plain` → 415, GET still empty); `an_mcp_token_opens_no_api_route` (`documented_endpoints()`: every route that
  answers 401 without a credential also answers 401 with `Authorization: Bearer <a live MCP token>`).
- [ ] **Step 2: Run** `cargo test --locked --test mcp_tokens` → FAIL.
- [ ] **Step 3: Implement** the thin handlers (extract → `McpAccess` → map).
- [ ] **Step 4: Run** `--test mcp_tokens`, `--test contract_routes`, `--test slice_boundaries`, `--no-run`, clippy,
  fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): make, list and remove MCP tokens from a web session`.

### Task 4: The records owner's content rules

**Files:**
- Modify: `server/src/slices/records/{model.rs, mod.rs}` (`check_content`, run in `edit`), `server/src/protocol.rs`
  (`Invalid` gains `field: Option<String>`), `server/src/api/error.rs` (`ApiError` gains `field`, sent when `Some`),
  `server/src/api/{records.rs, sync.rs}` (the mapping carries `field`), `protocol/README.md` ("Web writes": the two
  codes, `field`, their place in the fault order)
- Test: `server/tests/web_records.rs`

**Interfaces:**
- Consumes: `Records::edit` (plan 1).
- Produces: `model::check_content(kind: &str, data: &Value, stored: Option<&Value>) -> Result<(), ContentFault>`;
  `pub struct ContentFault { pub code: &'static str /* "bad_text" | "bad_value" */, pub field: String }`; `edit` turns
  it into `WriteError::Invalid(Invalid { status: 422, code, index: Some(i), field: Some(field), .. })`, checked after
  `bad_set` and before `bad_base`. The rules are the spec's "Content rules of the records owner"; a top-level key
  equal to the stored version's is not checked, a two-key rule runs when either key changed, an absent key is not
  checked; `push` never calls it (Q6, the default lives in `push`'s doc comment).

- [ ] **Step 1: Confirm the limits.** Read `server/web/src/app/pages/exercises/exerciseDraft.ts`,
  `routines/routineDraft.ts`, `server/web/src/model/routineRules.ts`, `server/web/src/model/records.ts` and the
  firmware's exercise, routine and rotation codecs (`firmware/components/exercises/`, `routines/`, the `decode_*`
  functions). Write any limit that differs from the spec into the spec (the board's codec wins where the two differ),
  before coding.
- [ ] **Step 2: Write tests** in `slices/records/model.rs`: `every_seed_record_passes` (all 23 of `seed.json`);
  `a_control_character_anywhere_is_bad_text` (`"Bench\u{0000}"` as `name`; a `\u{001b}` inside a routine item's
  unknown key; a `\t` in a trigger's `label` → `bad_text` with that top-level `field`); `newlines_only_in_how_and_note` (`\n` in an exercise's `how` and `note` and a routine's `note` passes; in a
  `name` it is `bad_text`); `a_two_key_rule_runs_when_either_key_changed` (only `primary` changed to a group in the
  stored `secondary` → `bad_value` `primary`; only `items` changed to drop the variant block while `variants` stays →
  `bad_value` `items`); `an_absent_key_is_not_checked` (an exercise without `sets` passes);
  `exercise_limits` (41-byte `name`, 6-letter `short`, 161-byte `note`, unknown group, `primary` in `secondary`, a
  repeated `secondary`, `sets` 11, `reps` 0, `rest_s` 601, `dumbbells` 0, `weight_g` 500001 → `bad_value`);
  `routine_limits` (two variant blocks, variants without a block, 51 items, an item `sets` 0, an `exercise_id` not 32
  hex → `bad_value`); `rotation_limits` (21 ids, a repeat → `bad_value`). In `server/tests/web_records.rs`:
  `a_web_write_with_a_control_character_is_422` (body `{"error":"invalid_record","detail":"bad_text","index":0,
  "field":"name"}`); `an_unchanged_old_field_is_not_checked` (seam-store an exercise with a 60-byte name; a web write
  changing only `note` with that name passes; changing the name to another 60-byte name is `bad_value`);
  `a_board_push_is_not_checked` (the same record pushed by a device is stored).
- [ ] **Step 3: Run** `cargo test --locked --lib slices::records` → FAIL.
- [ ] **Step 4: Implement** `check_content` and its call in `edit`.
- [ ] **Step 5: Run** `--lib slices::records`; `--test` `web_records`, `sync_api`, `protocol_fixtures`,
  `contract_routes`; `--no-run`; clippy; fmt; in `server/web` `npm run check` (unchanged) → PASS.
- [ ] **Step 6: Commit** `feat(server): the records owner refuses control characters and out-of-range fields`.

### Task 5: `training`: views, the running session, `log_set`, `correct_set`, `set_hidden`

**Files:**
- Create: `server/src/slices/training/{mod.rs, model.rs, views.rs, commands.rs}`
- Modify: `server/src/slices/mod.rs` (`Slices` gains `pub training: Arc<Training>`), `server/tests/boundaries/mod.rs`
  (`ALLOWED`: `training` → `records`, `stats`)

**Interfaces:**
- Consumes: `Records::{edit, all_of_kinds, get}`, `RecordsView`, `Refusal`, `WriteError`, `Credential`, `Day`,
  `stats::is_readable_exercise`, `ids::seed_id("rotation", "main")`, `ids::seed_id("settings", "main")`, `sha2`.
- Produces (in `crate::slices::training`; inputs derive `Deserialize` with `deny_unknown_fields`, outputs `Serialize`
  with the spec's "Tools" fields):
  `pub struct Training`; `pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Training`;
  views: `exercises(&self, include_hidden: bool) -> Result<Vec<ExerciseView>, StoreError>`,
  `routines(&self, include_hidden: bool) -> Result<RoutinesView, StoreError>`,
  `sessions(&self, q: &SessionQuery) -> Result<Vec<SessionView>, CommandError>`,
  `session(&self, id: &str) -> Result<SessionDetail, CommandError>`, `settings(&self) -> Result<SettingsView, StoreError>`;
  commands `(&self, who: &dyn Credential, cmd: X) -> Result<Y, CommandError>`: `log_set(LogSet) -> Logged`,
  `correct_set(CorrectSet) -> Corrected`, `set_hidden(SetHidden) -> Saved`;
  `pub struct LogSet { pub request_id: String, pub exercise_id: String, pub weight_g: i64, pub reps: i64, pub day: Option<String>, pub routine_id: Option<String>, pub variant: Option<i64> }`;
  `pub struct Logged { pub session_id: String, pub set_id: String, pub set_no: i64, pub started_session: bool, pub repeated: bool, pub change_no: i64 }`;
  `pub struct CorrectSet { pub request_id: String, pub set_id: String, pub base_change_no: i64, pub weight_g: i64, pub reps: i64 }`;
  `pub struct Corrected { pub hidden_set_id: String, pub set_id: String, pub repeated: bool, pub change_no: i64 }`;
  `pub struct SetHidden { pub kind: String, pub id: String, pub hidden: bool, pub base_change_no: i64 }`;
  `pub struct Saved { pub id: String, pub repeated: bool, pub change_no: i64 }`;
  `pub struct SessionQuery { pub from_day: Option<String>, pub to_day: Option<String>, pub limit: Option<i64> }`;
  `pub enum CommandError { Invalid { code: &'static str, detail: String }, NotFound, Write(WriteError), Store(StoreError) }`;
  `model::created_id(tool_what: &str, scope: &str, request_id: &str) -> String` (first 32 hex of
  `sha256(tool_what + "\n" + scope + "\n" + request_id)`); `model::is_request_id(s) -> bool` (1–64 of
  `[A-Za-z0-9_-]`); `model::running_session(…) -> Option<Running>` (pure; the web's `runningSession`).
  Codes: `bad_request_id`, `bad_set` (weight 0–500000, reps 0–100), `bad_day` (absent when a session starts, not
  `YYYY-MM-DD`, more than one day from the server's UTC date (Q5, the constant `DAY_SLACK = 1` in `model.rs`), or not
  the running session's day when joining), `bad_exercise`, `bad_routine`, `bad_variant`, `bad_kind`, `bad_limit`,
  `already_hidden`, `request_id_used` (the derived id is stored but the record does not match the call, or the call
  comes more than `RETRY_WINDOW_MS = 900_000` after its `changed_at_ms`; detail "this request_id already made <id> at
  <time>; send a new one").

- [ ] **Step 1: Write the pure tests in `model.rs`**, ported from `server/web/src/model/summary.test.ts`
  (`runningSession`) and `session.test.ts` (`planLogSet`): no counted set → none; newest counted set 119 min old with
  gap 120 → running, 120 → none; a hidden or uncounted newest set keeps nothing running; `set_no` counts the
  exercise's shown sets; another routine starts a new session; an absent `routine_id` joins a running session without
  a routine; `created_id` is stable and differs per scope and per tool.
- [ ] **Step 2: Write the slice tests in `mod.rs`** (credentials from a `#[cfg(test)]` test credential):
  `log_set_starts_then_joins_a_session` (first `started_session` true, second false, same `session_id`, `set_no` 1
  then 2, the joined call's `variant` ignored); `log_set_checks_its_input` (each code);
  `a_retried_log_set_stores_one_set` (the same `request_id` twice → the second `repeated: true`, same ids,
  `records.count()` up by 2 only once, session included); `a_reused_request_id_with_other_numbers_is_refused` (the
  same `request_id`, other `reps` → `request_id_used`, nothing stored); `a_request_id_reused_after_the_window_is_refused`
  (the same call 16 min later by the test clock → `request_id_used`); `correct_set_with_a_used_request_id_on_another_set_is_refused`; `two_log_sets_at_once_start_one_session` (two threads, two
  `request_id`s: one session, two sets); `correct_set_keeps_the_old_sets_keys` (an old set with `"x_extra": 1`: the new
  set has it, `corrects` the old id, same session, exercise, `set_no`, `logged_at_ms`; the old one hidden);
  `correct_set_on_a_stale_base_is_stale`; `set_hidden_shows_again`; `a_write_after_the_token_was_removed_stores_nothing`;
  `views_carry_change_no` (each returned record's `change_no` equals the store's);
  `sessions_are_newest_first_and_mark_the_running_one`.
- [ ] **Step 3: Run** `cargo test --locked --lib slices::training` → FAIL.
- [ ] **Step 4: Implement.** Views: one `all_of_kinds` call, parsed leniently as the web's `parseRecord`. Commands:
  pure input checks, then `records.edit(who, plan)`; the plan reads the derived ids first (a stored one that matches the call within
  the window → return it with `repeated: true` and no writes; one that does not → `request_id_used`), then checks references through `RecordsView`, then returns the writes
  (`logged_at_ms`, `started_at_ms` = the clock's now). `Refusal { code, detail }` carries the codes back.
- [ ] **Step 5: Run** `--lib slices::training`, `--test slice_boundaries`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 6: Commit** `feat(server): training views and set commands, retry-safe, written through records`.

### Task 6: `training`: `save_exercise`, `save_routine`, `save_rotation`

**Files:**
- Modify: `server/src/slices/training/{mod.rs, model.rs, commands.rs}`

**Interfaces:**
- Consumes: Task 5's `Training`, `CommandError`, `Saved`, `created_id`.
- Produces: `save_exercise(&self, who, ExerciseEdit) -> Result<Saved, CommandError>`,
  `save_routine(&self, who, RoutineEdit) -> Result<Saved, CommandError>`,
  `save_rotation(&self, who, RotationEdit) -> Result<Saved, CommandError>`;
  `ExerciseEdit { id: Option<String>, request_id: Option<String>, base_change_no: i64, name, short, primary,
  secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how }` (the fields optional; `short`,
  `dumbbells`, `how` take null as "clear": `Option<Option<_>>` with a small `deserialize_with` helper in `model.rs`);
  `RoutineEdit { id, request_id, base_change_no, name, short, r#type /* serde "type" */, note, items, variants }`;
  `RotationEdit { routine_ids: Vec<String>, base_change_no: i64 }`. Exactly one of `id` and `request_id`
  (`bad_request_id` otherwise). Codes: `missing_field` (a new exercise without `name`, `primary` or `equipment`),
  `bad_exercise` (an item naming no stored exercise), `bad_routine` (a rotation id naming no stored routine). Field
  limits are not checked here: the records owner's content rules (Task 4) refuse them, and the MCP tool error carries
  their `field`.
- [ ] **Step 1: Write tests:** `save_exercise_makes_a_new_one_with_defaults`; `a_retried_new_exercise_is_made_once`;
  `a_reused_request_id_for_another_exercise_is_refused` (other `name` → `request_id_used`);
  `save_exercise_patches_and_keeps_unknown_keys`; `save_exercise_bad_text_comes_from_the_records_owner`
  (`"Bench\u{0000}"` → `Write(Invalid { code: "bad_text", field: Some("name") .. })`);
  `save_routine_checks_items` (unknown exercise → `bad_exercise`; empty variants dropped);
  `save_routine_keeps_an_items_unknown_keys`; `save_rotation_names_stored_routines_once`; `a_stale_save_is_stale`;
  `edits_of_seed_records_keep_their_ids`.
- [ ] **Step 2: Run** `cargo test --locked --lib slices::training` → FAIL.
- [ ] **Step 3: Implement** as Task 5: pure checks, then `records.edit` with a plan that merges into the stored
  `data` and checks referenced ids there.
- [ ] **Step 4: Run** `--lib slices::training`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): training saves exercises, routines and the rotation`.

### Task 7: The `/mcp` transport, both eras; `/.well-known` is JSON

**Files:**
- Create: `server/src/mcp/{mod.rs, rpc.rs, era.rs}`, `server/tests/mcp_transport.rs`
- Modify: `server/src/lib.rs` (`pub mod mcp`), `server/src/api/mod.rs` (builds `McpState`, mounts
  `.route_service("/mcp", mcp::routes(state))` before the `server_time` layer), `server/src/api/web.rs` (`/.well-known/` GET → JSON 404), `protocol/README.md` (the "MCP
  endpoint" section, not Endpoints rows; R32's exception), `server/tests/web.rs`, `server/tests/boundaries/mod.rs`
  (adapter `mcp` = `src/mcp/`; `ALLOWED`: `mcp` → `mcp_access`, `training`, `stats`)

**Interfaces:**
- Consumes: `McpAccess::authenticate`, `McpAuth` (Task 2).
- Produces: `pub struct McpState { pub access: Arc<McpAccess>, pub training: Arc<Training>, pub stats: Arc<Stats> }`;
  `pub fn routes(state: McpState) -> Router` (POST handler; GET and DELETE 405 and a method-not-allowed fallback in
  the API's error shape; `DefaultBodyLimit::max(65536)`; `.with_state(state)`); in `rpc.rs`: `pub const MODERN: &str = "2026-07-28"; pub const LEGACY: [&str; 2] =
  ["2025-11-25", "2025-06-18"];` `pub fn parse(body: &[u8]) -> Result<Message, RpcFault>`,
  `pub enum Message { Request { id: Value, method: String, params: Map<String, Value> }, Notification { method: String } }`,
  `pub fn decode_header_value(v: &str) -> Option<String>` (plain ASCII, or the `=?base64?…?=` sentinel, standard
  alphabet, hand-written); in `era.rs`: `pub enum Era { Modern, Legacy(&'static str) }` and the per-era header and
  version rules of the spec. Task 8 fills `tools/list` and `tools/call` (until then `{"tools":[]}` and `-32602`).
- [ ] **Step 1: Write `server/tests/mcp_transport.rs`**, a modern set and a legacy set:
  modern — `discover_answers_with_versions_and_cache_fields` (`resultType` `complete`, `supportedVersions` the three,
  `ttlMs` 3600000, `cacheScope` `private`, `_meta["io.modelcontextprotocol/serverInfo"].name` `sibyl-workoutd`);
  `a_missing_or_different_header_is_32020` (no `Mcp-Method`; `Mcp-Name: other` on `tools/call`; a protocol header
  unlike `_meta`'s → 400, `-32020`); `a_base64_name_header_is_decoded`; `an_unknown_version_is_32022`
  (`data.supported`, `data.requested`); `an_unknown_method_is_404` (`ping`, `initialize` with modern `_meta`,
  `resources/list` → 404, `-32601`); `a_missing_required_meta_key_is_400` (no `clientCapabilities` → 400, `-32602`); legacy — `initialize_answers_a_known_version` (`2025-06-18` echoed; `1999-01-01`
  → `2025-11-25`; `capabilities.tools.listChanged` false; no `Mcp-Session-Id`); `a_legacy_call_without_the_header_is_400`
  (`-32022`); `a_2025_03_26_header_is_400`; `initialized_notification_is_202` (also without `MCP-Protocol-Version`); `ping_is_an_empty_result`;
  `an_unknown_legacy_method_is_200_32601`; both —
  `only_an_mcp_token_opens_mcp` (none, a device token, a web cookie, a removed MCP token → 401 with
  `WWW-Authenticate: Bearer`; `bearer sibyl_mcp_…` lower case passes); `another_origin_is_refused` (any `Origin`, the
  server's own included → 403; none passes); `a_batch_a_null_id_no_jsonrpc_or_array_params_is_32600`;
  `not_json_is_32700_with_a_null_id`; `get_and_delete_are_405`; `mcp_replies_carry_the_server_time`; `a_text_body_is_415_and_over_64_kib_413`. In
  `server/tests/web.rs`: `well_known_paths_are_json_404` (`/.well-known/oauth-protected-resource`,
  `/.well-known/oauth-protected-resource/mcp`, `/.well-known/oauth-authorization-server` → 404 JSON `not_found`).
- [ ] **Step 2: Run** `cargo test --locked --test mcp_transport` → FAIL.
- [ ] **Step 3: Implement** `routes`, the handler (checks in the spec's order), `rpc.rs`, `era.rs`; the
  `instructions` text from the spec; one log line per call (`mcp: <method or tool> by token <id>: ok|<code>`).
- [ ] **Step 4: Run** `--test mcp_transport`, `--test web`, `--test slice_boundaries`, `--test contract_routes`,
  `--no-run`, clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): the /mcp endpoint, stateless, 2026-07-28 and initialize-based clients`.

### Task 8: The tools

**Files:**
- Create: `server/src/mcp/tools.rs`, `server/tests/mcp_tools.rs`
- Modify: `server/src/mcp/mod.rs`

**Interfaces:**
- Consumes: Tasks 5–6 (`Training`), `Stats`, Task 7.
- Produces: `pub fn list() -> Value` (the 12 tools of the spec's "Tools" table, in its order: `name`, `title`,
  `description`, `inputSchema` (`serde_json::json!` constants, `additionalProperties: false`, the spec's ranges and
  required fields), `annotations` (`readOnlyHint` true for the six reads; the writes `readOnlyHint` false,
  `destructiveHint` false, `idempotentHint` true)); `pub fn call(state: &McpState, who: &McpAuth, name: &str, args: Value) ->
  Result<Value, ToolFault>` (`ToolFault::UnknownTool` → `-32602`; `ToolFault::Refused { code, detail, field }` → a
  result with `isError: true`); a success → `{"content":[{"type":"text","text":<json>}],"structuredContent":<json>,
  "isError":false}` (+ `resultType` and `_meta` on the modern era, added by the transport).
  `WriteError` → codes: `Invalid` → its code (+ `field`), `Stale` → `stale` ("the record changed since it was read:
  read it again"), `LoggedRecord` → `logged_record`, `KindMismatch` → `kind_mismatch`, `Unauthorized` →
  `unauthorized`, `Store` → `internal`. `get_stats` maps `view` to the four `Stats` calls with the route's
  `bad_range`, `bad_today`, `not_found`.
- [ ] **Step 1: Write `server/tests/mcp_tools.rs`** (run each over both eras where the result shape differs):
  `tools_list_names_the_twelve_tools_in_order` (names exactly the spec's, that order; each schema
  `additionalProperties: false`; the annotations); `each_read_tool_answers` (`list_exercises` has the 15 seeded
  exercises with `change_no`; `list_routines` has Routine A and B and the rotation; `get_stats` `training_days`
  equals `GET /api/v1/stats/training-days`); `log_set_through_mcp_reaches_a_device_pull` (the device's
  `/api/v1/changes` holds the session and the set, writer the server's); `a_retried_log_set_over_mcp_is_one_set`;
  `stale_is_a_tool_error`; `bad_text_names_its_field` (`save_exercise` name with `\u{0000}` → `isError`,
  `structuredContent.field` `name`); `unknown_argument_fields_are_a_tool_error` (`"colour":"red"` → `isError`,
  nothing stored); `an_unknown_tool_is_32602`; `no_tool_touches_accounts_devices_home_assistant_or_tokens` (names and
  schemas against `account`, `password`, `device`, `pair`, `token`, `login`, `ha_`, `media`, `trigger`).
- [ ] **Step 2: Run** `cargo test --locked --test mcp_tools` → FAIL.
- [ ] **Step 3: Implement** `list` and `call` (deserialize `args` into the slice's input struct; a serde error is
  `Refused { code: "bad_arguments", detail: <serde's message>, field: None }`).
- [ ] **Step 4: Run** `--test mcp_tools`, `--test mcp_transport`, `--test slice_boundaries`, `--no-run`, clippy, fmt
  → PASS.
- [ ] **Step 5: Commit** `feat(server): MCP tools over training and stats`.

### Task 9: Server docs and the smoke walk

**Files:**
- Modify: `protocol/README.md` ("MCP endpoint": both eras, auth, the tool table, the error mapping, the request id),
  `server/README.md` ("Connecting an assistant": make a token in Settings, then
  `claude mcp add --transport http workout http://<server>:8787/mcp --header "Authorization: Bearer <token>"`;
  Tailscale away from home; REMOVE in Settings cuts it off; plain HTTP), `server/tools/smoke.sh` (with the smoke's
  cookie: make a token, a modern `server/discover` and `tools/list`, a legacy `initialize`, remove it, the next call
  401)
- Create: `docs/features/mcp.md`

- [ ] **Step 1: Write the docs and the smoke steps.**
- [ ] **Step 2: Check** `bash -n server/tools/smoke.sh` (the smoke runs in Task 14).
- [ ] **Step 3: Commit** `docs: the MCP endpoint and how to connect an assistant`.

### Task 10: The Settings card's mockup and review

**Files:**
- Modify: `docs/mockups/project/WebSettings.dc.html`, `docs/mockups/project/WebSettingsPhone.dc.html`

- [ ] **Step 1: Draw the card** beside DEVICES: the list (name, made, last used or never, REMOVE), the empty state,
  NEW TOKEN's layer (a name, then the token once with COPY and the line that it is shown only now, DONE), the remove
  confirm, a failed list, a refused name, twenty tokens. Words proposed in the copy table's style.
- [ ] **Step 2: Run the caw-ux-review skill** on the mockup; apply its findings; record the verdict in the mockup's
  notes.
- [ ] **Step 3: Commit** `docs(mockups): Settings card for MCP tokens`.

### Task 11: The Settings card

**Files:**
- Create: `server/web/src/app/pages/settings/McpTokensSection.tsx`, `McpTokenLayer.tsx`, `McpTokensSection.test.tsx`
- Modify: `server/web/src/api/{client.ts, types.ts}`, `server/web/src/app/copy.ts`,
  `server/web/src/app/pages/settings/SettingsPage.tsx`, `server/web/CHANGELOG.md`

**Interfaces:**
- Consumes: Task 3's routes; Task 10's mockup.
- Produces: `api.mcpTokens(): Promise<McpTokenRow[]>`, `api.createMcpToken(name: string): Promise<NewMcpToken>`,
  `api.removeMcpToken(id: number): Promise<void>`; `McpTokenRow { id: number; name: string; createdAtMs: number;
  lastUsedAtMs: number | null }`, mapped as the client maps other rows; the card built like `DevicesSection.tsx`
  (`useServerList`, `Row`, `SbConfirm`, `failureText`).
- [ ] **Step 1: Write `McpTokensSection.test.tsx`:** lists tokens; NEW TOKEN with a name shows the token once and COPY
  puts it on the clipboard; closing the layer shows the list without the token; REMOVE asks, then removes; `bad_name`
  and `too_many_tokens` show their words; a failed list shows `ListFailed`.
- [ ] **Step 2: Run** `npm run check` in `server/web` → FAIL.
- [ ] **Step 3: Implement** with the mockup's words in `copy.ts`.
- [ ] **Step 4: Run** `npm run check` → PASS.
- [ ] **Step 5: Commit** `feat(web): MCP tokens in Settings`.

### Task 12: The end-to-end walk

**Files:**
- Create: `server/web/e2e/mcp.spec.ts`
- Modify: `server/web/e2e/servers.ts` only if the spec needs its own server (port `18794`, temp data folder)

- [ ] **Step 1: Write the walk:** log in, Settings, NEW TOKEN "e2e", read the shown token; then, with Playwright's
  `request` API (it sends no `Origin`), a modern `tools/call` `list_exercises` (15 exercises) and a legacy
  `initialize`; REMOVE it in the page; the next call is 401. Screenshots at 390 and 1280 px into
  `test-results/screens/<size>/`.
- [ ] **Step 2: Run** only this spec through the test queue (`npm run e2e -- mcp.spec.ts`, label `mcp-e2e`; the
  arguments pass through to `playwright test`) → PASS.
- [ ] **Step 3: Commit** `test(web): e2e walk of an MCP token`.

### Task 13: A real assistant against a test server

**Files:**
- Modify: `docs/features/mcp.md` ("Checked with": the client, its version, the era it used, the date)

- [ ] **Step 1: Run a test server** from this branch's build on a spare port with a temporary data folder, never
  8787 or the compose volume: `WORKOUT_DATA_DIR=$(mktemp -d) WORKOUT_LISTEN=127.0.0.1:18795 cargo run --locked
  --release` (in `server/`; the release build through the test queue if the load is high). Make the first account
  with its setup token, then a token (curl with the cookie on `POST /api/v1/mcp-tokens`).
- [ ] **Step 2: A one-off Claude Code run that writes no configuration.** Write the token into a temp file in the
  session's scratch folder: `{"mcpServers":{"workout-test":{"type":"http","url":"http://127.0.0.1:18795/mcp",
  "headers":{"Authorization":"Bearer <token>"}}}}`. Run `claude -p --strict-mcp-config --mcp-config <that file>
  --allowedTools "mcp__workout-test__list_exercises,mcp__workout-test__log_set" "List my exercises, then log one set
  of Bench press, 20 kg x 8, request id check-1, today <YYYY-MM-DD>."` and keep its output. Expected: the 15
  exercises, and one set stored (seen with `GET /api/v1/changes` as the account). Never `claude mcp add`: it would
  write the owner's `~/.claude.json`.
- [ ] **Step 3: Remove the token** (`DELETE /api/v1/mcp-tokens/{id}`); the same run again shows unauthorized, not an
  OAuth or HTML error.
- [ ] **Step 4: Clean up:** stop the server; delete its temp folder and the config file. Record the client version
  (`claude --version`), the era the server logged, and the date in `docs/features/mcp.md`; commit `docs: MCP checked
  with Claude Code`.

### Task 14: Docs and the merge check

**Files:**
- Modify: `ARCHITECTURE.md` (server: `mcp_access`, `training`, the `mcp/` adapter with its own state and edges, the
  content rules; web: the card), `docs/RESUME.md`, the spec's status line, `docs/features/web-app.md` (the card)

- [ ] **Step 1: Write the docs; commit** `docs: MCP in ARCHITECTURE and the resume point`.
- [ ] **Step 2: The full merge check** through the shared test queue, plan 1's Task 11 command with label
  `mcp-endpoint-merge`. Expected: all pass, `smoke.sh` includes the MCP steps.
- [ ] **Step 3: Deploy note for the orchestrator:** the database goes to version 3; on the first start the server
  writes `backup/workout-pre-v3-<day>.db`. To go back, in this order: stop; `docker compose -f server/compose.yaml run
  --rm --no-deps workoutd --downgrade-to 2` with the current image; `server/tools/docker-build.sh` at the older
  commit; `docker compose -f server/compose.yaml up -d` (no set lost). Report for the merge; never merge or push from the
  worker.
