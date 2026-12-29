# Read-write MCP endpoint: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `POST /mcp` on `workoutd`: MCP tools that read and write the training records through the slice owners,
reached only with a named, revocable MCP token made and removed in the web app's Settings.

**Architecture:** Two new slices: `mcp_access` (owner of `mcp_tokens`) and `training` (typed views and commands, no
tables; every write through `records.edit`). A new adapter `src/mcp/` speaks stateless MCP Streamable HTTP
(hand-rolled JSON-RPC 2.0, JSON replies only) and holds only `mcp_access`, `training`, `stats` and the Home Assistant
status. The web app gets an MCP token card in Settings.

**Tech Stack:** Rust 1.100, axum 0.8, serde_json, rusqlite; React + TypeScript (the `Sb` design system). No new crate,
no new npm package.

**Spec:** `docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md` ("MCP endpoint (plan 2)" and its
subsections; "Dependency rules"; "Locking and transactions" for `records.edit`).

## Global Constraints

- Starts only after plan 1 (`docs/superpowers/plans/2026-12-29-server-slices.md`) is merged to main. Uses its names:
  `Records::edit`, `RecordsView`, `Refusal`, `WriteError`, `Credential`, `Reader`, `WebSession`, `Slices`, `Stats`,
  `Day`, `HaHandle::status`.
- The existing `/api/v1` contract does not change; new rows are only added (`/api/v1/mcp-tokens`).
- No new crate (`server/tools/vendor.sh` and the offline Docker build untouched), no new npm package.
- MCP token: `sibyl_mcp_` + 64 lowercase hex; stored as SHA-256 of the whole string; shown once. Name 1–64
  characters, no control characters, trimmed; at most 20 live tokens.
- Protocol versions known: `2025-11-25`, `2025-06-18`, `2025-03-26` (Task 1 may add a newer one); no
  `MCP-Protocol-Version` header means `2025-03-26`.
- Every MCP write goes through `training` → `records.edit` with the caller's `McpAuth` as the `Credential`.
- Every word on a web screen comes from `server/web/src/app/copy.ts`; new terms go into `docs/GLOSSARY.md` first; the
  Settings card is built only after its mockup passed caw-ux-review (CLAUDE.md, `server/web/docs/README.md`).
- The daily backup's change digest leaves out `mcp_tokens.last_used_ms` (a bookkeeping column, like a device's
  `last_seen_ms`), and counts every other `mcp_tokens` column.
- Fast checks per task: in `server/`, the named test files one at a time, `cargo test --locked --lib <module>`,
  `cargo test --locked --no-run`, clippy, fmt; in `server/web/`, `npm run check`. The full merge check runs once, in
  Task 12, through the shared test queue.
- Never the live server (port 8787) or `server/.env`; never the chrome-devtools MCP or the owner's browser.

## Review Focus

1. A token removed while a write is on its way writes nothing: pinned by
   `training::tests::a_write_after_the_token_was_removed_stores_nothing` (Task 4).
2. Two `log_set` calls at once with no running session start one session, not two: pinned by
   `training::tests::two_log_sets_at_once_start_one_session` (Task 4).
3. An MCP token on any `/api/v1` route is refused (and a device token or a web cookie on `/mcp`): pinned by
   `mcp_tokens::an_mcp_token_opens_no_api_route` (Task 3) and `mcp_transport::only_an_mcp_token_opens_mcp` (Task 6).
4. Text with control characters, over-long names or unknown fields from an assistant never reach a record: pinned by
   `training::tests::save_exercise_refuses_control_characters_and_long_names` and
   `mcp_tools::unknown_argument_fields_are_a_tool_error` (Tasks 5, 7).
5. A page from another site calling `/mcp` through the owner's browser: pinned by
   `mcp_transport::another_origin_is_refused` (Task 6).

---

### Task 1: The current MCP spec, and the words

**Files:**
- Modify: `docs/GLOSSARY.md`, the spec's "Transport" (only if the MCP spec has moved on)

- [ ] **Step 1: Read the current MCP specification** (modelcontextprotocol.io, "Specification", the newest revision:
  "Transports" → Streamable HTTP, "Lifecycle", "Server features" → Tools). Check against the spec's "Transport":
  the version list, that a stateless server may answer every POST with `application/json`, that 202 answers a
  notification, that input validation errors are tool results with `isError`, that an unknown tool is `-32602`.
  Write any difference into the spec's "Transport" and this plan's Global Constraints before going on.
- [ ] **Step 2: Glossary.** **MCP endpoint** (`/mcp` on the server: the tools an AI assistant uses to read and write
  the training records; the owner's word: MCP); **MCP token** (the named secret, `sibyl_mcp_…`, an assistant sends to
  the MCP endpoint; made and removed in the web app's Settings, shown once, never the web password or a device
  token; it opens nothing but the MCP endpoint).
- [ ] **Step 3: Commit** `docs: glossary words for the MCP endpoint and token`.

### Task 2: `mcp_tokens` and the `mcp_access` slice

**Files:**
- Create: `server/migrations/0003_mcp_tokens.sql`, `server/src/slices/mcp_access/{mod.rs, model.rs, store.rs}`
- Modify: `server/src/slices/db/mod.rs` (`MIGRATIONS`, `SCHEMA_VERSION = 3`), `server/src/slices/db/backup.rs`
  (digest leaves out `mcp_tokens.last_used_ms`), `server/src/slices/mod.rs` (`Slices` gains
  `pub mcp_access: Arc<McpAccess>`), `server/tests/boundaries/mod.rs` (`OWNERS`: `mcp_tokens` → `mcp_access`;
  `ALLOWED`: `mcp_access` → `accounts`, `db`)
- Test: `server/tests/store_open.rs`, `server/tests/backup.rs`

**Interfaces:**
- Produces (in `crate::slices::mcp_access`):
  `pub struct McpAccess`; `pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> McpAccess`;
  `pub fn create(&self, who: &WebSession, name: &str) -> Result<NewToken, AccessError>`;
  `pub fn list(&self) -> Result<Vec<TokenRow>, StoreError>` (live only, by id);
  `pub fn revoke(&self, who: &WebSession, id: i64) -> Result<bool, AccessError>` (false: no such id; a second revoke
  keeps the first time and is true);
  `pub fn authenticate(&self, bearer: &str) -> Result<Option<McpAuth>, StoreError>` (form check, hash lookup of a
  live token, `last_used_ms` = now);
  `pub struct McpAuth { pub token_id: i64 }` implements `Credential` (live: not revoked);
  `pub struct NewToken { pub id: i64, pub name: String, pub token: String, pub created_at_ms: i64 }`;
  `#[derive(Serialize)] pub struct TokenRow { pub id: i64, pub name: String, pub created_at_ms: i64, pub last_used_ms: Option<i64> }`;
  `pub enum AccessError { BadName, TooMany, Unauthorized, Store(StoreError) }`;
  `pub const TOKEN_PREFIX: &str = "sibyl_mcp_"; pub const MAX_TOKENS: usize = 20;`
  `model::is_mcp_token(s: &str) -> bool`, `model::clean_name(s: &str) -> Option<String>`.

- [ ] **Step 1: Write tests.** In `slices/mcp_access`: `a_token_is_its_prefix_and_64_hex` (`create` → `token` starts
  `sibyl_mcp_`, 74 bytes, the rest lowercase hex; `authenticate(&token)` is `Some`); `only_the_hash_is_stored`
  (`db::seams::with_connection`: no row holds the token text); `a_removed_token_authenticates_nothing`;
  `names_are_trimmed_and_checked` (`"  Claude  "` → `"Claude"`; `""`, 65 characters, `"a\u{0007}b"` → `BadName`);
  `the_21st_live_token_is_refused` (`TooMany`; after one revoke a new one is made);
  `create_needs_a_live_session` (`Unauthorized`, nothing stored). In `tests/store_open.rs`:
  `a_version_2_database_opens_as_3` (made at 2, opened, `PRAGMA user_version` 3, the old rows there). In
  `tests/backup.rs`: `using_a_token_alone_makes_no_new_backup` and `a_new_token_makes_a_new_backup` (with the digest
  test helpers `backup-changed` added).
- [ ] **Step 2: Run** `cargo test --locked --lib slices::mcp_access` → FAIL.
- [ ] **Step 3: Implement.** Migration: `CREATE TABLE mcp_tokens (id INTEGER PRIMARY KEY, name TEXT NOT NULL,
  token_hash TEXT NOT NULL UNIQUE, created_at_ms INTEGER NOT NULL, last_used_ms INTEGER, revoked_at_ms INTEGER);`
  The count check and the insert under one lock with `who.is_live`. Token: `random_hex(32)` after the prefix.
- [ ] **Step 4: Run** `--lib slices::mcp_access`; `--test` `store_open`, `backup`, `slice_boundaries`; `--no-run`;
  clippy; fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): MCP tokens, owned by mcp_access`.

### Task 3: The token routes

**Files:**
- Create: `server/src/api/mcp_tokens.rs`, `server/tests/mcp_tokens.rs`
- Modify: `server/src/api/mod.rs` (routes; body limit 4 KiB on POST), `protocol/README.md` (three Endpoints rows
  and an "MCP tokens" paragraph, as the spec's table)

**Interfaces:**
- Consumes: `McpAccess` (Task 2); `WebSession` extractor (plan 1).
- Produces: `GET /api/v1/mcp-tokens` → `{"tokens":[TokenRow]}`; `POST /api/v1/mcp-tokens` `{"name"}` → 201
  `{"id","name","token","created_at_ms"}`; `DELETE /api/v1/mcp-tokens/{id}` → 204; errors 422 `bad_name`, 409
  `too_many_tokens`, 404 `not_found`, 401 `unauthorized`.

- [ ] **Step 1: Write `server/tests/mcp_tokens.rs`:** `tokens_need_a_web_session` (no cookie, a device token, or an
  MCP token on each of the three → 401); `made_listed_and_removed` (POST 201 with the fields; GET lists it without
  `token`; DELETE 204; GET empty; DELETE again 204; DELETE 999 → 404 `not_found`); `bad_names_are_422`;
  `twenty_one_is_409`; `name_body_over_4_kib_is_413` (`too_large`);
  `an_mcp_token_opens_no_api_route` (reuse `contract_routes`' row parser through `tests/common`: every route that
  answers 401 without a credential also answers 401 with `Authorization: Bearer <a live MCP token>`).
- [ ] **Step 2: Run** `cargo test --locked --test mcp_tokens` → FAIL.
- [ ] **Step 3: Implement** the thin handlers (extract → `McpAccess` → map). Move the row parser of
  `tests/contract_routes.rs` into `tests/common/mod.rs` as `documented_endpoints() -> Vec<(Method, String)>`.
- [ ] **Step 4: Run** `--test mcp_tokens`, `--test contract_routes`, `--test slice_boundaries`, `--no-run`, clippy,
  fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): make, list and remove MCP tokens from a web session`.

### Task 4: `training`: views, the running session, `log_set`, `correct_set`, `set_hidden`

**Files:**
- Create: `server/src/slices/training/{mod.rs, model.rs, views.rs, commands.rs}`
- Modify: `server/src/slices/mod.rs` (`Slices` gains `pub training: Arc<Training>`), `server/src/slices/stats/`
  (`pub fn is_readable_exercise(data: &Value) -> bool` made public from `history.rs`), `server/tests/boundaries/mod.rs`
  (`ALLOWED`: `training` → `records`, `stats`)

**Interfaces:**
- Consumes: `Records::{edit, all_of_kinds, get}`, `RecordsView`, `Refusal`, `WriteError`, `Credential`, `Day`,
  `is_readable_exercise`, `ids::random_hex`, `ids::seed_id("rotation", "main")`, `ids::seed_id("settings", "main")`.
- Produces (in `crate::slices::training`; inputs derive `Deserialize` with `deny_unknown_fields`, outputs `Serialize`
  with the spec's "Tools" fields):
  `pub struct Training`; `pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Training`;
  views: `exercises(&self, include_hidden: bool) -> Result<Vec<ExerciseView>, StoreError>`,
  `routines(&self, include_hidden: bool) -> Result<RoutinesView, StoreError>`,
  `sessions(&self, q: &SessionQuery) -> Result<Vec<SessionView>, CommandError>`,
  `session(&self, id: &str) -> Result<SessionDetail, CommandError>`, `settings(&self) -> Result<SettingsView, StoreError>`;
  commands, each `(&self, who: &dyn Credential, cmd: X) -> Result<Y, CommandError>`:
  `log_set(LogSet) -> Logged`, `correct_set(CorrectSet) -> Corrected`, `set_hidden(SetHidden) -> Saved`;
  `pub struct LogSet { pub exercise_id: String, pub weight_g: i64, pub reps: i64, pub day: String, pub routine_id: Option<String>, pub variant: Option<i64> }`;
  `pub struct Logged { pub session_id: String, pub set_id: String, pub set_no: i64, pub started_session: bool, pub change_no: i64 }`;
  `pub struct CorrectSet { pub set_id: String, pub base_change_no: i64, pub weight_g: i64, pub reps: i64 }`;
  `pub struct Corrected { pub hidden_set_id: String, pub set_id: String, pub change_no: i64 }`;
  `pub struct SetHidden { pub kind: String, pub id: String, pub hidden: bool, pub base_change_no: i64 }`;
  `pub struct Saved { pub id: String, pub change_no: i64 }`;
  `pub struct SessionQuery { pub from_day: Option<String>, pub to_day: Option<String>, pub limit: Option<i64> }`;
  `pub enum CommandError { Invalid { code: &'static str, detail: String }, NotFound, Write(WriteError), Store(StoreError) }`;
  `model::running_session(sets, sessions, exercises, now_ms, gap_min) -> Option<Running>` (pure).
  Codes: `bad_set` (weight 0–500000, reps 0–100), `bad_day` (not `YYYY-MM-DD`, or more than one day from the server's
  UTC date), `bad_exercise` (not a stored, shown, readable exercise), `bad_routine`, `bad_variant`, `bad_kind`
  (`set_hidden` outside `exercise`, `routine`, `session`, `set`, or the stored record of another kind), `bad_limit`
  (1–100), `already_hidden` (`correct_set` of a hidden set).

- [ ] **Step 1: Write the pure tests in `model.rs`**, ported from `server/web/src/model/summary.test.ts`
  (`runningSession`) and `session.test.ts` (`planLogSet`): no counted set → none; newest counted set 119 min old with
  gap 120 → running, 120 min → none; a hidden or uncounted newest set keeps nothing running; `set_no` counts the
  exercise's shown sets in the session; a set of another routine starts a new session.
- [ ] **Step 2: Write the slice tests in `mod.rs`:** `log_set_starts_then_joins_a_session` (first call
  `started_session` true, second false, same `session_id`, `set_no` 1 then 2); `log_set_checks_its_input`
  (each code above); `two_log_sets_at_once_start_one_session` (two threads, one `Training`, no session: one session
  record afterwards, two sets in it); `correct_set_hides_and_writes_a_correction` (old set hidden, new set's `corrects`
  is the old id, same session, exercise, `set_no`, `logged_at_ms`); `correct_set_on_a_stale_base_is_stale`
  (`Write(Stale { .. })`); `set_hidden_shows_again` (hide then show a session: `data` unchanged);
  `a_write_after_the_token_was_removed_stores_nothing` (a `Credential` answering false → `Write(Unauthorized)`,
  `records.count()` unchanged); `sessions_are_newest_first_and_mark_the_running_one`.
- [ ] **Step 3: Run** `cargo test --locked --lib slices::training` → FAIL.
- [ ] **Step 4: Implement.** Views read with one `all_of_kinds` call and parse leniently, as the web's
  `parseRecord` (`server/web/src/model/records.ts`): a field that isn't its type is its default. Commands run their
  plan inside `records.edit`: the plan reads through `RecordsView`, computes the writes (new ids `random_hex(16)`,
  `logged_at_ms`/`started_at_ms` = the clock's now), and returns them; `Refusal { code, detail }` carries the codes.
- [ ] **Step 5: Run** `--lib slices::training`, `--test slice_boundaries`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 6: Commit** `feat(server): training views and set commands, written through records`.

### Task 5: `training`: `save_exercise`, `save_routine`, `save_rotation`

**Files:**
- Modify: `server/src/slices/training/{mod.rs, model.rs, commands.rs}`

**Interfaces:**
- Consumes: Task 4's `Training`, `CommandError`, `Saved`.
- Produces: `save_exercise(&self, who, ExerciseEdit) -> Result<Saved, CommandError>`,
  `save_routine(&self, who, RoutineEdit) -> Result<Saved, CommandError>`,
  `save_rotation(&self, who, RotationEdit) -> Result<Saved, CommandError>`;
  `ExerciseEdit { id: Option<String>, base_change_no: i64, name, short, primary, secondary, equipment, dumbbells,
  weight_g, sets, reps, rest_s, note, how }` (all but `base_change_no` optional; `short`, `dumbbells`, `how` take null as
  "clear": `Option<Option<_>>` with a small `deserialize_with` helper in `model.rs`, no new crate); `RoutineEdit { id, base_change_no, name, short, r#type /* serde "type" */, note, items, variants }`;
  `RotationEdit { routine_ids: Vec<String>, base_change_no: i64 }`.
  Codes: `bad_field` (detail names the field and its limit), `bad_exercise` (an item naming no stored exercise),
  `bad_routine` (a rotation id naming no stored routine, or a repeat), `missing_field` (a new exercise without
  `name`, `primary` or `equipment`).
- [ ] **Step 1: Confirm the limits.** Read `server/web/src/app/pages/exercises/exerciseDraft.ts`,
  `routines/routineDraft.ts`, `server/web/src/model/routineRules.ts` and the firmware's exercise and routine codecs
  (`firmware/components/exercises/`, `firmware/components/routines/`, the `decode_*` functions); write the limits
  that differ from the spec's "Tools" rules into this task before coding (the board's codec wins).
- [ ] **Step 2: Write tests:** `save_exercise_makes_a_new_one_with_defaults` (spec defaults; seed-like keys null);
  `save_exercise_patches_and_keeps_unknown_keys` (a stored exercise with `"x_extra": 1`: a name change keeps it and
  every other field); `save_exercise_refuses_control_characters_and_long_names` (`"Bench\u{0000}"`, 41 bytes,
  `note` 161 bytes, `how` 601 bytes → `bad_field`; `how` with `\n` passes); `save_exercise_checks_groups_and_numbers`
  (unknown group, `primary` in `secondary`, `sets` 11, `rest_s` 601, `dumbbells` 0 → `bad_field`);
  `save_routine_checks_items` (unknown exercise → `bad_exercise`; two variant blocks, variants without a block, an
  item with `sets` 0 → `bad_field`; empty variants dropped); `save_routine_keeps_an_items_unknown_keys`;
  `save_rotation_names_stored_routines_once`; `a_stale_save_is_stale`; `edits_of_seed_records_keep_their_ids`.
- [ ] **Step 3: Run** `cargo test --locked --lib slices::training` → FAIL.
- [ ] **Step 4: Implement** the three commands as Task 4's: validate the typed input (pure, `model.rs`), then
  `records.edit` with a plan that merges into the stored `data` (`RecordsView::get`) and checks referenced ids there.
- [ ] **Step 5: Run** `--lib slices::training`, `--no-run`, clippy, fmt → PASS.
- [ ] **Step 6: Commit** `feat(server): training saves exercises, routines and the rotation`.

### Task 6: The `/mcp` transport

**Files:**
- Create: `server/src/mcp/{mod.rs, rpc.rs}`, `server/tests/mcp_transport.rs`
- Modify: `server/src/lib.rs` (`pub mod mcp`), `server/src/api/mod.rs` (merge `mcp::routes()`),
  `server/tests/boundaries/mod.rs` (adapter `mcp` = `src/mcp/`; `ALLOWED`: `mcp` → `mcp_access`, `training`,
  `stats`, `home_assistant`), the boundary test fixture `rule1_refuses_an_edge_not_in_the_graph` gains
  `src/mcp/tools.rs` naming `crate::slices::accounts` → refused

**Interfaces:**
- Consumes: `McpAccess::authenticate`, `McpAuth` (Task 2).
- Produces: `pub fn routes() -> Router<AppState>` (`/mcp`: POST handler, GET and DELETE 405, 1 MiB body limit);
  `pub struct McpState { pub access: Arc<McpAccess>, pub training: Arc<Training>, pub stats: Arc<Stats>, pub ha: HaHandle }`
  with `impl FromRef<AppState> for McpState`; in `rpc.rs`: `pub const KNOWN_VERSIONS: [&str; 3]`,
  `pub fn parse(body: &[u8]) -> Result<Incoming, RpcError>`,
  `pub enum Incoming { Request { id: Value, method: String, params: Value }, Notification, Response }`,
  `pub fn result(id: &Value, result: Value) -> Value`, `pub fn error(id: &Value, code: i64, message: &str) -> Value`;
  Task 7 fills `tools/list` and `tools/call` through `tools::list()` and `tools::call(...)` (until then `tools/list`
  answers `{"tools":[]}` and `tools/call` `-32602`).
  Order of checks: `Origin` (403 `bad_origin`), bearer (401 `unauthorized` + `WWW-Authenticate: Bearer`),
  `MCP-Protocol-Version` (400 `bad_protocol_version`), `Content-Type` (415 `not_json`), size (413 `too_large`),
  then JSON-RPC.
- [ ] **Step 1: Write `server/tests/mcp_transport.rs`:** `initialize_answers_a_known_version`
  (`2025-06-18` → echoed; `1999-01-01` → `2025-11-25`; `capabilities.tools.listChanged` false; `serverInfo.name`
  `sibyl-workoutd`; no `Mcp-Session-Id` header); `initialized_notification_is_202`; `ping_is_an_empty_result`;
  `unknown_method_is_32601`; `a_batch_is_32600`; `not_json_is_32700_with_a_null_id`;
  `only_an_mcp_token_opens_mcp` (none, a device token, a web cookie, a removed MCP token → 401 with
  `WWW-Authenticate`); `another_origin_is_refused` (`Origin: http://evil.example` → 403; the server's own origin and
  no `Origin` pass); `an_unknown_protocol_version_header_is_400`; `get_and_delete_are_405`;
  `a_text_body_is_415_and_a_big_one_413`.
- [ ] **Step 2: Run** `cargo test --locked --test mcp_transport` → FAIL.
- [ ] **Step 3: Implement** `routes`, the handler and `rpc.rs` (the `initialize` `instructions` text: "Ids are 32
  hex characters. Weights are grams. Read a record before you change it and pass its change_no as base_change_no. A
  session starts with its first logged set and ends two hours after its last; there is no start or end."). Log one
  line per call: `mcp: <method or tool> by token <id>: ok|<code>`.
- [ ] **Step 4: Run** `--test mcp_transport`, `--test slice_boundaries`, `--test contract_routes`, `--no-run`,
  clippy, fmt → PASS.
- [ ] **Step 5: Commit** `feat(server): the /mcp endpoint, stateless Streamable HTTP`.

### Task 7: The tools

**Files:**
- Create: `server/src/mcp/tools.rs`, `server/tests/mcp_tools.rs`
- Modify: `server/src/mcp/mod.rs`

**Interfaces:**
- Consumes: Tasks 4–5 (`Training`), `Stats` (plan 1), `HaHandle::status`, Task 6.
- Produces: `pub fn list() -> Value` (`{"tools":[{name, title, description, inputSchema}]}` for the 13 tools of the
  spec's "Tools" table, schemas as `serde_json::json!` constants with `additionalProperties: false` and the spec's
  ranges); `pub fn call(state: &McpState, who: &McpAuth, name: &str, args: Value) -> Result<Value, ToolFault>`
  (`ToolFault::UnknownTool` → JSON-RPC `-32602`; `ToolFault::Refused { code, detail }` → result `isError: true`);
  success → `{"content":[{"type":"text","text":<json>}],"structuredContent":<json>,"isError":false}`.
  `WriteError` maps to codes: `Invalid` → its code, `Stale` → `stale` ("the record changed since it was read: read it
  again"), `LoggedRecord` → `logged_record`, `KindMismatch` → `kind_mismatch`, `Unauthorized` → `unauthorized`,
  `Store` → `internal`. `get_stats` maps `view` to the four `Stats` calls, `bad_range`, `bad_today`, `not_found` as
  the HTTP route.
- [ ] **Step 1: Write `server/tests/mcp_tools.rs`:** `tools_list_names_the_thirteen_tools` (names exactly the
  spec's; each schema an object with `additionalProperties: false`); `each_read_tool_answers` (one call per read tool
  on a seeded store: `list_exercises` has the 15 seeded exercises; `list_routines` has Routine A and B and the
  rotation; `get_stats` `training_days` equals `GET /api/v1/stats/training-days`; `ha_status` is `logged_out` without
  a login and carries no `url`); `log_set_through_mcp_reaches_a_device_pull` (after `log_set`, a device's
  `/api/v1/changes` holds the session and the set, writer = the server's); `stale_is_a_tool_error`
  (`isError` true, `structuredContent.error` `stale`); `unknown_argument_fields_are_a_tool_error`
  (`{"exercise_id":…, "colour":"red"}` → `isError`, nothing stored); `an_unknown_tool_is_32602`;
  `no_tool_touches_accounts_devices_or_tokens` (every tool's name and schema checked against a deny list:
  `account`, `password`, `device`, `pair`, `token`, `login`).
- [ ] **Step 2: Run** `cargo test --locked --test mcp_tools` → FAIL.
- [ ] **Step 3: Implement** `list` and `call` (deserialize `args` into the slice's input struct; a serde error is
  `Refused { code: "bad_arguments", detail: <serde's message> }`).
- [ ] **Step 4: Run** `--test mcp_tools`, `--test mcp_transport`, `--test slice_boundaries`, `--no-run`, clippy, fmt
  → PASS.
- [ ] **Step 5: Commit** `feat(server): MCP tools over training, stats and the Home Assistant status`.

### Task 8: Server docs and the smoke walk

**Files:**
- Modify: `protocol/README.md` (an "MCP endpoint" section: transport, auth, the tool table, the error mapping),
  `server/README.md` ("Connecting an assistant": make a token in Settings, then
  `claude mcp add --transport http workout http://<server>:8787/mcp --header "Authorization: Bearer <token>"`; Tailscale
  away from home; remove the token in Settings to cut it off; plain HTTP note), `server/tools/smoke.sh` (make a token
  with the smoke's cookie, `initialize` and `tools/list` with it, remove it, the next call 401)
- Create: `docs/features/mcp.md`

- [ ] **Step 1: Write the docs and the smoke steps.**
- [ ] **Step 2: Check** `bash -n server/tools/smoke.sh` (syntax only; the smoke itself runs in Task 12).
- [ ] **Step 3: Commit** `docs: the MCP endpoint and how to connect an assistant`.

### Task 9: The Settings card's mockup and review

**Files:**
- Modify: `docs/mockups/project/WebSettings.dc.html`, `docs/mockups/project/WebSettingsPhone.dc.html`

- [ ] **Step 1: Draw the card** beside DEVICES: the list (name, made, last used or never, REMOVE), the empty state,
  NEW TOKEN's layer (a name field, then the token once with COPY and the line that it is shown only now, DONE), the
  remove confirm, a failed list, a refused name. Words proposed in the mockup, in the copy table's style.
- [ ] **Step 2: Run the caw-ux-review skill** on the mockup; apply its findings; record the verdict in the mockup's
  notes.
- [ ] **Step 3: Commit** `docs(mockups): Settings card for MCP tokens`.

### Task 10: The Settings card

**Files:**
- Create: `server/web/src/app/pages/settings/McpTokensSection.tsx`, `McpTokenLayer.tsx`, `McpTokensSection.test.tsx`
- Modify: `server/web/src/api/{client.ts, types.ts}`, `server/web/src/app/copy.ts`,
  `server/web/src/app/pages/settings/SettingsPage.tsx`, `server/web/CHANGELOG.md`

**Interfaces:**
- Consumes: Task 3's routes; Task 9's mockup.
- Produces: `api.mcpTokens(): Promise<McpTokenRow[]>`, `api.createMcpToken(name: string): Promise<NewMcpToken>`,
  `api.removeMcpToken(id: number): Promise<void>`; `McpTokenRow { id: number; name: string; createdAtMs: number;
  lastUsedAtMs: number | null }` as the client maps other rows; the card built like `DevicesSection.tsx`
  (`useServerList`, `Row`, `SbConfirm`, `failureText`).
- [ ] **Step 1: Write `McpTokensSection.test.tsx`:** lists tokens; NEW TOKEN with a name shows the token once and
  COPY puts it on the clipboard; closing the layer shows the list without the token; REMOVE asks, then removes;
  `bad_name` and `too_many_tokens` show their words; a failed list shows `ListFailed`.
- [ ] **Step 2: Run** `npm run check` in `server/web` → FAIL.
- [ ] **Step 3: Implement** with the mockup's words in `copy.ts`.
- [ ] **Step 4: Run** `npm run check` → PASS.
- [ ] **Step 5: Commit** `feat(web): MCP tokens in Settings`.

### Task 11: The end-to-end walk

**Files:**
- Create: `server/web/e2e/mcp.spec.ts`
- Modify: `server/web/e2e/servers.ts` only if the spec needs its own server (port `18794`, temp data folder)

- [ ] **Step 1: Write the walk:** log in, Settings, NEW TOKEN "e2e", read the shown token, `fetch` `/mcp`
  `initialize` and `tools/call` `list_exercises` with it (15 exercises), REMOVE it, the next call is 401; screenshots
  at 390 and 1280 px into `test-results/screens/<size>/`.
- [ ] **Step 2: Run** only this spec through the test queue (`npm run e2e -- mcp.spec.ts`, label `mcp-e2e`; the
  arguments pass through to `playwright test`) → PASS.
- [ ] **Step 3: Commit** `test(web): e2e walk of an MCP token`.

### Task 12: Docs and the merge check

**Files:**
- Modify: `ARCHITECTURE.md` (server: `mcp_access`, `training`, the `mcp/` adapter and its edges; web: the card),
  `docs/RESUME.md`, the spec's status line, `docs/features/web-app.md` (the card)

- [ ] **Step 1: Write the docs; commit** `docs: MCP in ARCHITECTURE and the resume point`.
- [ ] **Step 2: The full merge check** through the shared test queue, the same command as plan 1's Task 11 with
  label `mcp-endpoint-merge`. Expected: all pass, `smoke.sh` includes the MCP steps.
- [ ] **Step 3: Deploy note for the orchestrator:** the database goes to version 3; an older server refuses it, so a
  rollback means restoring the backup from before the upgrade (server README "Restore"). Report for the merge; do not
  merge or push from the worker.
