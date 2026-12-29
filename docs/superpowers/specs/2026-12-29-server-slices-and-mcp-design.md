# Server feature slices with owners, then a read-write MCP endpoint

Status: design, waiting for the expert review (owner 2026-12-29: "expert review that plan before starting").
Plans: `docs/superpowers/plans/2026-12-29-server-slices.md` (first, on its own), then
`docs/superpowers/plans/2026-12-29-mcp-endpoint.md`.

## Intent

The owner's words (`docs/OWNER-NOTES.md`, 2026-12-29): "it has to go through a owner before being able to send changes
and write them ... so that if there are any race conditions or any invalid characters it will have that layer to be
able to stop it". And: "One home is fine and I'd like to add MCP"; "Make it read write".

So the server (`server/src`, crate `workoutd`) is split into feature slices. Each slice owns its tables and is their
only writer, through public entry points that check the input, hold the lock for the whole change, apply the
conflict rule, save and tell the changes channel. The compiler and one test make sure no other code reaches a
slice's tables or internals. The HTTP handlers become thin adapters over those entry points. Then an MCP endpoint
(`/mcp`, same server, same container) reads and writes the training records through the same owners, with its own
named, revocable token made in the web app's Settings.

## Goals

- G1. Every table has exactly one owning slice; only that slice's private `store.rs` names it in SQL.
- G2. Every write goes through one entry point of the owner, which does, in this order: check the input's shape
  (pure, before the lock), take the lock, check the credential again (the web session, device or MCP token that
  authorised the request still exists), check the input against what is stored, apply the conflict rule, save in one
  transaction, tell the changes channel, release the lock.
- G3. A slice's internals are private modules: another slice or an adapter that names one fails to compile. What the
  compiler can't see (SQL table names, `rusqlite` use, the allowed slice-to-slice edges) fails
  `server/tests/slice_boundaries.rs`, which runs in `cargo test`.
- G4. HTTP handlers only parse the request, call one entry point and map its answer to the API's reply.
- G5. The `/api/v1` contract does not change by a byte: `protocol/README.md`, `protocol/fixtures/`, every existing
  integration test's HTTP assertions, the board and the web app are untouched by plan 1.
- G6. MCP: read (exercises, routines, sessions and sets, stats, settings, Home Assistant status) and write (log a set,
  correct a set, hide or show, save an exercise, a routine, the rotation) through the owners, so the conflict rule
  and "never lose a logged set" (REQUIREMENTS P1, Y3; protocol "Web writes", W41) hold for every MCP write.
- G7. MCP access only by an MCP token: named, made and removed in Settings, never the web password, the board's device
  token or a pairing. It reaches nothing but the MCP tools.

## Non-goals

- No change to the single SQLite connection behind one `Mutex` (owner: one home). No connection pool, no second
  process, no async database driver.
- No new behaviour in plan 1, no new endpoint, no schema change.
- No OAuth, no MCP sessions (`Mcp-Session-Id`), no server-to-client SSE stream, no resources or prompts, no
  `listChanged` notifications. Tools only, stateless.
- MCP does not reach accounts, devices, pairing, the Home Assistant login, Home Assistant actions (media, trigger
  buttons, SEND TEST), pictures, the `settings`, `ha_settings`, `trigger`, `weight_chip` or `handle` records, or MCP
  tokens. Settings and equipment are read only through MCP or not at all (below).
- No "start session" or "end session" tool: the app has no such thing (GLOSSARY "Session": "The first logged set
  starts it and 2 h without a logged set ends it; there is no start or finish button"). `log_set` starts a session
  the way the web and the board do.

## Today (what the refactor starts from)

- `store/mod.rs`: `Store { conn: Mutex<Connection>, changes: watch::Sender<i64> }`; `Store::lock()` is public, so any
  module can run any SQL. `StoreGuard`'s `Drop` reads `MAX(change_no)` from `records` and tells the changes channel.
- Three writers of `records`, each doing the steps itself: `api/sync.rs` `push` (validates with
  `PushRequest::validate`, checks the server writer, calls `records::apply_batch`), `api/records.rs` `write`
  (validates with `WebWriteRequest::validate`, checks the session under the lock, calls `records::apply_web_writes`),
  `seed.rs` (`apply_records`).
- Accounts, sessions, devices, pictures, `ha_options` are written from handlers through `store::*` functions; the
  session re-check (`auth::require_session`) is each handler's job. `ha/` reads `records` and `web_sessions`
  directly (`ha/client.rs` `watched`, `ha/mod.rs` `is_alive`).
- 22 integration test files in `server/tests/` reach `workoutd::store::*` internals (to set up data and to inject a
  race: remove an account while a hash runs).

## Layout after plan 1

```
server/src/
  main.rs            builds the slices, serves (adapter)
  lib.rs             pub mod api, clock, config, error, ids, protocol, slices
  clock.rs ids.rs config.rs error.rs protocol.rs      kernel: no feature rules, no SQL
  api/               HTTP adapter: router, extract, auth (cookie, bearer), one file per route group
  slices/
    mod.rs           Slices: builds every slice and holds their handles
    db/              the store kernel: Store, migrations, meta (db_id, server_writer), backup, Credential, Reader
    records/         owner of `records`: push, web writes, server edits, seed, pull, reads, the changes channel
    stats/           reads records, computes the data points (no tables)
    accounts/        owner of `accounts`, `web_sessions`: setup, login, logout, accounts, passwords, the limiter
    devices/         owner of `devices` and the in-memory pairing code: pair, list, revoke, device auth
    pictures/        owner of `pictures`
    home_assistant/  owner of `ha_options` and the session file: login, connection, options, actions
    sounds/          the rest alarm WAVs (no tables)
    streams/         the open changes channel streams (no tables): the cap, the close on revocation or logout
```

Plan 2 adds `slices/mcp_access/` (owner of `mcp_tokens`), `slices/training/` (typed training views and commands,
no tables) and the MCP adapter `src/mcp/`.

Inside a slice, as in the firmware's foundations (`docs/foundations/architecture.md`, "Split each slice into model,
port, service, adapter and ui"): `mod.rs` is the slice's public face (its service struct and the types its entry
points take and give); `model.rs` (or `model/`) holds pure rules and validation; `store.rs` is the private SQLite
adapter; `seams.rs` holds test-only helpers (below). Only `mod.rs` items are `pub`; `mod store;` and `mod model;`
are private, so `crate::slices::records::store` is a compile error outside `records`.

The kernel modules `clock`, `ids`, `config`, `error`, `protocol` keep no feature rules: `protocol` keeps the wire
types (serde structs, limits as constants) and loses its `validate` functions to `records/model.rs`; `conflict.rs`
moves to `records/conflict.rs` (re-exported as `slices::records::{wins, Version}` for the fixtures test).

## Slices, their tables and entry points

Each slice's service struct is built once in `Slices::new` and shared as `Arc<…>`. Times come from the slice's own
`Arc<dyn Clock>` (no caller passes a `now`). Every fallible entry point returns the slice's own error enum; adapters
map it (HTTP: `ApiError`; MCP: a tool error).

| Slice | Owns | Public entry points (writes **bold**) |
| --- | --- | --- |
| `db` | `meta`, the schema (`migrations/`), the database file, the daily backups | `Store::open`, `Store::open_in_memory`, the daily backup (`backup.rs`: one copy a day, only when something changed since the newest copy, 7 kept, oldest dropped first), `db_id()`, `server_writer()`; slices only: `lock()`, `Reader`, `Credential` |
| `records` | `records`, the changes channel | **`push(&PushRequest) -> PushOutcome`** (the board's sync), **`write_web(&[WebWrite], &dyn Credential) -> WebWriteOutcome`**, **`edit(&dyn Credential, plan) -> EditOutcome`** (server-authored edits planned against a consistent read; plan 2's `training` uses it), **`apply_seed()`**; reads `changes_since`, `get`, `all_of_kinds`, `max_change_no`, `count`; `subscribe_changes()` |
| `stats` | nothing | `training_days`, `muscle_groups`, `exercise_list`, `exercise_series` (each `(range, today)`; loads the four kinds through `records.all_of_kinds` in one lock, computes outside it) |
| `accounts` | `accounts`, `web_sessions`, the login limiter, the setup token | `needs_setup`, **`setup`**, **`login`**, **`logout`**, `authenticate(cookie_token) -> WebSession`, `list`, **`create`**, **`change_password`**, **`remove`**; `WebSession` implements `Credential` |
| `devices` | `devices`, the pairing code (memory) | **`issue_code(&WebSession)`**, **`pair(code, name)`**, `authenticate(bearer_token) -> DeviceAuth` (touches `last_seen_ms`), `device(id)`, `list`, **`revoke(id)`**; `DeviceAuth` implements `Credential` |
| `pictures` | `pictures` | **`upload(bytes, &dyn Credential) -> (id, is_new)`**, `read(id)` |
| `home_assistant` | `ha_options`, `<data>/home-assistant.json` | what `ha/` offers today (`status`, **`login`**, **`code`**, **`logout`**, `retry`, `options`, `action`, `rest_alarm_test`, the connection task), plus **`put_device_options(value)`**, `device_options()`; its web-session checks take `&WebSession` |
| `sounds` | nothing | `prepare()`, `sound(name, file)` |
| `streams` | nothing (memory) | `open(owner, &dyn Credential) -> Place`, `close_session(hash)`, `close_device(id)`, `open_streams()` |

Plan 2:

| Slice | Owns | Public entry points |
| --- | --- | --- |
| `mcp_access` | `mcp_tokens` | **`create(name, &WebSession)`**, `list()`, **`revoke(id, &WebSession)`**, `authenticate(bearer) -> McpAuth` (touches `last_used_ms`); `McpAuth` implements `Credential` |
| `training` | nothing (uses `stats`' `Day` and its readable-exercise rule) | views: `exercises`, `routines`, `sessions`, `session`, `settings`; commands: **`log_set`**, **`correct_set`**, **`set_hidden`**, **`save_exercise`**, **`save_routine`**, **`save_rotation`**; every command writes only through `records.edit` |

### Dependency rules

Arrows point down only. A slice may use the kernel modules and the slices listed for it, through their `mod.rs`
items only; nothing else:

```
adapters:  api ──► every slice          mcp (plan 2) ──► mcp_access, training, stats, home_assistant
slices:    training ──► records, stats  stats ──► records
           home_assistant ──► records, accounts, db
           devices ──► accounts, streams, db
           accounts ──► streams, db
           mcp_access ──► accounts, db
           records ──► db      pictures ──► db      streams ──► db      sounds ──► (none)
           db ──► (none)
```

`records` does not depend on `accounts` or `mcp_access`: a write takes a `&dyn Credential` (trait in `db`), so the
owner of the credential decides whether it is still live, inside the records lock.

`server/tests/slice_boundaries.rs` reads every `.rs` file under `server/src/` and fails on:

1. a reference `crate::slices::<b>` from slice `a` (or adapter `a`) that the table above does not allow;
2. a grouped slice import (`crate::slices::{…}`) or a `super::super` inside `slices/` (so every edge is spelled out);
3. a table name of `migrations/*.sql` after `FROM`, `INTO`, `UPDATE`, `JOIN` or `TABLE` in a file outside its
   owner (`meta` → `db`; `records` → `records`; `accounts`, `web_sessions` → `accounts`; `devices` → `devices`;
   `pictures` → `pictures`; `ha_options` → `home_assistant`; `mcp_tokens` → `mcp_access`);
   The one exception, noted beside it in the test: `slices/db/backup.rs` may name every table in a `SELECT`, never
   in a write. The backup's change digest reads every table and leaves out the bookkeeping columns (a device's
   `last_seen_ms`, session refreshes, the limiter; owner 2026-12-29 via the orchestrator, branch `backup-changed`);
   it copies the whole file and writes nothing to a table. A table added later (plan 2's `mcp_tokens`) gets its
   bookkeeping columns (`last_used_ms`) added to that list in the same task;
4. `rusqlite` named outside `slices/db/` and `slices/<x>/store.rs`;
5. `pub mod store` or `pub mod model` in a slice's `mod.rs`;
6. `seams` named anywhere in `server/src/` outside the slice that defines it;
7. a table in `migrations/` with no owner in the test's map (a new table must be given one).

Its checker functions have their own tests on small text fixtures (one per rule, each showing the rule fails), as
`server/web/scripts/check-layers.test.ts` does for the web app.

### Test seams

Integration tests are another crate: they see only `pub` items. Some tests need what no adapter may do (insert a
record version by the conflict rule alone, delete `meta.db_id`, remove an account mid-request). Each slice that needs
it has `pub mod seams` with exactly those helpers (`records::seams::apply_versions`,
`db::seams::with_connection`, `accounts::seams::remove_account_now`, …). Rule 6 above keeps `src/` from using them.
Tests that need more than a seam move into the slice as unit tests (`#[cfg(test)] mod tests` in the slice).

## Locking and transactions

- One `Mutex<Connection>` in `db::Store`, as today. `Store::lock()` is `pub(in crate::slices)`: adapters cannot take
  it (compile error), slices can. The guard is not `Send`, so a guard held across an `.await` in a handler does not
  compile (R29 holds by construction).
- A write entry point: pure shape checks first (no lock; the order of faults stays as `protocol/README.md` says);
  then `lock()`, `transaction()`, `credential.is_live(&Reader)` (401 when not), the checks against what is stored,
  the conflict rule, the writes, `commit()`; then, still under the lock, the changes channel is told the new
  `max_change_no` (`records` only), so change numbers are told in order; then the lock is released.
- The changes channel moves from `StoreGuard::drop` into `records`: `db` no longer reads the `records` table. Every
  `records` write entry point ends with `self.tell_changes(&conn)`; a write that stored nothing tells nothing (as
  today, `send_if_modified`).
- Read entry points take the lock once per call, so a reply is one consistent view (stats load four kinds in one
  lock and compute after releasing it, as today).
- Argon2 stays off the lock (`accounts`): the entry point hashes first, then locks and checks again that nothing
  changed meanwhile (as today's handlers do; the code moves, the order does not).
- Lock order stays: store, then the stream hub; store, then the pairing code.
- `records.edit(credential, plan)`: `plan` is a `FnOnce(&RecordsView) -> Result<Vec<WebWrite>, Refusal>` that
  reads through `RecordsView` (`get`, `all_of_kind`) inside the same transaction and returns the versions to write.
  The edits then go through exactly the web-write path (`WebWriteRequest` validation, repeat, stale,
  `kind_mismatch`, `logged_record`, the server's writer and time `max(now, stored + 1)`). `write_web` is
  `edit(credential, |_| Ok(writes))` after the same shape checks. One path for every server-authored version.

## MCP endpoint (plan 2)

### Transport

MCP Streamable HTTP, stateless, JSON replies only, on `POST /mcp`:

- One JSON-RPC 2.0 message per POST. A request gets `200`, `Content-Type: application/json`, one response. A
  notification or a response from the client gets `202` with no body. An array (a batch) is `400` with JSON-RPC
  `-32600`. Not JSON: `400`, `-32700`, `id` null.
- `GET /mcp` and `DELETE /mcp`: `405` (no server stream, no sessions). No `Mcp-Session-Id` is ever sent.
- Methods: `initialize`, `notifications/initialized` (202), `ping`, `tools/list`, `tools/call`. Any other: `-32601`.
- Protocol versions: the server knows `2025-11-25`, `2025-06-18`, `2025-03-26`. `initialize` answers the client's
  version when known, else `2025-11-25`. A later request whose `MCP-Protocol-Version` header names an unknown
  version is `400` `bad_protocol_version`; no header is taken as `2025-03-26` (the spec's rule). The first plan-2
  task checks the current MCP specification and updates this list if a newer revision exists.
- `initialize` result: `capabilities: {"tools": {"listChanged": false}}`, `serverInfo: {"name": "sibyl-workoutd",
  "version": <crate version>}`, `instructions`: one paragraph (ids are 32 hex, weights are grams, read before you
  write and pass the record's `change_no` as `base_change_no`, a session starts with its first set).
- `tools/call`: unknown tool is JSON-RPC `-32602`. Arguments that don't fit the tool's schema, and every refusal of an
  owner (stale, invalid, not found), are a tool result with `isError: true`, so the assistant can read it and try
  again; its `structuredContent` is `{"error": <code>, "detail": <text>}` and its text content the same JSON.
  A success has `structuredContent` (the tool's JSON) and the same JSON as one text content item.
- Body: JSON only (`415 not_json` otherwise, checked before the body is read), at most 1 MiB (`413 too_large`).

Decision: **hand-rolled JSON-RPC, no `rmcp`.** The subset above is small (initialize, ping, two tool methods, JSON
replies); hand-rolled it adds no crate, so `server/tools/vendor.sh` and the offline Docker build are untouched; auth,
limits and error shapes stay the server's own, tested with the same `tower::oneshot` harness as every route. `rmcp`
(3.x in the local cargo cache) brings a session manager, SSE and `schemars`, none of which this endpoint uses, and
moves fast between minor versions. Revisit if server-to-client messages are ever needed.

### Access: the MCP token

- Format `sibyl_mcp_` + 64 lowercase hex (32 random bytes). The prefix makes it useless anywhere else: device and
  "either" routes accept only 64 hex (`auth::is_token`), so an MCP token sent there is `401`; `/mcp` accepts only this
  form. Stored as SHA-256 of the whole string. Shown once, in the reply that made it.
- Table `mcp_tokens (id INTEGER PRIMARY KEY, name TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE, created_at_ms
  INTEGER NOT NULL, last_used_ms INTEGER, revoked_at_ms INTEGER)`, migration `0003_mcp_tokens.sql`,
  `SCHEMA_VERSION` 3. Removed tokens keep their row (like devices); the list shows only live ones.
- Name: 1–64 characters, no control characters (`char::is_control`), trimmed; else `422 bad_name`. At most 20 live
  tokens: `409 too_many_tokens`.
- Routes (web session only; a device token or an MCP token is `401`):

  | Endpoint | Request → reply | Errors |
  | --- | --- | --- |
  | `GET /api/v1/mcp-tokens` | → `{"tokens":[{"id","name","created_at_ms","last_used_ms"}]}` (live, oldest first) | |
  | `POST /api/v1/mcp-tokens` | `{"name"}`, body ≤ 4 KiB → 201 `{"id","name","token","created_at_ms"}` | 422 `bad_name`; 409 `too_many_tokens` |
  | `DELETE /api/v1/mcp-tokens/{id}` | → 204 (also when already removed) | 404 `not_found` |

- `/mcp` auth: `Authorization: Bearer sibyl_mcp_…` checked before the body; missing, malformed, unknown or removed
  is `401` with `WWW-Authenticate: Bearer` and the API's error body. A cookie is never read on `/mcp`.
- `McpAuth` is a `Credential`: every MCP write checks it again inside the records lock, so a token removed while a
  call waits writes nothing.

### Scope: what an MCP token can reach

Structural, not a list of checks: the MCP adapter's state (`McpState`) holds only `mcp_access` (authenticate),
`training`, `stats` and `home_assistant` (status only), so no tool can call accounts, devices, pairing, the Home
Assistant login or actions, pictures or tokens; rule 1 of the boundary test keeps it that way. A test calls every
`/api/v1` route with an MCP token and expects `401` from each one that needs a credential.

### Tools

Every record a tool returns carries its `id` and `change_no`; every write that changes a stored record takes
`base_change_no` (0 for a new one). Weights in grams, days `YYYY-MM-DD`, times Unix ms.

| Tool | Input | Output | Owner called |
| --- | --- | --- | --- |
| `list_exercises` | `include_hidden?` (false) | `{"exercises":[{id, change_no, hidden, name, short, primary, secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how}]}` by name | `training.exercises` |
| `list_routines` | `include_hidden?` | `{"routines":[{id, change_no, hidden, name, short, type, note, items:[{exercise_id, exercise_name, sets, reps, rest_s} \| {variant_block:true}], variants:[[…]]}], "rotation":{id, change_no, routine_ids}}` | `training.routines` |
| `list_sessions` | `from_day?`, `to_day?`, `limit?` (1–100, 20) | `{"sessions":[{id, change_no, hidden, day, started_at_ms, routine_id, routine_name, variant, set_count, running}]}` newest first | `training.sessions` |
| `get_session` | `session_id` | `{"session":{…as above}, "sets":[{id, change_no, hidden, exercise_id, exercise_name, set_no, weight_g, reps, logged_at_ms, corrects}]}` by `logged_at_ms` | `training.session` |
| `get_settings` | none | `{"settings":{change_no, weekly_target, remind_after_days, heads_up_days, session_gap_min, rest_alarm, rest_alarm_stop_s}}` (read as the web reads them) | `training.settings` |
| `get_stats` | `view` (`training_days`, `muscle_groups`, `exercises`, `exercise`), `range?`, `today?`, `exercise_id?` (for `exercise`) | the matching `/api/v1/stats/*` reply, same JSON | `stats.*` |
| `ha_status` | none | `{"status": "logged_out"\|"connecting"\|"connected"\|"unreachable"}` (no URL, no user name) | `home_assistant.status` |
| `log_set` | `exercise_id`, `weight_g` (0–500000), `reps` (0–100), `day`, `routine_id?`, `variant?` | `{"session_id","set_id","set_no","started_session":bool,"change_no"}` | `training.log_set` → `records.edit` |
| `correct_set` | `set_id`, `base_change_no`, `weight_g`, `reps` | `{"hidden_set_id","set_id","change_no"}` | `training.correct_set` → `records.edit` |
| `set_hidden` | `kind` (`exercise`, `routine`, `session`, `set`), `id`, `hidden`, `base_change_no` | `{"id","hidden","change_no"}` | `training.set_hidden` → `records.edit` |
| `save_exercise` | `id?` (new when absent), `base_change_no`, and any of `name, short, primary, secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how` | `{"id","change_no"}` | `training.save_exercise` → `records.edit` |
| `save_routine` | `id?`, `base_change_no`, any of `name, short, type, note, items, variants` | `{"id","change_no"}` | `training.save_routine` → `records.edit` |
| `save_rotation` | `routine_ids`, `base_change_no` | `{"id","change_no"}` | `training.save_rotation` → `records.edit` |

Rules the `training` commands add before `records` checks its own (the records rules always apply after them):

- **`log_set`**: the exercise is a stored, shown, readable exercise (`stats::history` "readable" rule); `day` is a
  date within one day of the server's UTC date (a local date is never further off); `routine_id` names a stored
  routine, `variant` (1-based) one of its variants. Joins the running session (GLOSSARY "Running session": the
  session of the newest counted set while that set is younger than `session_gap_min`, default 120) when its
  `routine_id` is the same, else writes a new `session` record (`routine_id`, `variant`, `started_at_ms` = now,
  `day`) in the same edit. The set: `session_id`, `exercise_id`, `set_no` = that exercise's shown sets in the
  session + 1, `weight_g`, `reps`, `logged_at_ms` = now. The plan runs inside the records lock, so two `log_set`
  calls at once never start two sessions. Mirrors `server/web/src/model/session.ts` `planLogSet` and
  `summary.ts` `runningSession`; their test cases are ported.
- **`correct_set`**: the stored set is shown; hides it and writes a new set with `corrects` = its id, the same
  session, exercise, `set_no` and `logged_at_ms`, the new `weight_g` and `reps`, in one edit (W41: a logged set's
  numbers never change in place).
- **`set_hidden`**: only those four kinds; the stored record is of that kind. Hidden is the record's delete and is
  reversible (`hidden: false` shows it again); records are never removed (R7), so P1 holds.
- **`save_exercise`**: patch semantics: given fields replace, the rest (unknown keys included) stay as stored. A new
  one needs `name`, `primary`, `equipment`; defaults `secondary` `[]`, `weight_g` 0, `sets` 3, `reps` 10, `rest_s` 90,
  `note` `""`, `how` null, `short`, `dumbbells`, `picture`, `picture_upload`, `handle_id` null. Limits (the web
  editor's, `server/web/src/app/pages/exercises/exerciseDraft.ts` and `routineDraft.ts`): `name` 1–40 bytes of UTF-8,
  `note` ≤ 160, `how` ≤ 600, `short` ≤ 5 letters or null; no control characters in any text but `\n` in `how`; `primary` and
  `secondary` muscle group keys (no repeat, `primary` not in `secondary`); `equipment` one of the four;
  `dumbbells` 1–10 or null; `weight_g` 0–500000; `sets` 1–10; `reps` 1–100; `rest_s` 0–600. The implementer
  confirms each limit against those files and the firmware's exercise codec before coding; a differing limit is
  taken from the board's codec and noted in the plan.
- **`save_routine`**: same patch rule and text limits (`name` 1–40 bytes, `short` ≤ 5 letters or null, `note` ≤ 160, `type` 1–32 of `[a-z_]`); items are
  `{exercise_id, sets 1–10, reps 1–100, rest_s 0–600}` naming stored exercises, or `{variant_block: true}` at most
  once; `variants` only with a variant block, each a non-empty list of exercise items (an empty one is dropped, as the web's `dropEmptyVariants`), at most 9 (the web names them `short` + 1 to 9); an item's unknown
  keys of a stored item are kept when the item at that place names the same exercise.
- **`save_rotation`**: the record `rotation` `main` (seed id); `routine_ids` 0–20 distinct stored routines.

### Security notes

- `Origin`: a request with an `Origin` header that does not name the request's own `Host` is `403 bad_origin`
  (the spec's DNS-rebinding rule; the same check as the changes channel). No CORS headers are sent.
- Plain HTTP on the LAN, like the device token (server README): for use away from home, Tailscale.
- Logged per call: `mcp: <tool> by token <id>: ok|<code>`; never arguments, never the token.
- A tool's list arguments are capped (`limit` ≤ 100, `routine_ids` ≤ 20, `items` ≤ 50, variants ≤ 9), and every
  edit is at most a few records, far inside the records batch limit (100).
- An assistant can hide many records; hidden is reversible and the token removable at once. No bulk tool exists.

### Settings UI (plan 2)

Settings gets a card for MCP tokens beside DEVICES and ACCOUNTS: the live tokens (name, made, last used, REMOVE with
a confirm), and NEW TOKEN (a name, then the token shown once with COPY and the line that it shows only now). Words,
layout and states come from a mockup (`docs/mockups/project/WebSettings.dc.html` and `WebSettingsPhone.dc.html`) and a
caw-ux-review before it is built; new words go into `docs/GLOSSARY.md` ("MCP endpoint", "MCP token") and
`server/web/src/app/copy.ts`.

## Migration steps

Plan 1 (one branch, each step green, merged alone before plan 2 starts):

1. A contract guard test: every endpoint row of `protocol/README.md` answers its method with a status other than 404
   and 405 (catches a route lost in the move).
2. The boundary test, with a shrinking list of legacy files it still allows; the list must be empty at the end.
3. `slices/db` (Store, meta, the daily backup as `backup-changed` left it on main, `Credential`, `Reader`), with the
   changes channel still where it was.
4. `records` (validation, conflict rule, seed, push, web writes, `edit`, reads, the changes channel). `api/sync.rs`,
   `api/records.rs` thin.
5. `accounts` (with argon2, limiter, setup token), `api/auth.rs` for the cookie and bearer extractors.
6. `devices` (with pairing), `streams` (with credential-checked open).
7. `pictures`, `stats`, `sounds`.
8. `home_assistant` (move `ha/` as is, then swap its store reads for `records.get` and `WebSession`).
9. `AppState` holds the slices; `store/`, `auth.rs`, `pairing.rs`, `seed.rs`, `stream_hub.rs`, `conflict.rs` gone;
   the legacy list is empty; tests use entry points or seams.
10. ARCHITECTURE.md "Server modules", `server/README.md`, GLOSSARY; the full merge check through the test queue.

Plan 2: GLOSSARY words; migration 3 and `mcp_access`; token routes; `training`; the `/mcp` adapter and its tools;
the mockup and its review; the Settings card; e2e; docs; the full merge check.

## Risks

- **A silent contract change in the move.** Mitigation: plan 1 changes no HTTP test assertion (only imports and
  setup); the contract guard; the protocol fixtures test; `smoke.sh` and the web e2e at the end.
- **Moving `ha/` (about 4,000 lines) hides edits in a big diff.** Mitigation: one commit that only moves files and
  fixes paths, then a separate commit for each behaviour-neutral edit.
- **Tests that inject races lose their hooks.** Mitigation: seams, or the test moves into the slice as a unit test;
  each such test is listed in its task and must still fail when the race fix is reverted.
- **Schema 3 blocks a rollback.** An older server refuses a version 3 database (`store_open` rule). Rolling back
  plan 2 means restoring the backup made before the upgrade (server README "Restore"); the plan-2 deploy note says so.
- **MCP spec drift.** The version list and the stateless JSON subset are checked against the current spec in plan 2's
  first task; clients that need SSE replies or sessions would not work with this server.
- **Which clients can connect.** Claude Code and other local clients that send a bearer header can. claude.ai's
  remote connectors reach servers from the internet with OAuth and cannot reach a LAN server: not supported.
