# Server feature slices with owners, then a read-write MCP endpoint

Status: plan 1 (server slices) merged (54539a2f). Plan 2 (MCP) built on branch `mcp-endpoint` (ledger
`.superpowers/plan2-progress.md`), checked with Claude Code 2.1.357, awaiting the full merge check.
Design revised after the expert review and its re-review (`.superpowers/reviews/2026-12-29-expert-review.md`; every
finding is answered in "Review findings" at the end). Plans:
`docs/superpowers/plans/2026-12-29-server-slices.md` (first, on its own), then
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

## Owner questions (each has a default the plans build; change the default here and in the plan's task)

| # | Question | Default built |
| --- | --- | --- |
| Q1 | Which assistant connects? | Claude Code and other clients that send a fixed `Authorization: Bearer` header, on the LAN or over Tailscale. claude.ai's remote connectors (internet, OAuth) are not supported |
| Q2 | Tools to start or end a session? | None: the app has no such thing (GLOSSARY "Session"); `log_set` starts one, 2 h without a set ends it |
| Q3 | May MCP change training settings or equipment (plates, handles)? | No: settings are read only (`get_settings`), equipment is not reachable |
| Q4 | A read-only token as an option? | None: every MCP token reads and writes ("Make it read write") |
| Q5 | May an assistant log sets for a past day ("log yesterday's workout")? | No: a set is logged at "now"; `day` must be within one day of the server's UTC date |
| Q6 | Do the new character and size checks also refuse a board push? | No: a refused board record would stay in the board's journal and never sync, against "never lose a logged set" (P1, Y3). Board pushes keep today's checks; the new checks apply to web and MCP writes |

## Goals

- G1. Every table has exactly one owning slice; only that slice's private `store.rs` names it in SQL (the backup's
  read-only digest is the one exception, below).
- G2. Every write goes through one entry point of the owner, which does, in this order: check the input's shape
  (pure, before the lock), take the lock, check the credential again (the web session, device or MCP token that
  authorised the request still exists), check the input against what is stored, apply the conflict rule, save in one
  transaction, tell the changes channel, release the lock. **Exception, kept as today:** the board's `POST /sync` and
  `PUT /ha-options` do not re-check the device inside the lock (the extractor checked it a moment before; plan 1
  changes no behaviour, and a revoked board's last push in flight is harmless: its records are its own).
- G3. A slice's internals are private modules: another slice or an adapter that names one fails to compile. What the
  compiler can't see fails `server/tests/slice_boundaries.rs`, which runs in `cargo test`.
- G4. HTTP handlers only parse the request, call one entry point and map its answer to the API's reply.
- G5. The `/api/v1` contract does not change by a byte in plan 1: `protocol/README.md`, `protocol/fixtures/`, every
  existing integration test's HTTP assertions, the board and the web app are untouched.
- G6. MCP: read (exercises, routines, sessions and sets, stats, settings) and write (log a set, correct a set, hide or
  show, save an exercise, a routine, the rotation) through the owners, so the conflict rule and "never lose a logged
  set" (REQUIREMENTS P1, Y3; protocol "Web writes", W41) hold for every MCP write, and a retried MCP call never writes
  twice.
- G7. MCP access only by an MCP token: named, made and removed in Settings, never the web password, the board's device
  token or a pairing. It reaches nothing but the MCP tools.
- G8. The owner of the records stops invalid characters and sizes for every web and MCP write (owner: "any invalid
  characters ... that layer to be able to stop it"), not only for MCP.
- G9. No rollback or migration loses a logged set.

## Non-goals

- No change to the single SQLite connection behind one `Mutex` (owner: one home). No pool, no second process, no async
  database driver.
- No new behaviour in plan 1, no new endpoint, no schema change.
- No OAuth, no MCP sessions (`Mcp-Session-Id`), no SSE, no `subscriptions/listen`, no resources or prompts, no
  `listChanged`, no input requests (MRTR). Tools only, stateless.
- MCP does not reach accounts, devices, pairing, Home Assistant (login, status, actions, media, trigger buttons, SEND
  TEST), pictures, the `settings`, `ha_settings`, `trigger`, `weight_chip` or `handle` records, or MCP tokens.
- No "start session" or "end session" tool (Q2).

## Today (what the refactor starts from)

- `store/mod.rs`: `Store { conn: Mutex<Connection>, changes: watch::Sender<i64> }`; `Store::lock()` is public, so any
  module can run any SQL. `StoreGuard`'s `Drop` reads `MAX(change_no)` from `records` and tells the changes channel.
- Three writers of `records`, each doing the steps itself: `api/sync.rs` `push`, `api/records.rs` `write`, `seed.rs`.
- Accounts, sessions, devices, pictures, `ha_options` are written from handlers through `store::*` functions; the
  session re-check (`auth::require_session(conn, auth, now_ms)`, with expiry) is each handler's job. `ha/` reads
  `records` and `web_sessions` directly.
- `error.rs` (kernel) holds `StoreError`, which wraps `rusqlite::Error`, and `ApiError` (HTTP).
- Branch `backup-changed` (on main before plan 1 starts): the daily copy is skipped when nothing changed since the
  newest one, by a digest over every table (built from `sqlite_schema`) that leaves out bookkeeping
  (`BOOKKEEPING_TABLES` `web_sessions`; `BOOKKEEPING_COLUMNS` `devices.last_seen_ms`, `ha_options.updated_at_ms`);
  7 kept, oldest dropped first. It uses `stats::days::Day`.
- 22 integration test files in `server/tests/` reach `workoutd::store::*` internals.

## Layout after plan 1

```
server/src/
  main.rs            builds the slices, serves (adapter)
  lib.rs             pub mod api, clock, config, day, ids, protocol, slices
  clock.rs ids.rs day.rs protocol.rs                 kernel: no feature rules, no SQL, names no slice
  config.rs          the environment `main` reads (adapter side: it names Home Assistant's login types)
  api/               HTTP adapter: router, extract, auth (cookie, bearer), error (ApiError), one file per route group
  slices/
    mod.rs           Slices: builds every slice and holds their handles
    db/              the store kernel: Store, StoreError, migrations, meta, the daily backup, Credential, Reader
    records/         owner of `records`: push, web writes, server edits, seed, pull, reads, the changes channel
    stats/           reads records, computes the data points (no tables)
    accounts/        owner of `accounts`, `web_sessions`: setup, login, logout, accounts, passwords, the limiter
    devices/         owner of `devices` and the in-memory pairing code
    pictures/        owner of `pictures`
    home_assistant/  owner of `ha_options` and the session file: login, connection, options, actions
    sounds/          the rest alarm WAVs (no tables)
    streams/         the open changes channel streams (no tables)
```

Plan 2 adds `slices/mcp_access/` (owner of `mcp_tokens`), `slices/training/` (typed training views and commands,
no tables) and the MCP adapter `src/mcp/`.

Inside a slice, as in the firmware's foundations (`docs/foundations/architecture.md`, "Split each slice into model,
port, service, adapter and ui"): `mod.rs` is the public face (its service struct and the types its entry points take
and give); `model.rs` holds pure rules and validation; `store.rs` is the private SQLite adapter and the only file of
the slice with SQL; `seams.rs` holds test-only helpers. `mod store;` and `mod model;` are private, so
`crate::slices::records::store` is a compile error outside `records`.

Kernel: `protocol` keeps the wire types and limits and loses its `validate` functions to `records/model.rs`;
`conflict.rs` moves to `records/conflict.rs` (re-exported as `slices::records::{wins, Version}`; `Record::version()`
becomes `Version::of(&Record)` there, so `protocol` names no slice); `day.rs` is today's
`stats/days.rs` (`Day`, `from_ms_utc`, `parse`, `week_start`, `plus`), used by `db/backup.rs`, `stats`, `training` and
`api/stats.rs`; `StoreError` moves to `slices/db/error.rs`, `ApiError` and `impl From<StoreError> for ApiError` to
`api/error.rs`, and `src/error.rs` goes.

## Slices, their tables and entry points

Each slice's service struct is built once in `Slices::new` and shared as `Arc<…>`. Times come from the slice's own
`Arc<dyn Clock>`; an entry point reads `now` once and uses it for every check in it. Every fallible entry point
returns the slice's own error enum; adapters map it (HTTP: `ApiError`; MCP: a tool error).

| Slice | Owns | Public entry points (writes **bold**) |
| --- | --- | --- |
| `db` | `meta`, the schema, the database file, the daily backups, the copy before a migration | `Store::open(path)`, `Store::open_in_memory()`, the daily backup (`backup_if_changed`, `prune`, the private-file checks), `db_id()`, `server_writer()`; slices only: `lock()`, `Reader`, the sealed `Credential`; plan 2: `Store::open_for_server(path, backup_dir, day)` (copies before a migration), `downgrade(path, to)` |
| `records` | `records`, the changes channel | **`push(&PushRequest) -> Result<PushResponse, PushError>`**; **`write_web(&WebWriteRequest, &dyn Credential) -> Result<WebWriteResponse, WriteError>`**; **`edit(&dyn Credential, plan) -> Result<WebWriteResponse, WriteError>`**; **`apply_seed()`**; reads `changes`, `get`, `all_of_kinds` (each a `PulledRecord` with its `change_no`), `max_change_no`, `count`; `subscribe_changes()` |
| `stats` | nothing | `training_days`, `muscle_groups`, `exercise_list`, `exercise_series` (each `(range, today)`; loads four kinds through one `records.all_of_kinds`, computes outside the lock) |
| `accounts` | `accounts`, `web_sessions`, the login limiter, the setup token | `needs_setup`, **`setup`**, **`login`**, **`logout`**, `authenticate(cookie_token) -> WebSession`, `list`, **`create`**, **`change_password`**, **`remove`** |
| `devices` | `devices`, the pairing code (memory) | **`issue_code(&WebSession)`**, **`pair(code, name)`**, `authenticate(bearer) -> DeviceAuth` (touches `last_seen_ms`), `name(id)`, `list`, **`revoke(&WebSession, id)`** |
| `pictures` | `pictures` | **`upload(bytes, &dyn Credential) -> (id, is_new)`**, `read(id)` |
| `home_assistant` | `ha_options`, `<data>/home-assistant.json` | what `ha/` offers today (status, **login**, **code**, **logout**, retry, options, action, rest-alarm test, the connection task), plus **`put_device_options(value)`**, `device_options()`; its web-session checks take `&WebSession` |
| `sounds` | nothing | `prepare()`, `sound(name, file)` |
| `streams` | nothing (memory) | `open(owner, &dyn Credential) -> Place`, `close_session(hash)`, `close_device(id)`, `open_streams()` |
| `mcp_access` (plan 2) | `mcp_tokens` | **`create(&WebSession, name)`**, `list()`, **`revoke(&WebSession, id)`**, `authenticate(bearer) -> McpAuth` (touches `last_used_ms`); a token lives while its account and that account's password do (`accounts::account_stamp`) |
| `training` (plan 2) | nothing | views `exercises`, `routines`, `sessions`, `session`, `settings`; commands **`log_set`**, **`correct_set`**, **`set_hidden`**, **`save_exercise`**, **`save_routine`**, **`save_rotation`**, every one writing only through `records.edit` |

### Credentials

`Credential` (in `slices/db`) is sealed: `pub trait Credential: sealed::Sealed`, with `sealed` visible only inside
`crate::slices`, so no adapter can implement it. Methods: `fn is_live(&self, r: &Reader<'_>, now_ms: i64) ->
Result<bool, StoreError>` (a web session also checks its expiry, as `require_session` does today) and
`fn id_scope(&self) -> String` (`web:<account_id>`, `device:<id>`, `mcp:<token_id>`, and for `SessionHash`, which
only checks a pairing code and never writes, `web-session:<first 16 hex of the hash>`; plan 2 derives retry-safe
record ids from it). The implementations (`accounts::WebSession`, `accounts::SessionHash`, `devices::DeviceAuth`,
`mcp_access::McpAuth`) have private fields with getters and `pub(in crate::slices)` constructors: only their slice's
`authenticate` makes one. Tests build them through seams.

### Dependency rules

Arrows point down only. A slice may use the kernel modules and the slices listed for it, through their `mod.rs`
items only:

```
adapters:  api ──► every slice          mcp (plan 2) ──► mcp_access, training, stats
slices:    training ──► records, stats, db   stats ──► records, db
           home_assistant ──► records, accounts, sounds, db
           devices ──► accounts, streams, db
           accounts ──► streams, db
           mcp_access ──► accounts, db
           records ──► db      pictures ──► db      streams ──► db      sounds ──► (none)
           db ──► (none)
kernel:    names no slice and no adapter
```

`stats ──► db` and `training ──► db`: their entry points answer `StoreError`, the shared error type (and
`training`'s commands take a `&dyn Credential`). `home_assistant ──► sounds`: SEND TEST
checks the sound's name with `sounds::sound_name`, a pure check. Both point down (plan 1's ledger, accepted by the
code review).

`records` does not depend on `accounts` or `mcp_access`: a write takes a `&dyn Credential`, so the owner of the
credential decides whether it is still live, inside the records lock.

The MCP adapter's reach is fixed by the compiler: `mcp::routes(state: McpState) -> Router` calls `.with_state(state)`
inside `src/mcp/` (its own `post`, `GET`/`DELETE` 405 and method-not-allowed fallback in the API's error shape, its
own 64 KiB body limit), and `api::router` mounts it with `.route_service("/mcp", mcp::routes(state))` before the
`server_time` layer, so `/mcp` replies carry `x-server-time-ms` like every route (a `Router<()>` cannot be
`merge`d into a `Router<AppState>`). `McpState { access, training, stats }` is built in
`api/mod.rs`; nothing in `src/mcp/` can name `AppState` or extract it.

`server/tests/slice_boundaries.rs` reads every `.rs` file under `server/src/` and the migrations, and fails on:

1. a reference `crate::slices::<b>` from slice or adapter `a` that the graph does not allow (outside `src/slices/`,
   `super::slices::` and `super::super::slices::` count as `crate::slices::`; in a slice's `mod.rs`,
   `super::<slice>` does);
2. a grouped slice import (`crate::slices::{…}`, `crate::slices::*`, `crate::{…slices…}`), an alias
   (`crate::slices as`, `crate::slices::<x> as`, `use crate as`, `use crate::{self as …}`, `extern crate self as`),
   a bare `use crate::slices;`, a `pub use crate::slices::` inside a slice (no laundering an edge), or a `super::super`
   inside `slices/`;
3. a table name inside a string literal (raw strings included, whitespace normalised) after `FROM`, `INTO`,
   `UPDATE`, `JOIN`, `TABLE`, `EXISTS` in any file but its owner's `store.rs` (`meta` → `slices/db/`; `records` →
   `records`; `accounts`, `web_sessions` → `accounts`; `devices` → `devices`; `pictures` → `pictures`;
   `ha_options` → `home_assistant`; `mcp_tokens` → `mcp_access`). The one exception, noted beside it in the test:
   `slices/db/backup.rs` may read every table and writes none (`SELECT` only; its digest builds its SQL from
   `sqlite_schema`, and its own `DELETE FROM meta` on a copy names `db`'s own table). A table added later gets its
   bookkeeping columns into `BOOKKEEPING_COLUMNS` in the same task (plan 2: `mcp_tokens.last_used_ms`). The downgrade
   (plan 2) names no table in Rust: it runs `migrations/0003_mcp_tokens.down.sql` through `include_str!`. The keywords
   and table names match in any case, as SQLite reads them (the keyword followed by whitespace, the table name by a
   non-identifier character; one leading quote `"`, `` ` `` or `[` and a `main.` or `temp.` schema are skipped), so
   `"select x from devices"` and `FROM "devices"` fail while `"updated_at_ms"` or `"create_entry"` is not SQL. A keyword
   in lower or mixed case counts only in a literal that is SQL by rule 4, so `"sets come from records"` stays prose;
4. SQL in a string literal outside `slices/db/**` and `slices/*/store.rs`: a literal that starts (after whitespace)
   with an upper-case statement keyword (`SELECT`, `INSERT`, `UPDATE`, `DELETE`, `REPLACE`, `WITH`, `CREATE`, `DROP`,
   `ALTER`, `PRAGMA`, `VACUUM`, `BEGIN`, `COMMIT`, `ROLLBACK`, `SAVEPOINT`, `RELEASE`) followed by whitespace or the
   literal's end, or with a statement's shape in any case (`select … from`, `insert into`, `insert or`,
   `replace into`, `update <x> set`, `delete from`, `create|drop|alter table|index|trigger|view`, `with <x> as (…`
   then a statement, and with SQL around it: `begin [deferred|immediate|exclusive] [transaction]`, `commit`/`end
   [transaction]`, `rollback [transaction] [to [savepoint] <name>]`, `savepoint <name>`, `release [savepoint] <name>`
   each alone, `pragma <name>` then the end, `=` or `(`, `vacuum` alone or `vacuum into`; a `select` list of one item
   or with `*`, `,` or `(`; `update <x> set` with an `=`), so `"Update the list"`, `"update a set by hiding it"`,
   `"Select an exercise from the list"`, `"End of the list"` and `"Begin a session"` stay prose; and `rusqlite`
   named outside those files (so `lock().execute(…)` in a slice's `mod.rs` fails too);
5. `pub mod store` or `pub mod model` in a slice's `mod.rs`, or a `pub use store::<function>` there (a type such as
   `pub use store::DeviceRow` is fine);
6. `seams` named anywhere in `server/src/` outside the slice that defines it;
7. a table in `migrations/` with no owner in the test's map;
8. `crate::api`, `crate::mcp`, `crate::config` or `AppState` named in `src/mcp/` (`crate::mcp` aside) or in any
   slice, and any slice or adapter named in the kernel (`src/lib.rs`, which declares the modules, is exempt);
   outside `src/slices/`, `super::api`, `super::mcp`, `super::config` and `super::slices` count too.

Comments and doc comments are stripped before rules 1, 2 and 8; rules 3 and 4 read only string literals. Each rule
has its own passing and failing text fixture, as `server/web/scripts/check-layers.test.ts` does for the web app.

### Test seams

Integration tests are another crate: they see only `pub` items. Some tests need what no adapter may do (insert a
record version by the conflict rule alone, delete `meta.db_id`, remove an account mid-request, build a credential).
Each slice that needs it has `pub mod seams` with exactly those helpers. Rule 6 keeps `src/` from using them. Tests that
need more move into the slice as unit tests.

## Locking and transactions

- One `Mutex<Connection>` in `db::Store`. `Store::lock()` is `pub(in crate::slices)`: adapters cannot take it
  (compile error). The guard is not `Send`, so a guard held across an `.await` in a handler does not compile (R29).
- **No second lock on one thread.** `lock()` keeps a thread-local list of the stores (their addresses) this thread
  holds and panics with "store lock taken twice on one thread" when it already holds this one; the guard removes it
  on drop. Two different stores on one thread (a test with two databases) pass. An `edit` plan or a `Credential::is_live` runs
  under the lock and gets only a `Reader`/`RecordsView`: calling an entry point from there panics in the first test
  that does it, never deadlocks in production.
- **Lock order, everywhere** (also written at the top of `slices/db/mod.rs`): Home Assistant's `pending` login slot →
  the store → one of {the stream hub, the pairing code, Home Assistant's session-file lock}. Nothing takes the store
  while holding one of the last three; nothing takes two of the last three at once.
- A poisoned lock is recovered (`unwrap_or_else(|e| e.into_inner())`), as today.
- A write entry point: pure shape checks first (no lock; fault order as `protocol/README.md` says); then `lock()`,
  `transaction()`, `credential.is_live(&reader, now)` (401 when not), checks against what is stored, the conflict
  rule, the writes, `commit()`; then, still under the lock, the changes channel is told the new `max_change_no`
  (`records` only), so change numbers are told in order; then the lock is released.
- The changes channel moves from `StoreGuard::drop` into `records`. A write that stored nothing tells nothing.
- Read entry points take the lock once per call (one consistent view).
- Argon2 stays off the lock (`accounts`): hash first, then lock and check again (as today).
- `records.edit(who, plan)`: `plan: FnOnce(&RecordsView) -> Result<Vec<WebWrite>, Refusal>` reads through
  `RecordsView` (`get`, `all_of_kind`, both `PulledRecord`) inside the transaction and returns the versions to
  write. They then go through the web-write path (shape checks with the same codes and indexes, repeat, stale,
  `kind_mismatch`, `logged_record`, plan 2's content rules, the server's writer and time `max(now, stored + 1)`).
  `write_web` is `edit(who, |_| Ok(writes))` after the same shape checks: one path for every server-authored version.

## Content rules of the records owner (plan 2)

`slices/records/model.rs` `check_content(kind, data, stored: Option<&Value>) -> Result<(), ContentFault>`, run by
`edit` for every web and MCP write (never for a board push, Q6). A top-level key whose value equals the stored
version's is not checked, so a record stored before the rules (by the board or the seed) stays editable; a rule
between two keys (`primary`/`secondary`, `items`/`variants`) runs when either of them changed. An absent key is not
checked, as today: the web and the board may leave any key out.

- Every kind, every string at any depth under a checked key: no control character (`char::is_control`), except
  `\n` in an exercise's `how` and in the `note` of an exercise or a routine (both are text areas on the web; the
  board takes the note as text, shows it as a paragraph in the how-to layer and as one line on the edit row:
  `exercise_record.cpp`, `how_to_layer.cpp`, `exercise_edit_page.cpp` `to_one_line`). In an `exercise` or a
  `routine` also no invisible character (U+200B, U+200E, U+200F, U+202A–202E, U+2066–2069, U+2028, U+2029, U+FEFF;
  the joiners U+200C and U+200D stay; plan 2 review finding 2); other kinds carry Home Assistant's names. The web
  turns a tab or line break in a one-line field into a space and drops the other refused characters before it sends
  (finding 1).
- `exercise`: `name` text 1–40 bytes, no white space at either end (MCP trims it, as the web does; finding 3); `short` null or ≤ 5 characters; `note` ≤ 160 bytes; `how` as today (`bad_how`);
  `primary` null or a muscle group key; `secondary` distinct keys without `primary`; `equipment` one of the four;
  `dumbbells` null or 1–10; `weight_g` 0–500000; `sets` 1–10; `reps` 1–100; `rest_s` 0–600; `picture_upload`,
  `handle_id` null or 32 hex.
- `routine`: `name` as an exercise's; `short` null or ≤ 5 characters; `type` 1–32 bytes (a user may add one, GLOSSARY
  "Routine type"); `note` ≤ 160 bytes; `items` ≤ 50, each `{exercise_id: 32 hex, sets 1–10, reps 1–100, rest_s
  0–600, …}` or `{variant_block: true}`, at most one block; `variants` ≤ 9 lists of ≤ 50 exercise items, only with a
  block.
- `rotation`: `routine_ids` ≤ 20 distinct 32-hex ids.
- Faults: 422 `invalid_record` with `detail` `bad_text` (a control character) or `bad_value` (a field outside its
  rule), its `index`, and a new key `field` naming the top-level key. Checked under the records lock against the
  stored version, after every shape check of the batch and before `stale` (plan 2 Task 4 ruling: the rules need the
  stored version, the shape checks run before the lock). In a two-key rule the fault names the key that changed
  (`primary`, `items` first when both did). Item `sets`, `reps`, `rest_s` are checked when present; a variant block
  with no variants passes (the board and web write none, the board reads it). The limits are the web editors' (`exerciseDraft.ts`, `routineDraft.ts`), confirmed against the
  board's codecs in the task; every seed record passes them (a test).

## MCP endpoint (plan 2)

### Transport: one stateless endpoint for both eras

Revision **2026-07-28** (modelcontextprotocol.io, read 2026-12-29) is the current one: no `initialize`, no `ping`,
per-request `_meta`, mandatory `server/discover`, mirrored headers. Clients still speaking 2025-11-25 or 2025-06-18
open with `initialize`. `POST /mcp` serves both, decided per request (the spec's "dual-era server"):

- **Modern** when `params._meta["io.modelcontextprotocol/protocolVersion"]` is present:
  - Headers: `MCP-Protocol-Version` equal to that version, `Mcp-Method` equal to `method`, and for `tools/call`
    `Mcp-Name` equal to `params.name` (after decoding the `=?base64?…?=` form, with a small decoder in `rpc.rs`; no
    crate). Missing or different: `400`, JSON-RPC `-32020` (HeaderMismatch).
  - `_meta` lacks another key the 2026-07-28 revision requires (read 2026-12-29, "Per-request protocol fields": the
    required keys are `io.modelcontextprotocol/protocolVersion` and `io.modelcontextprotocol/clientCapabilities`;
    `clientInfo` and `logLevel` are optional), or one of them is not of its type (a string, an object): `400`,
    JSON-RPC `-32602` (Invalid params), as the revision says for a malformed request. A header value with a control
    character or a broken `=?base64?…?=` form is a mismatch (`-32020`).
  - A version other than `2026-07-28`: `400`, `-32022`, `data: {"supported": ["2026-07-28", "2025-11-25",
    "2025-06-18"], "requested": <v>}`.
  - Methods `server/discover`, `tools/list`, `tools/call`; anything else (`ping`, `initialize`, `resources/list` …):
    `404`, `-32601`.
  - Every result has `"resultType": "complete"` and `_meta: {"io.modelcontextprotocol/serverInfo": {"name":
    "sibyl-workoutd", "version": <crate version>}}`; `server/discover` and `tools/list` add `"ttlMs": 3600000,
    "cacheScope": "private"`. `server/discover`: `supportedVersions` (the three), `capabilities: {"tools": {}}`,
    `instructions` (below).
- **Legacy** otherwise:
  - `initialize`: answers `params.protocolVersion` when it is `2025-11-25` or `2025-06-18`, else `2025-11-25`;
    `capabilities: {"tools": {"listChanged": false}}`, `serverInfo`, `instructions`. No header needed on it.
  - Every other legacy request needs `MCP-Protocol-Version` `2025-11-25` or `2025-06-18`; missing or other is `400`
    with `-32022` and the same `data` (so a dual-era client learns the modern version too). This departs on purpose
    from both legacy revisions' "SHOULD assume 2025-03-26" when the header is missing: 2025-03-26 is not served.
    A legacy notification (`notifications/initialized`) gets `202` whatever its header.
  - Methods `notifications/initialized` (202), `ping` (`{}`), `tools/list`, `tools/call`; another method is HTTP 200
    with `-32601`. No `Mcp-Session-Id` is ever sent.
- **Both eras:**
  - Order of checks: `Origin` present → `403` (body a JSON-RPC error without `id`); bearer → `401` with
    `WWW-Authenticate: Bearer` and the API's error body (scheme matched case-insensitively, RFC 9110); a body not sent
    as JSON → `415 not_json`; over 64 KiB → `413 too_large`; not JSON → `400`, `-32700`, `id` null; an array, `id`
    null, a missing `"jsonrpc": "2.0"`, or `params` present and not an object → `400`, `-32600`; then the era rules.
  - A notification gets `202`, no body. `GET` and `DELETE /mcp` → `405`. `server/discover` and `initialize` also need
    the token.
  - `tools/call` with an unknown tool: `-32602` (HTTP 200). Arguments that don't fit the tool's schema, and every
    refusal of an owner, are a tool result with `isError: true` and `structuredContent: {"error": <code>, "detail":
    <text>}` (the text content the same JSON), so the assistant can correct itself. A success has `structuredContent`
    and the same JSON as one text item.
  - `tools/list` returns the tools in one fixed order, each with `annotations` (below).
  - `instructions`: "Ids are 32 hex characters. Weights are grams. Read a record before you change it and pass its
    change_no as base_change_no. Make a request_id that is unique for every new set, exercise or routine (for example
    the date, the time and the exercise), and send the same one again only when you retry the same call within 15
    minutes. A session starts with its first logged set and ends two hours after its last; there
    is no start or end."
- `GET /.well-known/<anything>` answers JSON `404 not_found` (one exception to R32's "every non-`/api` GET serves the
  web page"), so a client's OAuth discovery after a `401` gets a plain "not found" instead of the web page's HTML.

Decision: **hand-rolled JSON-RPC, no `rmcp`.** About 15 methods and error cases, JSON replies only; no crate, so
`server/tools/vendor.sh` and the offline Docker build are untouched; auth, limits and errors stay the server's own,
tested with the same `tower::oneshot` harness as every route, one test per edge case. Revisit if SSE or input
requests are ever needed.

### Access: the MCP token

- Format `sibyl_mcp_` + 64 lowercase hex (32 random bytes). Device and "either" routes accept only 64 hex
  (`is_token`), so an MCP token sent there is `401`; `/mcp` accepts only this form. Stored as SHA-256 of the whole
  string, looked up through a UNIQUE index (no constant-time compare needed); shown once.
- Table `mcp_tokens (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, account_id INTEGER NOT NULL REFERENCES
  accounts(id) ON DELETE CASCADE, account_stamp TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE, created_at_ms INTEGER
  NOT NULL, last_used_ms INTEGER, revoked_at_ms INTEGER)`, migration `0003_mcp_tokens.sql`, `SCHEMA_VERSION` 3.
  Removed tokens keep their row; the list shows only live ones.
- **A token belongs to the account that made it** (security review, 2026-12-29): `account_id` is that account and
  `account_stamp` its password stamp then (`accounts::account_stamp`: the first 32 hex of the SHA-256 of the stored
  password hash). A token is live only while it is not removed, its account exists and the stamp still matches, checked
  in `authenticate`, `is_live` and the list, so it holds with foreign keys off (the server turns them on) or an account
  id given again. Removing the account removes its tokens (cascade); a password change ends them, as it ends the
  account's other web sessions. An ended token does not count against the 20. The list shows `created_by` (the user
  name); any web session may remove any token, as with devices. The remove-account confirm in Settings says the
  account's MCP tokens stop working.
- **A credential is its exact token** (security review, 2026-12-29): `McpAuth` holds the token's id and hash, and
  `is_live` looks the row up by hash and needs the same id, so a row that goes (with its account) and an id given to
  another token never make an old credential live. `AUTOINCREMENT` keeps ids, and so `mcp:<id>` scopes and the record
  ids derived from them, from ever repeating. The down file also clears the table's `sqlite_sequence` row.
- Name: 1–64 characters after trimming, no control characters; else `422 bad_name`. Not the name of a live token
  (exactly, after trimming; UX review 2026-12-29: two rows of one name can't be told apart): `409 name_taken`. At most
  20 live: `409 too_many_tokens`.
- Routes (web session only; a device or MCP token is `401`); documented as rows of `protocol/README.md` "Endpoints":

  | Endpoint | Request → reply | Errors |
  | --- | --- | --- |
  | `GET /api/v1/mcp-tokens` | → `{"tokens":[{"id","name","created_by","created_at_ms","last_used_ms"}]}` (live, oldest first) | |
  | `POST /api/v1/mcp-tokens` | `{"name"}`, body ≤ 4 KiB → 201 `{"id","name","token","created_at_ms"}`, `Cache-Control: no-store` | 422 `bad_name`; 409 `name_taken`; 409 `too_many_tokens` |
  | `DELETE /api/v1/mcp-tokens/{id}` | → 204 (also when already removed) | 404 `not_found` |

- `/mcp` itself is documented in its own section "MCP endpoint" of `protocol/README.md`, not as Endpoints rows (its
  `GET` and `DELETE` are 405 by design, which the contract guard would refuse).
- `McpAuth` is a `Credential`: every MCP write checks it again inside the records lock, so a token removed while a
  call waits writes nothing.

### Tools

Every record a tool returns carries its `id` and `change_no`; every write that changes a stored record takes
`base_change_no` (0 for a new one). Weights in grams, days `YYYY-MM-DD`, times Unix ms. In this order in `tools/list`:

| Tool | Input | Output | Owner called | Annotations |
| --- | --- | --- | --- | --- |
| `list_exercises` | `include_hidden?` (false) | `{"exercises":[{id, change_no, hidden, name, short, primary, secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how}]}` by name | `training.exercises` | read only |
| `list_routines` | `include_hidden?` | `{"routines":[{id, change_no, hidden, name, short, type, note, items:[{exercise_id, exercise_name, sets, reps, rest_s} \| {variant_block:true}], variants:[[…]]}], "rotation":{id, change_no, routine_ids}}` | `training.routines` | read only |
| `list_sessions` | `from_day?`, `to_day?`, `limit?` (1–100, 20) | `{"sessions":[{id, change_no, hidden, day, started_at_ms, routine_id, routine_name, variant, set_count, running}]}` newest first | `training.sessions` | read only |
| `get_session` | `session_id` | `{"session":{…as above}, "sets":[{id, change_no, hidden, exercise_id, exercise_name, set_no, weight_g, reps, logged_at_ms, corrects}]}` by `logged_at_ms` | `training.session` | read only |
| `get_settings` | none | `{"settings":{change_no, weekly_target, remind_after_days, heads_up_days, session_gap_min, rest_alarm, rest_alarm_stop_s}}` (read as the web reads them) | `training.settings` | read only |
| `get_stats` | `view` (`training_days`, `muscle_groups`, `exercises`, `exercise`), `range?`, `today?`, `exercise_id?` | the matching `/api/v1/stats/*` reply | `stats.*` | read only |
| `log_set` | `request_id`, `exercise_id`, `weight_g` (0–500000), `reps` (0–100), `day?`, `routine_id?`, `variant?` | `{"session_id","set_id","set_no","started_session","repeated","change_no"}` | `training.log_set` → `records.edit` | idempotent, not destructive |
| `correct_set` | `request_id`, `set_id`, `base_change_no`, `weight_g`, `reps` | `{"hidden_set_id","set_id","repeated","change_no"}` | `training.correct_set` → `records.edit` | idempotent, not destructive |
| `set_hidden` | `kind` (`exercise`, `routine`, `session`, `set`), `id`, `hidden`, `base_change_no` | `{"id","hidden","change_no"}` | `training.set_hidden` → `records.edit` | idempotent, not destructive |
| `save_exercise` | `id?` or `request_id` (one of them), `base_change_no`, any of `name, short, primary, secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how` | `{"id","repeated","change_no"}` | `training.save_exercise` → `records.edit` | idempotent, not destructive |
| `save_routine` | `id?` or `request_id`, `base_change_no`, any of `name, short, type, note, items, variants` | `{"id","repeated","change_no"}` | `training.save_routine` → `records.edit` | idempotent, not destructive |
| `save_rotation` | `routine_ids`, `base_change_no` | `{"id","change_no"}` | `training.save_rotation` → `records.edit` | idempotent, not destructive |

"Read only" is `readOnlyHint: true`; the writes have `readOnlyHint: false`, `destructiveHint: false`,
`idempotentHint: true`. Every input schema has `additionalProperties: false`.

**Retry-safe creates.** `request_id` is 1–64 characters of `[A-Za-z0-9_-]`. A record a call creates gets the id
`sha256("<tool>/<what>\n" + who.id_scope() + "\n" + request_id)[..32]` (`log_set/set`, `log_set/session`,
`correct_set/set`, `save_exercise/exercise`, `save_routine/routine`). The plan first reads that id. When it is stored,
the call is a repeat only if the stored record matches it (`log_set`: `exercise_id`, `weight_g`, `reps`;
`correct_set`: `corrects` is the given `set_id` and the numbers are the same; `save_*`: every given field equals the
stored one) and the call comes within `RETRY_WINDOW_MS` = 15 min of the stored record's `changed_at_ms`: then it
answers with the stored record and `repeated: true` and writes nothing. Otherwise it fails with `request_id_used`
("this request_id already made <id> at <time>; send a new one"), so a request id reused next week never swallows a
new set. A retried call after a lost reply or a broken stream therefore stores once, as the web's client-made ids do.

The rules `training` adds (the records owner's content rules apply after them, to every write):

- **`log_set`**: the exercise is a stored, shown, readable exercise (`stats` "readable" rule); `routine_id` names a
  stored routine, `variant` (1-based) one of its variants. It joins the running session (GLOSSARY "Running session":
  the session of the newest counted set while that set is younger than `session_gap_min`, default 120) when that
  session's `routine_id` equals the given one, an absent `routine_id` matching a session without a routine (as the
  web's `planLogSet`). Joining: `variant` is ignored and the session's is returned; a given `day` other than the
  session's is `bad_day` ("the running session is of <day>"). Starting: `day` is required (`bad_day` when absent),
  a date within one day of the server's UTC date (Q5); the new `session` record has `routine_id`, `variant`,
  `started_at_ms` = now, `day`, in the same edit as the set. The set: `session_id`, `exercise_id`, `set_no` = that
  exercise's shown sets in the session + 1, `weight_g`, `reps`, `logged_at_ms` = now. The plan runs inside the
  records lock, so two `log_set` calls at once never start two sessions. Test cases ported from
  `server/web/src/model/session.test.ts` and `summary.test.ts`.
- **`correct_set`**: the stored set is shown; it is hidden, and the new set is the old set's stored `data` with
  `weight_g`, `reps` and `corrects` (= the old id) replaced, every other key kept (as the web's `correction()`), in
  one edit (W41).
- **`set_hidden`**: only those four kinds; the stored record is of that kind. Hidden is reversible; records are never
  removed (R7).
- **`save_exercise`**, **`save_routine`**: patch semantics: given fields replace, the rest (unknown keys included)
  stay as stored; an item of a routine keeps its unknown keys when the item at that place names the same exercise. A
  new exercise needs `name`, `primary`, `equipment` (`missing_field`); defaults `secondary` `[]`, `weight_g` 0,
  `sets` 3, `reps` 10, `rest_s` 90, `note` `""`, and null `how`, `short`, `dumbbells`, `picture`, `picture_upload`,
  `handle_id`. Items name stored exercises (`bad_exercise`); empty variants are dropped (the web's
  `dropEmptyVariants`).
- **`save_rotation`**: the record `rotation` `main` (seed id); `routine_ids` name stored routines (`bad_routine`).

### Security notes

- `/mcp` refuses any request that carries `Origin` (403). No browser has a reason to call it; the real protection
  against a web page is the bearer-only rule (no cookie is ever read, and a cross-site `Authorization` header needs a
  preflight that no CORS header answers). Origin-equals-Host would not stop DNS rebinding (both are the attacker's
  name then), so it is not used here.
- Plain HTTP on the LAN, like the device token: for use away from home, Tailscale.
- Logged per call: `mcp: <method or tool> by token <id>: ok|<code>`; never arguments, never the token.
- Body ≤ 64 KiB; list arguments capped (`limit` ≤ 100, `routine_ids` ≤ 20, `items` ≤ 50, variants ≤ 9); every edit is
  a few records, inside the records batch limit (100).
- An assistant can hide many records; hidden is reversible and the token removable at once. No bulk tool.
- The token routes' JSON body refuses a cross-site form (`text/plain` → 415), as every JSON route does.

### Settings UI (plan 2)

Settings gets a card for MCP tokens beside DEVICES and ACCOUNTS: the live tokens (name, made, last used, REMOVE with
a confirm), and NEW TOKEN (a name, then the token shown once with COPY and the line that it shows only now). Words,
layout and states come from a mockup (`docs/mockups/project/WebSettings.dc.html`, `WebSettingsPhone.dc.html`) and a
caw-ux-review before it is built; new words go into `docs/GLOSSARY.md` ("MCP endpoint", "MCP token") and
`server/web/src/app/copy.ts`.

### Upgrade and rollback

- Before running any migration on a database that already has a schema (`0 < user_version < SCHEMA_VERSION`),
  `Store::open_for_server` writes a whole copy to `<data>/backup/workout-pre-v<N>-<YYYY-MM-DD>.db` (N the target
  version; 0600), written as `backup_once` writes (a stale `.tmp` removed, `VACUUM INTO` the `.tmp`, then renamed
  over), so a second upgrade on one day (after a test of the rollback) replaces it. That name is not a daily
  backup's, so `prune` never removes it and the daily skip never compares against it.
- Rollback without losing anything: `workoutd --downgrade-to 2` on the stopped container. It refuses unless the
  database is at version 3, then in one transaction runs `migrations/0003_mcp_tokens.down.sql` (`DROP TABLE
  mcp_tokens;` and its `sqlite_sequence` row, read with `include_str!`) and `PRAGMA user_version = 2`. Migration 3 only adds that table, so every
  record, set and account stays. The order, since compose runs one tag (`sibyl-workoutd:local`): stop;
  `docker compose -f server/compose.yaml run --rm --no-deps workoutd --downgrade-to 2` with the current image;
  `server/tools/docker-build.sh` at the older commit; `docker compose -f server/compose.yaml up -d`. Restoring a
  backup now replays the change log on the copy, so nothing written since is lost (superseded by
  `docs/superpowers/specs/2026-12-30-data-safety-design.md`, "Restore").

## Migration steps

Plan 1 (each step green, every commit compiles, merged alone before plan 2 starts): the contract guard; the boundary
test with a shrinking legacy list; `slices/db` with `StoreError`, `Day` to the kernel, the backup, the sealed
credential and the double-lock guard; `records`; `streams`; `accounts`; `devices`; `pictures`, `stats`, `sounds`;
`home_assistant`; `AppState` holds the slices and only slices reach the store; docs and the full merge check.

Plan 2: words and the MCP spec check; migration 3, `mcp_access`, the pre-migration copy and the downgrade; the token
routes; the records owner's content rules; `training`; the `/mcp` transport; the tools; docs and the smoke walk; the
mockup and its review; the Settings card; e2e; a real `claude mcp add` against a test server; the full merge check.

## Risks

- **A silent contract change in the move.** Plan 1 changes no HTTP assertion; the contract guard; the fixtures test;
  `smoke.sh` and the web e2e at the end.
- **Moving `ha/` (about 4,000 lines) hides edits.** One commit that moves and fixes paths (it compiles), then one
  commit per behaviour-neutral edit.
- **Tests that inject races lose their hooks.** Seams, or the test moves into the slice; each listed in its task.
- **A re-entrant lock deadlocks only in production.** The thread-local guard panics in the first test instead.
- **A reused request id swallows a set.** A repeat needs the same content within 15 minutes; else `request_id_used`.
- **The content rules refuse a web save that used to pass.** Only changed keys are checked; the limits are the web
  editors'; the seed passes; the web e2e saves every page once.
- **MCP spec drift.** Both eras are served; plan 2's first task reads the spec again and records any change.
- **Which clients connect** (Q1). Plan 2 ends with a real Claude Code run against a test server (a one-off
  `claude -p --strict-mcp-config`, so no `claude mcp add` into the owner's config; `docs/features/mcp.md`).

## Review findings (2026-12-29 expert review) and what was done

| # | Finding | Done |
| --- | --- | --- |
| 1 | Rollback by restore loses sets | Fixed: "Upgrade and rollback" (pre-migration copy, `--downgrade-to 2`); plan 2 Task 2 |
| 2 | Transport targets a replaced revision | Fixed: dual-era transport, 2026-07-28 modern; plan 2 Tasks 1, 7 |
| 3 | MCP can reach `AppState` | Fixed: `mcp::routes(McpState) -> Router` with its own state; boundary rule 8 |
| 4 | `ha_status` hands over HA calls | Fixed: tool and edge cut |
| 5 | MCP creates not idempotent | Fixed: `request_id`, derived ids, `repeated` |
| 6 | Content checks outside the owner | Fixed: "Content rules of the records owner", web and MCP; board push per Q6 |
| 7 | Re-entrant lock, lock order | Fixed: thread-local guard, full order |
| 8 | `is_live` has no clock | Fixed: `is_live(r, now_ms)` |
| 9 | Credentials forgeable | Fixed: sealed trait, private fields, slice-only constructors |
| 10 | Boundary test weak | Fixed: rules 2–4 and 8 rewritten (string literals, SQL files, aliases, re-exports) |
| 11 | `error.rs` names `rusqlite` | Fixed: `StoreError` to `slices/db`, `ApiError` to `api/`, in plan 1 Task 3 |
| 12 | `db` would need `stats::Day` | Fixed: `Day` to `src/day.rs` in plan 1 Task 3 |
| 13 | Records without `change_no`; signatures disagree | Fixed: `all_of_kinds` gives `PulledRecord`; one set of signatures (this table = the plans) |
| 14 | No real-client check; `/.well-known` serves HTML | Fixed: JSON 404 for `/.well-known/*`; plan 2 Task 13 manual `claude mcp add` |
| 15 | Origin = Host is no rebinding defence | Fixed: any `Origin` refused; reasoning corrected; e2e uses Playwright's `request` |
| 16 | Versions and JSON-RPC edge cases | Fixed: 2025-03-26 dropped, header rules, `id` null, `jsonrpc`, `params`, statuses |
| 17 | `log_set` joining unspecified | Fixed: day, variant and routine rules when joining |
| 18 | `correct_set` drops keys | Fixed: keeps the old set's `data` |
| 19 | G2 vs push, `put_ha_options` | Fixed: exception written in G2. The optional device re-check is dismissed: it would change the board's contract, and plan 1 changes none |
| 20 | A move-only commit won't compile | Fixed: every commit passes `cargo test --locked --no-run` |
| 21 | Hardening | Fixed: `no-store`, 64 KiB, case-insensitive `Bearer`, the `text/plain` test |
| 22 | Tool metadata | Fixed: annotations, fixed order |
| 23 | Contract guard vs `/mcp`; Review Focus | Fixed: `/mcp` in its own README section; both Review Focus lists extended |
| R1 | Reused `request_id` silently logs nothing | Fixed: a repeat needs matching content within `RETRY_WINDOW_MS` (15 min), else `request_id_used`; instructions ask for unique ids; plan 2 Tasks 5, 6 |
| R2 | `\n` refused in multi-line notes | Fixed: `\n` allowed in exercise and routine `note`; the board codec was checked (it takes the note as text, a paragraph in the how-to layer, one line on the edit row) |
| R3 | Downgrade SQL in `slices/db` breaks rule 3 | Fixed: `migrations/0003_mcp_tokens.down.sql` through `include_str!`; no table name in a Rust string |
| R4 | Cross-field rules and absent keys | Fixed: a two-key rule runs when either key changed; an absent key is not checked; tests |
| R5 | Double-lock guard per thread, not per store | Fixed: a per-thread list of held stores; two stores on one thread pass |
| R6 | Rule 4 keyword matching; rule 8 reach | Fixed: upper-case keyword plus whitespace (rules 3 and 4); rule 8 adds `crate::config`, `crate::mcp`; `src/lib.rs` exempt; `"updated_at_ms"` fixture |
| R7 | Legacy notifications, the 2025-03-26 departure, required `_meta` | Fixed: legacy notifications 202 whatever the header; the departure written down; missing required `_meta` keys are 400 (Task 1 reads the schema) |
| R8 | Pre-migration copy on a second upgrade; rollback order | Fixed: written via `.tmp` and rename; test; the stop, downgrade, rebuild, up order written |
| R9 | Task 13 writes the owner's Claude Code config | Fixed: a one-off `claude -p --strict-mcp-config --mcp-config <temp file>` run; no `mcp add`, `list` or `remove` |
| R10 | A `Router<()>` cannot be merged | Fixed: `.route_service("/mcp", mcp::routes(state))` before the `server_time` layer; 405s and body limit inside the MCP router |
| R11 | `SessionHash` has no `id_scope` | Fixed: `web-session:<first 16 hex of the hash>` (it never writes) |
