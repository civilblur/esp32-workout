# Server core + sync protocol Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The Rust server `workoutd` runs in one offline-built Docker container: it stores journal records in SQLite,
answers sync push/pull with the spec's conflict rule, pairs devices, logs web users in, enters the owner's seed data,
serves the stats data points, and serves a placeholder page; `protocol/` holds the contract and the JSON fixtures the
firmware will test against in plan 4.

**Architecture:** One crate `server/` (`workoutd`, lib + bin). `protocol.rs` holds the wire types and their
validation, `conflict.rs` the one comparison rule; `store/` owns SQLite (one connection behind a mutex, migrations by
`PRAGMA user_version`); `api/` maps HTTP to store calls; `stats/` loads the records and computes the series in Rust.
Tests are `cargo test` integration tests that drive the axum router in memory with a fixed clock; a container smoke
test runs the built image through the test queue.

**Tech Stack:** Rust 1.100.1 (edition 2024), axum 0.8, tokio 1, serde/serde_json 1, rusqlite 0.37 (bundled SQLite),
argon2 0.5, sha2 0.10, rand 0.9, rust-embed 8; Docker via Colima, images `rust:1-alpine` (RUST_VERSION 1.100.1) and
`alpine:3`, both already pulled; curl + jq for the smoke test.

**Spec:** `docs/superpowers/specs/2026-12-24-workout-app-design.md` ("Sync", "Server", "Graphs", "Settled after the
builder check": seed data, writers, web app access), `docs/REQUIREMENTS.md` (P1, E16, H1–H4, Y1–Y11, T1),
`docs/GLOSSARY.md` ("Data and sync"), `docs/OWNER-ROUTINE.md` (seed), `docs/mockups/STATS-AUDIT.md` (stats views),
`docs/RESUME.md` ("Toolchain": the offline Docker build).

**Plan series:** 1 firmware base (done) → **2 server core + protocol (this)** → 3a firmware look / 3b firmware domain →
4 firmware sync + pairing → 5 web app → 6 Home Assistant. Plan 3b's journal and seed must follow this plan's
`protocol/README.md` and `protocol/seed.json` (the contract lives here; the firmware adopts it).

**Setup (controller, before Task 1):** `git -C /Users/caw/git/esp32-workout worktree add -b server-core
/Users/caw/git/esp32-workout-server main`. Every path below is relative to that worktree; every cargo command runs in
`/Users/caw/git/esp32-workout-server/server`.

## Global Constraints

- `/Users/caw/git/esp32-commute-simple` (S) and `/Users/caw/git/esp32-music-display` (M) are read only: never write,
  build or run anything there.
- Never open a browser (no `open <url>`, Chrome, Safari, devtools, Playwright). Only the controller may look at a page,
  and only in Orca's built-in browser via the `orca` CLI; subagents never open any browser. Check pages with `curl`.
- Never touch a serial port or the firmware build. This plan changes nothing under `firmware/`.
- Never commit secrets: no token, password, pairing code or cookie from the owner in a file, test or log. Test
  passwords are obvious fakes (`secret1`). The server never logs a token, password, pairing code or cookie.
- Toolchain: host `rustc 1.100.1` / `cargo 1.100.1` (Homebrew; there is no rustup). `Cargo.toml` has
  `rust-version = "1.100"`, `edition = "2024"`. All cargo commands use `--locked`; `Cargo.lock` is committed.
- Offline build: the Docker build never touches the network: `server/tools/vendor.sh` vendors the crates on the Mac,
  `docker build --network=none`, `cargo build --release --offline --locked` in the Dockerfile, base images are never
  pulled (`rust:1-alpine`, `alpine:3` are local). Adding a dependency means rerunning `tools/vendor.sh` on the Mac.
- Dependencies are exactly those in Task 1's `Cargo.toml`; no new crate without a ruling in this plan.
- Heavy runs (any `docker build`, the smoke test) go through the shared test queue, one at a time:
  `~/.claude/skills/caw-orchestrator/scripts/test-queue`. `cargo test` runs directly.
- The container smoke test uses container `workoutd-smoke` on `127.0.0.1:18787`; never stop, remove or reuse any
  other container (`workout-probe`, `freshrss`, …) or port 8787 while testing.
- Terms: `exercise` in code (the owner says "workout"); new terms go into `docs/GLOSSARY.md` in the task that
  introduces them. JSON field names are `snake_case`; times are integer milliseconds since the Unix epoch, UTC, named
  `*_ms`; weights are integer grams, named `*_g`.
- Never lose a logged set (P1): nothing in the server deletes a record; a delete is the `hidden` flag. SQLite runs
  `journal_mode=WAL`, `synchronous=FULL`, `foreign_keys=ON`.
- Commits: one per task on `server-core` (Task 9 has two), message given in the task. The controller merges to `main` and pushes to
  `origin` after the final review (owner's working mode, `docs/OWNER-NOTES.md`).

## Review Focus

1. **A resent batch after a lost reply** (the device never saw `acked_seq`) stores nothing twice, bumps no change
   number, and acknowledges the same `acked_seq`; the ack is sent only after the commit (R42). Pinned by
   `resent_batch_after_lost_ack_changes_nothing` (Task 7), `identical_resend_is_kept_without_bump` and
   `two_versions_in_one_batch_apply_in_order` (Task 3).
2. **Clock skew:** a device whose clock runs a year ahead is stored as given (the server cannot know the truth) and
   the reply says so (`future: 1`, `server_time_ms`); an approximate time loses a tie to an exact one. Pinned by
   `future_dated_record_is_stored_and_flagged` (Task 7) and the `conflicts.json` cases (Task 2).
3. **Two devices** editing one record offline converge on the later change whichever arrives first, and each pulls
   the other's version but not its own. Pinned by `two_devices_converge_whatever_the_order` (Task 7).
4. **A huge or broken batch** (101 records, a body over 1 MiB, one bad record at index 57) is refused whole with the
   index named, and nothing of it is stored; exactly 100 records pass. Pinned by `oversized_or_broken_batch_stores_nothing`
   (Task 7).
5. **Paging while records change:** a pull in pages never skips a change, even when a record changes between pages
   or rows are excluded by `exclude_writer`. Pinned by `paging_never_skips_a_change` and
   `exclude_writer_still_advances_next` (Task 3).

## Rulings

Each: decision — why — cost if wrong. Numbered for reference from the tasks.

- **R1** `server/vendor/` is not committed; it is git-ignored and made by `server/tools/vendor.sh`
  (`cargo vendor --locked`, retried with `--offline` from `~/.cargo/registry` when the network is down). — Keeps ~100
  crates (SQLite sources, Windows crates) out of git. — A fresh machine with no network and no cargo cache cannot
  build the image; fix by committing vendor/.
- **R2** The source replacement lives only in the image (`server/docker/cargo-config.toml` copied to
  `.cargo/config.toml` inside the build stage); host `cargo test` uses the normal registry with `--locked`. — Host
  tests don't depend on vendor/. — None found.
- **R3** Toolchain pin: `rust-version = "1.100"` plus `server/tools/docker-build.sh` refusing an image whose
  `RUST_VERSION` is not `1.100.1`; no `rust-toolchain.toml` (no rustup here; mise shims would break on it). — Host and
  image compile with the same compiler. — A Homebrew upgrade moves the host; the build still works (MSRV holds).
- **R4** Docker build context is the repo root (`docker build -f server/Dockerfile .`) with
  `server/Dockerfile.dockerignore` letting only `server/` and `protocol/` in. — The binary embeds
  `protocol/seed.json`. — None.
- **R5** Record envelope (wire): `{"id","kind","changed_at_ms","approx","writer","seq","hidden","data"}`; `id` and
  `writer` are 32 lowercase hex characters (128 bits); `seq` is present on push, absent on pull; pulled records add
  `change_no`. All fields required on push. — One shape on both sides, strict so device bugs surface. — Plan 3b must
  write exactly this shape; drift is caught by the shared fixtures.
- **R6** Weights are integer grams (`weight_g: 8000`). — No float equality in top sets or sums; C++ stores int32. —
  None (2.1 tonnes fit).
- **R7** The delete flag `hidden` is in the envelope, not in `data`. — Stats and pulls filter without parsing data. —
  None.
- **R8** The server stores `data` as opaque JSON text and validates only the envelope; stats parse the fields they
  need leniently and skip a record that lacks them. Unknown kinds are stored. — Plans 3b/5 can add fields and kinds
  without a server change; a rejected record would stall the device's outbox forever. — A malformed set is invisible
  in stats (still stored, still synced back).
- **R9** Conflict rule, in order: later `changed_at_ms` wins; equal → exact beats approximate; equal → higher `writer`
  (string compare of lowercase hex = numeric) wins; all three equal → keep stored. Writers never write two versions
  of one record with the same `changed_at_ms` (the device bumps to `previous + 1`). — Spec rule plus a deterministic
  full tie. — A writer breaking the bump rule loses its second same-ms edit on the server.
- **R10** A batch is applied in one SQLite transaction after full validation: 1–100 records, body ≤ 1 MiB, `data`
  a JSON object ≤ 16 KiB serialized, every record's `writer` equals the batch's, `seq` > 0 and strictly increasing.
  More than 100 records or a bigger body → 413 `batch_too_large`; any other fault → 422 with `index`; nothing stored.
  The device should send ≤ 50 per batch. — All-or-nothing makes the ack a single number. — A device bug stalls its
  outbox (visible as an error; the data stays on the device, P1).
- **R11** The reply acknowledges `acked_seq` = the batch's highest `seq` (every record is handled: stored or lost the
  comparison), plus `stored`, `kept`, `future`, `server_time_ms`. — Spec "Sync". — None.
- **R12** Clock skew: records are stored with the time they carry; `future` counts records with
  `changed_at_ms > server now + 300000` (5 min) so the device can warn. The server never rewrites a time. — Both
  sides must apply the same rule to the same values. — A device a year ahead wins every conflict until its clock is
  fixed; plan 4 shows the warning.
- **R13** Server change numbers: `max(change_no) + 1` inside the write transaction; bumped only when any stored
  column (`kind`, `changed_at_ms`, `approx`, `writer`, `hidden`, `data`) changes. — Spec "bumped only when a row
  really changes"; one writer connection makes max+1 safe. — None.
- **R14** Pull: `GET /api/v1/changes?since=N&limit=L&exclude_writer=W`; `limit` 1–500, default 200; rows ordered by
  `change_no`; `next` = the last scanned `change_no` (excluded rows still advance it) or `since` when none;
  `more` = rows beyond this page exist. `exclude_writer` drops rows whose current version that writer wrote. — The
  device skips its own echoes but never a change. — None.
- **R15** `POST /api/v1/sync` takes only a device token. Web edits come in plan 5 through the same store function
  with the server writer (R16). — YAGNI. — None.
- **R16** The server has its own writer id, random, made when the database is created, kept in `meta`
  (`server_writer`). — Plan 5's web edits need one. — None.
- **R17** Seed data: `protocol/seed.json` is the single source for both sides. Ids are the first 32 hex characters of
  SHA-256 of `sibyl-seed/<kind>/<slug>`; `writer` all zeros (reserved: a push with it is refused), `changed_at_ms` 0,
  `approx` false, `hidden` false, no `seq`. The server enters it once per database (`meta.seeded = 1`). The device
  stores seed records as pulled records (never in its outbox). — Same ids and same versions on both sides, so they
  compare equal; any real edit wins. — None.
- **R18** Seed content (owner's routines; details not given by the owner are *my call*, all editable): equipment,
  `weight_g: 0` (the first set fixes the carried weight), `rest_s: 90`, sets × reps from the mockups, one variant block
  position per routine (Routine A at the end; Routine B after the shoulder press, as `RoutineEdit` draws it),
  `picture` = the built-in picture slug. Table in Task 4. — Mockup values where they exist. — The owner edits a value
  once.
- **R19** A `session` record carries `day` (`YYYY-MM-DD`, the writer's local date when it started, S8). The server
  needs no time zone. Stats take `today=YYYY-MM-DD` (default: the server's UTC date). — A training day is the start
  day in local time, which only the writer knows. — None.
- **R20** Stats load the `exercise`, `session`, `set` and `settings` records per request and compute in Rust (no SQL
  JSON). — Thousands of rows, milliseconds; easy to test. — Revisit past ~100k sets.
- **R21** Stats endpoints live under `/api/v1/stats/` (spec's `/graphs/<name>` renamed, glossary "Stats"). Ranges:
  `4w`, `12w` (default), `6m` = 26 weeks, `1y` = 52 weeks, `all` = from the week of the first training day. Weeks
  start Monday. A per-exercise series over 100 points is bucketed by calendar month (`"bucket": "month"`). — The
  spec's ~100-point cap for the device. — None.
- **R22** Stats counting: a set counts when it is not hidden, its `weight_g` and `reps` are integers, its session and
  exercise records exist (a hidden exercise still counts: history stays) and the session is visible. A session is
  visible when it is not hidden, or when it is hidden but one of its non-hidden sets has a `changed_at_ms` later than
  the session's (spec "Deletes"). Nobody rewrites the session. A best is a top set heavier than every earlier session's top set of that exercise (all
  history); the first session is not a best. — Matches `Stats.dc.html` (52.5 kg start, bests at 55, 57.5, 60). — None.
- **R23** Device auth: `Authorization: Bearer <64 hex>`, 32 random bytes; the server stores only its SHA-256.
  Web auth: cookie `sibyl_session=<64 hex>; HttpOnly; SameSite=Lax; Path=/; Max-Age=2592000`, no `Secure` (plain
  HTTP on the LAN, Y8), stored as SHA-256, fixed 30 days from login. — Spec "Web app access". — Add `Secure` when
  HTTPS arrives.
- **R24** Accounts: user name 1–32 characters `[a-z0-9_.-]`, stored lowercased (unique ignoring case); password 6–128
  characters, no other rule ("simple password", Y9); the name is lowercased first, then checked; both lengths count
  characters (`chars().count()`), not bytes. Argon2id with pinned parameters (R39), PHC string. Dev profile compiles
  `argon2` and `blake2` at `opt-level = 3` so tests stay fast. — None.
- **R25** Rate limits, in memory: 5 failed logins per user name within 15 minutes → 429 until the window ends (even
  with the right password); 5 wrong pairing attempts → the active code is void. — Spec "rate-limited"; a restart
  resets them, acceptable on a LAN. — None.
- **R26** Pairing code: 6 digits (`000000`–`999999`, leading zeros kept: `format!("{:06}",
  rand::rng().random_range(0..1_000_000))`), valid 10 minutes, single use, kept only in memory; a new code replaces
  the old. Tokens are `random_hex(32)`; `random_hex` fills bytes from `rand::rng()` (rand 0.9's ThreadRng, a CSPRNG
  seeded from the OS). — Short-lived; a hash of 6 digits protects nothing. — A server restart voids an
  open code; the owner makes a new one.
- **R27** CSRF: SameSite=Lax plus JSON bodies (axum's `Json` demands `Content-Type: application/json`, which a
  cross-site form cannot send). — None needed on a LAN app without third-party pages. — None.
- **R28** Errors are `{"error":"<snake_case code>","detail":"<text>"}` plus `"index"` for a bad record. 500s say
  `internal` and log the cause. — One shape for the device and the web app. — None.
- **R29** One `rusqlite::Connection` behind a `std::sync::Mutex`, called directly from handlers; the guard is never
  held across an `.await` (a held `std` guard makes the handler future `!Send` and axum refuses it); a poisoned lock
  is recovered with `into_inner()`. — Tiny load. — A slow stats query delays a sync by milliseconds.
- **R30** Migrations: `server/migrations/NNNN_*.sql`, embedded with `include_str!`, applied in order up to
  `PRAGMA user_version`; `0001_init.sql` holds the whole plan-2 schema. — No migration crate. — None.
- **R31** No mDNS advertisement in plan 2 (a container on Docker's bridge network cannot multicast); the device takes
  a typed address. Plan 4 revisits (host network or Avahi on the host). — None now.
- **R32** Web placeholder: `server/web/placeholder/index.html` embedded with rust-embed; `GET /` and every non-`/api`
  GET path serve it (SPA fallback); unknown `/api/...` → 404 JSON. Plan 5 points rust-embed at `web/dist/`. — None.
- **R33** Runtime: port 8787, data in `/data/workout.db`, env `WORKOUT_DATA_DIR` (default `/data`) and
  `WORKOUT_LISTEN` (default `0.0.0.0:8787`); image `sibyl-workoutd:local`, user uid 10001; compose volume
  `workout-data`. — The probe proved 8787. — None.
- **R34** Backup: on start and every 24 h, `VACUUM INTO <data>/backup/workout-YYYY-MM-DD.db` (UTC date), keeping the
  7 newest. — Spec "nightly copy". — None.
- **R35** No logging framework: `eprintln!` for start-up, backups and 500s. — One fewer dependency. — Add `tracing`
  later if needed.
- **R36** `PUT /api/v1/ha-options` takes a device token and a JSON object ≤ 256 KiB, stored whole (latest only);
  `GET` takes either auth. — Spec. — None.
- **R37** Settings: one `settings` record (seed id `e4e53ab7…`); stats read its `weekly_target` (default 2 when
  missing or not a positive integer). — None.
- **R38** `GET /api/v1/device` (device token → its id and name): plan 4's "am I still paired?" check and the
  device-auth route Task 6 tests against. — Cheap. — None.

Added by the plan review (2026-12-24):

- **R39** Argon2: `Argon2::new(Algorithm::Argon2id, Version::V0x13, Params::new(19_456, 2, 1, None).unwrap())`
  (19 MiB, 2 passes, 1 lane: OWASP's minimum and the crate's default today, pinned so a crate update cannot change
  it silently); salt = 16 bytes from `rand::rng()` through `SaltString::encode_b64`. Do **not** use
  `argon2::password_hash::rand_core::OsRng`: password-hash's `rand_core` 0.6 is built without its `getrandom`
  feature in this dependency set, so `OsRng` does not exist and the code does not compile. Verify with
  `Argon2::default().verify_password` against the parsed PHC (it reads the parameters from the string). A login for
  an unknown user name verifies the password against a dummy PHC made once (`std::sync::OnceLock`), so a wrong name
  and a wrong password take the same time as well as giving the same answer. — No user-name probing by timing;
  ~50 ms per login. — A weak or slow hash; parameters live in each PHC string, so raising them later needs no
  migration.
- **R40** Secrets are never compared as plain text in a way that leaks timing: device and web tokens are looked up
  by their SHA-256 (`WHERE token_hash = ?`, the token itself never reaches SQL), argon2's verify is constant-time,
  and the pairing code is compared with a constant-time fold (`len equal && bytes.zip().fold(0, |a,(x,y)| a | (x ^
  y)) == 0`). A bearer token that is not exactly 64 lowercase hex is refused (401) before any lookup. No `subtle`
  crate. — Hashed lookups make timing useless; no new dependency. — None measurable on a LAN with R25's limits.
- **R41** Extractor rejections use R28's shape: `server/src/api/extract.rs` (Task 1) defines `pub struct
  JsonBody<T>(pub T)` and `pub struct QueryParams<T>(pub T)`, implemented by hand (`impl<T: DeserializeOwned, S:
  Send + Sync> FromRequest<S>` / `FromRequestParts<S>`; axum's `macros` feature is off, and axum 0.8 traits are
  native `async fn`, no `async_trait`) around `axum::Json` / `axum::extract::Query`, mapping by `rejection.status()`:
  415 → `not_json`, 413 → `too_large`, 400 or 422 → `bad_json` (status kept), any Query rejection → 400 `bad_query`.
  Every handler uses them instead of `Json` / `Query`. `/sync` turns `too_large` into `batch_too_large` (R10). — One
  error shape for the device and the web app without a new crate. — Text/plain errors; harmless but inconsistent.
- **R42** `/sync` answers only after `apply_batch`'s transaction has committed (`synchronous=FULL`); a store error is
  a 500 that acknowledges nothing. — P1: an `acked_seq` lets the device drop its copy one day. — A lost set.
- **R43** `/sync` refuses a batch whose `writer` is the server's own (`meta.server_writer`, R16): 422 `bad_writer`,
  no `index`. — Two writers sharing an id break R9's same-ms rule and the device's echo skip. — None.
- **R44** Backups write `VACUUM INTO '<dir>/workout-<day>.db.tmp'` (a stale `.tmp` is removed first), then
  `std::fs::rename` it over `workout-<day>.db`; `prune` only considers names matching exactly
  `workout-YYYY-MM-DD.db` (so `-wal`, `-shm`, `.tmp` and other files are never removed) and removes the oldest by
  name. — `VACUUM INTO` refuses an existing file; the rename means a crash never leaves half a backup under the real
  name. — One missing day's backup.
- **R45** Exercise volume counts every dumbbell (`docs/mockups/STATS-AUDIT.md`, owner-approved: "exercise volume
  (both dumbbells)"; E6: the weight is per dumbbell): `volume_g = Σ weight_g × reps × n`, n = the exercise's
  `data.dumbbells` when it is a positive integer, else 2 when `equipment` is `"dumbbell"`, else 1. Muscle-group stats
  count sets, not volume. — Matches the approved stats views. — Web volume halves for dumbbell exercises; one-line
  change.
- **R46** Stats order: a session's place in time is (`day`, the smallest `logged_at_ms` of its counted sets of that
  exercise, session id); R22's "earlier session" uses this order. The exercises list's `last` is the top set of the
  latest session **in the range** (null when none), like `sessions`. — Deterministic bests when two sessions share a
  day; the mockup's TOP SET is per range. — The device shows "—" for an exercise not done in the range.
- **R47** Test helpers live in `server/tests/common/mod.rs`, which starts with `#![allow(dead_code)]` (each test
  binary uses a subset; clippy `-D warnings --all-targets` fails otherwise). Fixtures are read with
  `common::fixture(name: &str) -> serde_json::Value` from `concat!(env!("CARGO_MANIFEST_DIR"), "/../protocol/fixtures/")`
  (Task 2 adds it). — None.
- **R48** Scripts in `server/tools/` find their folders from their own path (`server/` = `$(dirname "$0")/..`, the
  repo root = `$(dirname "$0")/../..`), so they work from any directory, including the test queue's worktree root.
  They run with `set -euo pipefail`, never `set -x`; `smoke.sh` never prints a token, cookie or pairing code (the
  queue keeps its logs). — None.
- **R49** Login limiter (R25): a sliding window per lowercased user name: blocked while ≥ 5 failures have `t > now −
  900_000`; a blocked attempt runs no hash and is not counted; `succeeded` clears the name; entries with no failure
  inside the window are dropped on each call, so memory stays small. — None.
- **R50** A batch may carry several versions of one record id (the outbox holds every version the device wrote); they
  are applied in batch order inside the one transaction, each compared with what is stored at that moment. — The
  device's outbox is append-only. — None.

## Contract (owned by Task 2, written into `protocol/README.md`)

Record kinds and the data fields the server reads (others pass through untouched):

| Kind | `data` fields (server-read in bold) |
| --- | --- |
| `exercise` | **`name`**, `short`, **`primary`** (muscle group key), **`secondary`** (keys), **`equipment`** (`dumbbell`, `barbell`, `bodyweight`, `machine`), **`dumbbells`** (optional positive integer, R45), `weight_g`, `sets`, `reps`, `rest_s`, `note`, `picture` (built-in slug or null) |
| `routine` | `name`, `short`, `type`, `note`, `items` (`{"exercise_id","sets","reps","rest_s"}` or `{"variant_block":true}`), `variants` (list of item lists; names are `short` + 1-based number) |
| `rotation` | `routine_ids` (in order) |
| `settings` | **`weekly_target`** (plan 3b adds the rest) |
| `session` | `routine_id` (or null), `variant` (1-based or null), `started_at_ms`, **`day`** |
| `set` | **`session_id`**, **`exercise_id`**, `set_no` (1-based), **`weight_g`**, **`reps`**, **`logged_at_ms`** |
| `weight_chip`, `handle`, `trigger` | reserved names, defined by plan 3b |

Muscle group keys: `chest back shoulders biceps triceps forearms core quads hamstrings glutes calves traps`.

| Endpoint | Auth | Request → reply |
| --- | --- | --- |
| `GET /api/v1/health` | none | → `{"ok":true,"name":"SIBYL SYSTEM OS","version":"0.1.0"}` |
| `GET /api/v1/setup` | none | → `{"needs_setup":bool}` |
| `POST /api/v1/setup` | none, only while no account | `{"username","password"}` → 201 `{"username"}` + cookie; else 409 `already_set_up` |
| `POST /api/v1/login` / `logout` | none / web | `{"username","password"}` → 200 `{"username"}` + cookie / 204 + expired cookie |
| `GET /api/v1/me` | web | → `{"username"}` |
| `GET`, `POST /api/v1/accounts` | web | → `{"accounts":["guest","owner"]}` / `{"username","password"}` → 201 `{"username"}` |
| `POST /api/v1/pairing-codes` | web | → 201 `{"code":"042917","expires_at_ms"}` |
| `POST /api/v1/pair` | none | `{"code","name"}` → 201 `{"token","device_id"}`; wrong → 401 `bad_code` |
| `GET /api/v1/device` | device | → `{"device_id","name"}` (the device checks it is still paired) |
| `GET /api/v1/devices`, `DELETE /api/v1/devices/{id}` | web | → `{"devices":[{"id","name","created_at_ms","last_seen_ms","revoked"}]}` / 204 |
| `POST /api/v1/sync` | device | `{"writer","sent_at_ms","records":[…]}` → `{"acked_seq","stored","kept","future","server_time_ms"}` |
| `GET /api/v1/changes?since&limit&exclude_writer` | either | → `{"records":[…+change_no],"next","more"}` |
| `PUT`, `GET /api/v1/ha-options` | device / either | JSON object → 204 / → `{"options":{…},"updated_at_ms"}` (`{"options":null,"updated_at_ms":null}` before the first PUT) |
| `GET /api/v1/stats/training-days?range&today` | either | Task 8 |
| `GET /api/v1/stats/muscle-groups?range&today` | either | Task 8 |
| `GET /api/v1/stats/exercises?range&today`, `…/exercises/{id}?range&today` | either | Task 8 |

Status codes: 400 bad query (`bad_query`, `bad_json`, or the parameter's own code), 401 `unauthorized` (missing,
unknown, expired or revoked credential, or the wrong kind), 404 `not_found`, 409 conflict, 413 `batch_too_large`
(`/sync`) or `too_large` (other bodies), 415 `not_json`, 422 invalid body, 429 `rate_limited`, 500 `internal`. Every
error body has R28's shape, including extractor rejections (R41). `POST /logout` without a valid cookie still answers
204 with the expired cookie. `DELETE /devices/{id}` on an already revoked device answers 204 again.

---

### Task 1: Crate, store, health and placeholder page

**Files:**
- Create: `server/Cargo.toml`, `server/Cargo.lock`, `server/src/{lib.rs,main.rs,clock.rs,error.rs,ids.rs}`,
  `server/src/store/mod.rs`, `server/migrations/0001_init.sql`, `server/src/api/{mod.rs,extract.rs,health.rs,web.rs}`,
  `server/web/placeholder/index.html`, `server/tools/vendor.sh`, `server/tests/common/mod.rs`, `server/tests/health.rs`,
  `server/tests/store_open.rs`
- Modify: `.gitignore` (add `server/vendor/`), `server/README.md` (how to test, R1–R3)

**Interfaces:**
- Produces:
  - `Cargo.toml`: `[package]` `name = "workoutd"`, `version = "0.1.0"`, `edition = "2024"`, `rust-version = "1.100"`,
    `publish = false` (lib `src/lib.rs` + bin `src/main.rs`, both named `workoutd`); `[dependencies]` `axum = "0.8"`, `tokio = { version = "1", features = ["rt-multi-thread", "macros",
    "net", "signal", "time", "sync"] }`, `serde = { version = "1", features = ["derive"] }`, `serde_json = "1"`,
    `rusqlite = { version = "0.37", features = ["bundled"] }`, `argon2 = "0.5"`, `sha2 = "0.10"`, `rand = "0.9"`,
    `rust-embed = { version = "8", features = ["mime-guess"] }`; `[dev-dependencies]` `tower = { version = "0.5",
    features = ["util"] }`, `http-body-util = "0.1"`; `[profile.dev.package.argon2]` and `[profile.dev.package.blake2]`
    `opt-level = 3`; `[profile.release]` `strip = true`.
  - `clock.rs`: `pub trait Clock: Send + Sync { fn now_ms(&self) -> i64; }`, `pub struct SystemClock;`,
    `pub struct FixedClock` with `new(ms: i64)`, `set(&self, ms: i64)`, `advance(&self, ms: i64)` (an `AtomicI64`).
  - `ids.rs`: `pub fn random_hex(bytes: usize) -> String`, `pub fn sha256_hex(s: &str) -> String`,
    `pub fn is_id(s: &str) -> bool` (exactly 32 of `[0-9a-f]`), `pub const SEED_WRITER: &str` (32 zeros),
    `pub fn seed_id(kind: &str, slug: &str) -> String`.
  - `error.rs`: `pub enum StoreError { Sqlite(rusqlite::Error), Migration(String) }` (+ `From<rusqlite::Error>`);
    `pub struct ApiError { pub status: StatusCode, pub code: &'static str, pub detail: String, pub index: Option<usize> }`
    with `ApiError::new(status, code, detail)`, `.with_index(i)`, `ApiError::unauthorized()`, `impl IntoResponse`
    (R28), `impl From<StoreError>` (500 `internal`, cause to `eprintln!`).
  - `store/mod.rs`: `pub struct Store` with `open(path: &Path) -> Result<Store, StoreError>`,
    `open_in_memory() -> Result<Store, StoreError>`, `lock(&self) -> MutexGuard<'_, Connection>`;
    `pub const SCHEMA_VERSION: i64 = 1;` `pub fn schema_version(c: &Connection) -> Result<i64, StoreError>`,
    `pub fn meta_get(c: &Connection, key: &str) -> Result<Option<String>, StoreError>`,
    `pub fn meta_set(c: &Connection, key: &str, value: &str) -> Result<(), StoreError>`,
    `pub fn server_writer(c: &Connection) -> Result<String, StoreError>`.
  - `api/mod.rs`: `#[derive(Clone)] pub struct AppState { pub store: Arc<Store>, pub clock: Arc<dyn Clock> }` with
    `AppState::new(store: Store, clock: Arc<dyn Clock>) -> AppState` (later tasks add fields and set them inside
    `new`, so callers never change); `pub fn router(state: AppState) -> Router`. Every later task adds its routes here.
  - `api/extract.rs`: `JsonBody<T>`, `QueryParams<T>` (R41); `pub mod extract;` in `api/mod.rs`.
  - `tests/common/mod.rs` (first line `#![allow(dead_code)]`, R47): `pub const T0: i64 = 1_798_106_400_000;` (2026-12-24T10:00:00Z, a Thursday);
    `pub struct TestApp { pub state: AppState, pub clock: Arc<FixedClock> }` with `TestApp::new()` (in-memory store,
    clock at T0; from Task 4 on also seeded), `TestApp::unseeded()`,
    `async fn call(&self, method: &str, path: &str, body: Option<Value>, auth: &Auth) -> Resp`,
    `async fn call_raw(&self, method, path, content_type: &str, body: Vec<u8>, auth: &Auth) -> Resp`;
    `pub enum Auth { None, Bearer(String), Cookie(String) }`;
    `pub struct Resp { pub status: u16, pub json: Value, pub text: String, pub headers: HeaderMap }`;
    `pub fn temp_dir() -> PathBuf` (a new folder under `std::env::temp_dir()`).

Schema (`0001_init.sql`):

```sql
CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE records (id TEXT PRIMARY KEY, kind TEXT NOT NULL, changed_at_ms INTEGER NOT NULL,
  approx INTEGER NOT NULL, writer TEXT NOT NULL, seq INTEGER, hidden INTEGER NOT NULL, data TEXT NOT NULL,
  change_no INTEGER NOT NULL UNIQUE, received_at_ms INTEGER NOT NULL);
CREATE INDEX records_kind ON records(kind);
CREATE TABLE accounts (id INTEGER PRIMARY KEY, username TEXT NOT NULL UNIQUE, password_hash TEXT NOT NULL,
  created_at_ms INTEGER NOT NULL);
CREATE TABLE web_sessions (token_hash TEXT PRIMARY KEY,
  account_id INTEGER NOT NULL REFERENCES accounts(id) ON DELETE CASCADE, expires_at_ms INTEGER NOT NULL);
CREATE TABLE devices (id INTEGER PRIMARY KEY, name TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE,
  created_at_ms INTEGER NOT NULL, last_seen_ms INTEGER, revoked_at_ms INTEGER);
CREATE TABLE ha_options (id INTEGER PRIMARY KEY CHECK (id = 1), body TEXT NOT NULL, updated_at_ms INTEGER NOT NULL);
```

- [ ] **Step 1: Write `Cargo.toml`, run `tools/vendor.sh` once (creates `Cargo.lock` and `vendor/`), confirm
  `git status` shows `Cargo.lock` but not `vendor/`.** `vendor.sh`: `cd` to `server/`, `cargo vendor --locked vendor`
  (after `cargo generate-lockfile` when there is no lock), on failure retry with `--offline`, print the crate count.
  It `cd`s from its own path (R48), never writes `.cargo/config.toml` on the host (R2), and discards the config
  snippet `cargo vendor` prints.

- [ ] **Step 2: Write the failing tests**

```rust
// tests/health.rs
#[tokio::test] async fn health_names_the_server() {
    let r = TestApp::new().call("GET", "/api/v1/health", None, &Auth::None).await;
    assert_eq!(r.status, 200);
    assert_eq!(r.json, json!({"ok": true, "name": "SIBYL SYSTEM OS", "version": env!("CARGO_PKG_VERSION")}));
}
#[tokio::test] async fn root_and_unknown_pages_serve_the_placeholder() {
    for p in ["/", "/stats", "/a/b"] { let r = app.call("GET", p, None, &Auth::None).await;
        assert_eq!(r.status, 200); assert!(r.headers["content-type"].to_str().unwrap().starts_with("text/html"));
        assert!(r.text.contains("SIBYL SYSTEM OS")); }
}
#[tokio::test] async fn unknown_api_path_is_json_404() {
    let r = app.call("GET", "/api/v1/nope", None, &Auth::None).await;
    assert_eq!((r.status, r.json["error"].as_str()), (404, Some("not_found")));
}
// tests/store_open.rs
#[test] fn fresh_database_is_migrated_with_wal() { /* open(temp_dir()/"w.db"): schema_version == 1,
    PRAGMA journal_mode == "wal", PRAGMA synchronous == 2 (FULL), PRAGMA foreign_keys == 1 */ }
#[test] fn reopen_keeps_server_writer_and_version() { /* open, w1 = server_writer; drop; reopen: same w1,
    is_id(&w1), w1 != SEED_WRITER, schema_version == 1 */ }
#[test] fn newer_database_is_refused() { /* set user_version = 2, reopen → Err(StoreError::Migration(_)) */ }
#[test] fn seed_id_rule() { assert_eq!(seed_id("exercise", "front-squats"), "3dc2b587efdd71d81810a42c910d4fd0"); }
```

- [ ] **Step 3: Run `cargo test --locked`.** Expected: compile errors / FAIL (nothing exists yet).

- [ ] **Step 4: Implement.** `Store::open` sets the three pragmas, then applies the embedded migrations whose number
  is above `user_version`, each in a transaction with `PRAGMA user_version = N`; a database newer than
  `SCHEMA_VERSION` is refused. `server_writer` creates `meta.server_writer = random_hex(16)` when missing.
  `api/web.rs`: `#[derive(RustEmbed)] #[folder = "web/placeholder/"]`, fallback handler per R32 (content type from
  rust-embed's mime guess; a non-GET request to a non-`/api` path → 404 `not_found` JSON). `Store::lock` recovers a
  poisoned mutex (R29). The page: dark background `#0B0E12`, text "SIBYL SYSTEM OS", the version, one line "Web app
  coming in plan 5", no external assets. `main.rs` for now: open `Store::open_in_memory`, serve on `127.0.0.1:8787`
  (Task 9 replaces it with the config).

- [ ] **Step 5: Run `cargo test --locked`.** Expected: all PASS. Also `cargo clippy --locked --all-targets -- -D
  warnings` clean (clippy ships with Homebrew rust; skip with a note if absent).

- [ ] **Step 6: Commit** `git add .gitignore server && git commit -m "feat(server): workoutd crate, store, health"`

---

### Task 2: Protocol contract, fixtures and the conflict rule

**Files:**
- Create: `server/src/protocol.rs`, `server/src/conflict.rs`, `server/tests/protocol_fixtures.rs`,
  `protocol/fixtures/records/{exercise,routine,rotation,settings,session,set}.json`,
  `protocol/fixtures/{push-request,push-response,changes-response,pair-request,pair-response,error-invalid-record,ha-options,conflicts}.json`
- Modify: `protocol/README.md` (the contract above, R5–R14, writer rules), `docs/GLOSSARY.md`,
  `server/tests/common/mod.rs` (`pub fn fixture(name: &str) -> Value`, R47; `name` is relative to
  `protocol/fixtures/`, e.g. `"records/set.json"`)

**Interfaces:**
- Consumes: `ids::is_id`, `ids::SEED_WRITER` (Task 1).
- Produces (`protocol.rs`, all `Serialize + Deserialize + Debug + Clone + PartialEq`):
  - `pub struct Record { pub id: String, pub kind: String, pub changed_at_ms: i64, pub approx: bool, pub writer:
    String, #[serde(default, skip_serializing_if = "Option::is_none")] pub seq: Option<i64>, pub hidden: bool, pub
    data: serde_json::Value }` with `fn version(&self) -> Version<'_>`.
  - `pub struct PushRequest { pub writer: String, pub sent_at_ms: i64, pub records: Vec<Record> }` with
    `fn validate(&self) -> Result<(), Invalid>`.
  - `pub struct PushResponse { pub acked_seq: i64, pub stored: usize, pub kept: usize, pub future: usize, pub
    server_time_ms: i64 }`.
  - `pub struct PulledRecord { #[serde(flatten)] pub record: Record, pub change_no: i64 }`,
    `pub struct ChangesResponse { pub records: Vec<PulledRecord>, pub next: i64, pub more: bool }`.
  - `pub struct Invalid { pub status: u16, pub code: &'static str, pub index: Option<usize>, pub detail: String }`.
    Codes: 413 `batch_too_large`; 422 `bad_writer` (not an id, or `SEED_WRITER`), `empty_batch`, `bad_id`, `bad_kind`
    (not `^[a-z_]{1,32}$`), `bad_time` (`changed_at_ms` < 0), `writer_mismatch`, `bad_seq` (missing or ≤ 0),
    `seq_order` (not strictly increasing), `bad_data` (not an object), `data_too_large`. Checked in this order:
    record count (> 100 → 413, 0 → `empty_batch`), batch writer, then each record in index order, fields in the
    order listed; the first fault is returned.
  - `pub const MAX_BATCH: usize = 100; MAX_DATA_BYTES: usize = 16_384; MAX_BODY_BYTES: usize = 1_048_576;
    FUTURE_MS: i64 = 300_000; PULL_DEFAULT: usize = 200; PULL_MAX: usize = 500; MAX_HA_OPTIONS_BYTES: usize = 262_144;`
  - `conflict.rs`: `pub struct Version<'a> { pub changed_at_ms: i64, pub approx: bool, pub writer: &'a str }`,
    `pub fn wins(incoming: &Version, stored: &Version) -> bool` (R9).

Fixture content (exact values; the firmware tests of plan 4 and Task 7 compare against them): writer `W_DEV` =
`"d1"` × 16, `approx` false, `hidden` false everywhere.
- Session `51000000000000000000000000000001`: `changed_at_ms` 1797872400000 (2026-12-21T17:00:00Z), data
  `{"routine_id":"1a09f4c29bea4781fd72169b600ea0cd","variant":1,"started_at_ms":1797872400000,"day":"2026-12-21"}`.
- Set `5e000000000000000000000000000001`: `changed_at_ms` 1797872520000, data `{"session_id":"51000000000000000000000000000001",
  "exercise_id":"5c016a58ce1d999617508ed35b900bf6","set_no":1,"weight_g":60000,"reps":8,"logged_at_ms":1797872520000}`.
- Set `5e000000000000000000000000000002`: `changed_at_ms` 1797872700000, data as set 1 with `set_no` 2, `reps` 7,
  `logged_at_ms` 1797872700000.
- `push-request.json` = `{"writer": W_DEV, "sent_at_ms": 1798106400000, "records": [session seq 1, set 1 seq 2, set 2
  seq 3]}`. `push-response.json` = `{"acked_seq":3,"stored":3,"kept":0,"future":0,"server_time_ms":1798106400000}`.
- `changes-response.json` = the same three records without `seq`, with `change_no` 20, 21, 22 (they follow the 19
  seed records of Task 4), `"next":22`, `"more":false`.
- `records/session.json`, `records/set.json` = the session and set 1 above (with `seq`); `records/{exercise,routine,
  rotation,settings}.json` = one valid `W_DEV` record each (`seq` 1, ids of your choice, 32 lowercase hex), with every
  data field the Contract table lists for that kind.
- `pair-request.json` = `{"code":"042917","name":"SIBYL 4848S040"}`; `pair-response.json` =
  `{"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","device_id":1}` (an obvious fake).
- `error-invalid-record.json` = `{"error":"invalid_record","detail":"bad_id","index":57}`.
- `ha-options.json` = an example only (plan 4 defines the keys): `{"media_players":[{"entity_id":
  "media_player.living_room","name":"Living room"}],"notify_actions":["notify.mobile_app_phone"]}`.
- `conflicts.json` = `[{"name","stored":{"changed_at_ms","approx","writer"},"incoming":{…same…},"incoming_wins"}]`;
  in the table `aa…` = `"aa"` × 16, `bb…`, `ff…` likewise, `00…01` = 31 zeros then `1`:

| name | stored (ms, approx, writer) | incoming | wins |
| --- | --- | --- | --- |
| later time wins | 1000, false, `aa…` | 1001, false, `bb…` | true |
| earlier time loses | 1000, false, `aa…` | 999, false, `ff…` | false |
| later approximate still wins | 1000, false, `aa…` | 2000, true, `00…01` | true |
| tie: exact beats approximate | 1000, true, `ff…` | 1000, false, `00…01` | true |
| tie: approximate loses to exact | 1000, false, `00…01` | 1000, true, `ff…` | false |
| tie: higher writer wins | 1000, false, `aa…` | 1000, false, `bb…` | true |
| tie: lower writer loses | 1000, false, `bb…` | 1000, false, `aa…` | false |
| full tie keeps stored | 1000, false, `aa…` | 1000, false, `aa…` | false |

- [ ] **Step 1: Write the failing tests** (`tests/protocol_fixtures.rs`)

```rust
#[test] fn every_fixture_parses_and_round_trips() { /* each records/*.json → Record; push-request → PushRequest;
    push-response → PushResponse; changes-response → ChangesResponse; serde_json::to_value(parsed) == file value */ }
#[test] fn conflicts_fixture_agrees_with_wins() { /* for every case: wins(&incoming, &stored) == incoming_wins,
    with the case name in the assert message; cases.len() == 8 */ }
#[test] fn push_fixture_is_valid() { assert!(push_request_fixture().validate().is_ok()); }
#[test] fn validation_names_the_bad_record() {
    // one mutation each on the fixture, expecting (status, code, index):
    // records = vec![] → (422,"empty_batch",None); 101 copies → (413,"batch_too_large",None);
    // writer = SEED_WRITER → (422,"bad_writer",None); records[1].id = "XYZ" → (422,"bad_id",Some(1));
    // records[2].writer = "e"*32 → (422,"writer_mismatch",Some(2)); records[1].seq = Some(1) → (422,"seq_order",Some(1));
    // records[0].seq = None → (422,"bad_seq",Some(0)); records[0].data = json!([1]) → (422,"bad_data",Some(0));
    // records[0].data = {"note": "x" * 16_400} → (422,"data_too_large",Some(0)); kind "Set" → (422,"bad_kind",Some(0));
    // records[0].changed_at_ms = -1 → (422,"bad_time",Some(0))
}
```

- [ ] **Step 2: Run `cargo test --locked --test protocol_fixtures`.** Expected: FAIL (types missing).
- [ ] **Step 3: Implement `protocol.rs`, `conflict.rs` and write the fixtures, `protocol/README.md`.** The README
  states: the envelope (R5), kinds and fields (Contract table), the conflict rule (R9), writer rules (a new journal
  gets a new writer id; `changed_at_ms` per record strictly increases per writer; seed and pulled records are never
  pushed; `SEED_WRITER` is reserved), batch limits (R10), ack (R11), skew (R12), pull (R14), the endpoint table and
  status codes, and that `conflicts.json` is the test every implementation of the rule must pass.
- [ ] **Step 4: Add to `docs/GLOSSARY.md` ("Data and sync"):** Writer id (the 128-bit id of one journal or of the
  server; ties go to the higher), Sequence number (a writer's own counter, one per record version it writes, only
  goes up), Acknowledged sequence number (`acked_seq`: the highest sequence number the server has handled), Batch (the
  records one `POST /api/v1/sync` carries, at most 100, stored all or nothing), Server change number (`change_no`:
  the server's counter, bumped when a stored record really changes; what a pull asks "since"), Hidden flag (a record's
  delete: kept, hidden from lists, decided by change time like any edit).
- [ ] **Step 5: Run `cargo test --locked`.** Expected: all PASS.
- [ ] **Step 6: Commit** `git add protocol server docs/GLOSSARY.md && git commit -m "feat(protocol): record contract, fixtures, conflict rule"`

---

### Task 3: Record store: apply a batch, change numbers, pull pages

**Files:**
- Create: `server/src/store/records.rs`, `server/tests/store_records.rs`
- Modify: `server/src/store/mod.rs` (`pub mod records;`), `server/tests/common/mod.rs` (helpers below)

**Interfaces:**
- Consumes: `Store`, `StoreError` (Task 1); `Record`, `PushRequest`, `PulledRecord`, `conflict::wins` (Task 2).
- Produces (`store::records`):
  - `pub struct PushOutcome { pub acked_seq: i64, pub stored: usize, pub kept: usize, pub future: usize }`
  - `pub fn apply_batch(c: &mut Connection, req: &PushRequest, now_ms: i64) -> Result<PushOutcome, StoreError>` —
    assumes `req.validate()` passed; one transaction.
  - `pub fn apply_records(c: &mut Connection, records: &[Record], now_ms: i64) -> Result<(usize, usize), StoreError>`
    — (stored, kept); the shared path for seed (Task 4) and web edits (plan 5).
  - `pub struct ChangesPage { pub records: Vec<PulledRecord>, pub next: i64, pub more: bool }`
  - `pub fn changes_since(c: &Connection, since: i64, limit: usize, exclude_writer: Option<&str>) -> Result<ChangesPage, StoreError>` (R14)
  - `pub fn get(c: &Connection, id: &str) -> Result<Option<PulledRecord>, StoreError>`
  - `pub fn all_of_kind(c: &Connection, kind: &str) -> Result<Vec<Record>, StoreError>` (hidden included)
  - `pub fn max_change_no(c: &Connection) -> Result<i64, StoreError>` (0 when empty), `pub fn count(c: &Connection) -> Result<i64, StoreError>`
  - test helpers in `tests/common`: `pub const W_A: &str` (`"a1"` × 16), `W_B` (`"b2"` × 16), `W_DEV` (`"d1"` × 16);
    `pub fn rec(kind: &str, id: &str, changed_at_ms: i64, writer: &str, seq: i64, data: Value) -> Record`
    (approx false, hidden false); `pub fn batch(writer: &str, records: Vec<Record>) -> PushRequest` (sent_at T0);
    `pub fn hex_id(n: u32) -> String` (`format!("{n:032x}")`).

- [ ] **Step 1: Write the failing tests** (`tests/store_records.rs`, unseeded in-memory store)

```rust
#[test] fn new_records_get_increasing_change_numbers() { /* batch of 3 → stored 3, kept 0, acked_seq 3;
    change_no of the three = 1, 2, 3 in batch order; received_at_ms == T0 */ }
#[test] fn later_change_replaces_and_bumps() { /* id X at T0 by W_A, then T0+1 by W_B with other data →
    stored 1; get(X): writer W_B, data new, change_no 2 */ }
#[test] fn losing_change_is_kept_and_not_bumped() { /* X at T0+5 stored, incoming T0+1 → kept 1; change_no still 1 */ }
#[test] fn identical_resend_is_kept_without_bump() { /* same batch twice → second: stored 0, kept 3, acked_seq 3;
    max_change_no unchanged; count unchanged */ }
#[test] fn hiding_is_a_change() { /* same id, later time, hidden true → stored; get(X).record.hidden; change_no bumped */ }
#[test] fn future_records_are_counted() { /* changed_at T0+300_001 → future 1; T0+300_000 → future 0;
    the stored changed_at_ms equals what was sent */ }
#[test] fn paging_never_skips_a_change() {
    // ids 1..=5 stored (change 1..5). page(0, 2) → change 1,2, next 2, more true.
    // now id 1 changes (gets change 6). page(2, 2) → 3,4, next 4, more true; page(4, 2) → 5,6 (6 is id 1), next 6,
    // more false; page(6, 2) → empty, next 6, more false.
}
#[test] fn exclude_writer_still_advances_next() { /* change 1..3 by W_A, 4 by W_B; changes_since(0, 10, Some(W_A))
    → only change 4, next 4; changes_since(0, 2, Some(W_A)) → empty records, next 2, more true */ }
#[test] fn two_versions_in_one_batch_apply_in_order() { /* R50: one batch [X at T0 seq 1, X at T0+1 other data
    seq 2] → stored 2, acked_seq 2; get(X) has the T0+1 data and change_no 2; max_change_no 2 */ }
#[test] fn pulled_records_carry_change_no_not_seq() { /* serde_json::to_value(page.records[0]) has "change_no",
    has no "seq" */ }
```

- [ ] **Step 2: Run `cargo test --locked --test store_records`.** Expected: FAIL.
- [ ] **Step 3: Implement `store/records.rs`.** Per record: read the stored row; absent → insert with the next
  change number; present → `wins(incoming, stored)`: false → kept; true → update, and bump `change_no` only when a
  column in R13 differs (else count it kept). `seq` and `received_at_ms` are stored but never compared. `more` comes
  from fetching `limit + 1` rows.
- [ ] **Step 4: Run `cargo test --locked`.** Expected: all PASS.
- [ ] **Step 5: Commit** `git add server && git commit -m "feat(server): record store with change numbers and pull pages"`

---

### Task 4: Seed data

**Files:**
- Create: `protocol/seed.json`, `server/src/seed.rs`, `server/tests/seed.rs`
- Modify: `server/src/lib.rs`, `server/tests/common/mod.rs` (`TestApp::new()` now seeds), `protocol/README.md`
  ("Seed data" section, R17–R18), `docs/GLOSSARY.md` (Seed data)

**Interfaces:**
- Consumes: `apply_records`, `meta_get/meta_set`, `seed_id`, `SEED_WRITER`.
- Produces: `pub const SEED_JSON: &str = include_str!("../../protocol/seed.json");`,
  `pub fn seed_records() -> Vec<Record>`, `pub fn ensure_seeded(c: &mut Connection, now_ms: i64) -> Result<bool, StoreError>`
  (true when it seeded now; sets `meta.seeded = "1"`; never runs again on that database).

`seed.json` = `{"records":[…19 records…]}`, every record: id per R17, `writer` 32 zeros, `changed_at_ms` 0,
`approx` false, `hidden` false, no `seq`. Exercises (slug → id; primary; secondary; equipment; sets × reps):

| slug / picture | id | name | primary | secondary | equipment | sets × reps |
| --- | --- | --- | --- | --- | --- | --- |
| front-squats | 3dc2b587efdd71d81810a42c910d4fd0 | Front squats | quads | glutes, core | barbell | 3 × 8 |
| bench-press | 5c016a58ce1d999617508ed35b900bf6 | Bench press | chest | triceps, shoulders | barbell | 3 × 10 |
| bent-over-rows | 1371fd0d84a7c91a54f3972893e88e57 | Bent-over rows | back | biceps, traps | dumbbell | 3 × 10 |
| calf-raises | 49e268f12242c80274f4e7106a45c33b | Standing calf raises | calves | — | dumbbell | 3 × 15 |
| biceps-curls | f85a5714fb28f81b36e8d89512ce4fb2 | Biceps curls | biceps | forearms | dumbbell | 3 × 10 |
| lateral-raises | 86fe1096c274e8ad1cdeb6abccac9a5e | Lateral raises | shoulders | traps | dumbbell | 3 × 12 |
| sit-ups | 2857d3625818dc8a9d0f65143fe96a03 | Sit-ups | core | — | bodyweight | 3 × 15 |
| shrugs | 61d200e4085fe9c6063e6270c0f99a9f | Dumbbell shrugs | traps | forearms | dumbbell | 3 × 12 |
| decline-fly | 31b6e9817a326156cdd5d508dbb82ff5 | Decline fly | chest | shoulders | dumbbell | 3 × 12 |
| russian-twists | ce68dd0c262217333f28c5beb9fc3c3e | Russian twists | core | — | bodyweight | 3 × 20 |
| deadlifts | 7f6db4d370618c2a31f406ace3ceb0b4 | Deadlifts | back | hamstrings, glutes, traps | barbell | 3 × 8 |
| shoulder-press | e75c82f3c33f217157114e9adbcd6c45 | Shoulder press | shoulders | triceps | dumbbell | 3 × 10 |
| decline-press | 0cb82e176f1962bf8738af278916ae50 | Decline press | chest | triceps, shoulders | dumbbell | 3 × 10 |
| reverse-raises | afaec42cabf74af1ee1dab56054f608e | Dumbbell reverse raises | shoulders | traps | dumbbell | 3 × 12 |
| skull-crushers | 3c4f3e0f8bfe72f5c6bfe113f0676abb | Skull crushers | triceps | — | dumbbell | 3 × 10 |

Every exercise: `short` null, `weight_g` 0, `rest_s` 90, `note` "", `picture` = slug. Routines (type `full_body`,
`rest_s` 90 per item, sets/reps copied from the exercise):
- `routine-a` `1a09f4c29bea4781fd72169b600ea0cd`: name "Routine A", short "A", note "Squat + horizontal push/pull";
  items front-squats, bench-press, bent-over-rows, calf-raises, variant block; variants A1 = biceps-curls,
  lateral-raises, sit-ups; A2 = shrugs, decline-fly, russian-twists.
- `routine-b` `6d2f1c399b65dab6321179a97a869753`: name "Routine B", short "B", note "Deadlift + shoulder push/pull";
  items deadlifts, shoulder-press, variant block, reverse-raises, calf-raises; variants B1 = skull-crushers,
  biceps-curls, russian-twists; B2 = decline-press, bent-over-rows, sit-ups.
- rotation `main` `74d6a05d3fc075f17322ad6a1afd22e9`: `routine_ids` [A, B]. settings `main`
  `e4e53ab7f7349569bc7546f9eccb9f85`: `{"weekly_target": 2}`.

- [ ] **Step 1: Write the failing tests** (`tests/seed.rs`)

```rust
#[test] fn seed_ids_follow_the_rule() { /* for each (kind, slug, id) of the 19 in the tables above:
    seed_id(kind, slug) == id and seed_records() holds a record with that id and kind */ }
#[test] fn seed_records_are_fixed_versions() { /* all: writer SEED_WRITER, changed_at_ms 0, !approx, !hidden,
    seq None; 15 exercise, 2 routine, 1 rotation, 1 settings */ }
#[test] fn routines_match_the_owner_notes() { /* A items' exercise ids in order + variant block last;
    B: [deadlifts, shoulder-press, {variant_block}, reverse-raises, calf-raises]; variants as listed;
    every exercise_id in items/variants is a seeded exercise; rotation [A, B]; settings weekly_target 2 */ }
#[test] fn seeding_happens_once_and_never_resurrects() {
    // file store: ensure_seeded → true, count 19. Hide bench press via apply_records (W_A, changed_at T0, hidden).
    // drop, reopen, ensure_seeded → false; bench press still hidden; count 19.
}
#[tokio::test] async fn a_new_device_pulls_the_seed() { /* TestApp::new(): changes_since(0, 500, None) → 19 records,
    next 19, more false */ }
```

- [ ] **Step 2: Run `cargo test --locked --test seed`.** Expected: FAIL.
- [ ] **Step 3: Write `seed.json` and `seed.rs`.** `ensure_seeded` applies `seed_records()` through
  `apply_records` in the same transaction that sets `meta.seeded`.
- [ ] **Step 4: Glossary:** Seed data (the owner's exercises, Routines A and B, the rotation and the settings, with
  fixed ids in `protocol/seed.json`, created by the server on its first start and by the device on its first start;
  editable like any record).
- [ ] **Step 5: Run `cargo test --locked`.** Expected: all PASS (earlier tests that count records use
  `TestApp::unseeded()`).
- [ ] **Step 6: Commit** `git add protocol server docs/GLOSSARY.md && git commit -m "feat(server): seed data shared with the firmware"`

---

### Task 5: Accounts, web sessions and auth extractors

**Files:**
- Create: `server/src/auth.rs`, `server/src/store/accounts.rs`, `server/src/api/accounts.rs`,
  `server/tests/accounts.rs`
- Modify: `server/src/api/mod.rs` (routes; `AppState` gains `pub login_limiter: Arc<LoginLimiter>`),
  `server/tests/common/mod.rs` (`async fn account_cookie(&self) -> String`: setup `owner`/`secret1`, returns the
  `sibyl_session=…` pair), `docs/GLOSSARY.md`

**Interfaces:**
- Consumes: `Store`, `ApiError`, `Clock`, `ids::{random_hex, sha256_hex}`.
- Produces:
  - `store::accounts`: `count(c) -> Result<i64>`, `create(c, username: &str, password_hash: &str, now_ms) ->
    Result<Option<i64>, StoreError>` (None = name taken), `find(c, username) -> Result<Option<(i64, String)>>`,
    `list(c) -> Result<Vec<String>>` (sorted), `create_session(c, account_id, token_hash, expires_at_ms)`,
    `session_account(c, token_hash, now_ms) -> Result<Option<(i64, String)>>`, `delete_session(c, token_hash)`,
    `purge_expired_sessions(c, now_ms)`.
  - `auth`: `pub struct AccountAuth { pub account_id: i64, pub username: String, pub session_hash: String }`,
    `pub struct DeviceAuth { pub device_id: i64 }`, `pub enum AnyAuth { Account(AccountAuth), Device(DeviceAuth) }`,
    each `impl FromRequestParts<AppState>` rejecting with `ApiError::unauthorized()`; `DeviceAuth`/`AnyAuth` read
    the `devices` table directly (token hash, not revoked) and set `last_seen_ms` (Task 6 adds the pairing that fills
    it). `pub fn hash_password(pw: &str) -> String`, `pub fn verify_password(pw: &str, phc: &str) -> bool`,
    `pub const SESSION_COOKIE: &str = "sibyl_session"`, `pub const SESSION_MS: i64 = 2_592_000_000`,
    `pub fn session_cookie(token: &str) -> String`, `pub fn cleared_cookie() -> String` (`Max-Age=0`),
    `pub fn cookie_value(headers: &HeaderMap, name: &str) -> Option<String>`,
    `pub struct LoginLimiter` with `blocked(&self, user: &str, now_ms) -> bool`, `failed(&self, user, now_ms)`,
    `succeeded(&self, user)` (R25: 5 failures within 900_000 ms).
  - Routes: setup, login, logout, me, accounts (Contract table). Errors: 422 `bad_username`, `bad_password`;
    409 `already_set_up`, `username_taken`; 401 `bad_login` for a wrong name or password (same answer for both);
    429 `rate_limited`.

- [ ] **Step 1: Write the failing tests** (`tests/accounts.rs`)

```rust
#[tokio::test] async fn first_visit_sets_up_the_first_account() {
    // GET /setup → {"needs_setup":true}. POST /setup {"username":"Owner","password":"secret1"} → 201 {"username":"owner"};
    // Set-Cookie contains "sibyl_session=", "HttpOnly", "SameSite=Lax", "Path=/", "Max-Age=2592000", not "Secure".
    // GET /me with it → {"username":"owner"}. GET /setup → false. POST /setup again → 409 already_set_up.
}
#[tokio::test] async fn wrong_password_then_rate_limit() {
    // 5× POST /login owner/wrong → 401 bad_login; 6th with secret1 → 429 rate_limited;
    // clock.advance(900_001) → 200 and a cookie. Unknown user → 401 bad_login.
}
#[tokio::test] async fn logout_and_expiry_end_the_session() {
    // logout → 204, cookie Max-Age=0; /me with old cookie → 401.
    // new login; clock.advance(SESSION_MS + 1) → /me 401.
}
#[tokio::test] async fn accounts_need_a_login_and_unique_names() {
    // POST /accounts without cookie → 401; with: {"username":"guest","password":"secret2"} → 201;
    // "GUEST" → 409 username_taken; GET /accounts → {"accounts":["guest","owner"]}; guest can log in.
}
#[tokio::test] async fn credentials_rules() { /* "12345" → 422 bad_password; 129 chars → bad_password;
    "a b", "", 33 chars → 422 bad_username */ }
#[tokio::test] async fn passwords_are_argon2id() { /* accounts.password_hash starts with
    "$argon2id$v=19$m=19456,t=2,p=1$" (R39) and does not contain "secret1"; two accounts with the same password have
    different hashes (random salt) */ }
#[tokio::test] async fn login_demands_json() { /* call_raw POST /login "text/plain" → 415, json error "not_json";
    call_raw POST /login "application/json" body "{" → 400, error "bad_json" (R41) */ }
#[tokio::test] async fn a_device_token_is_not_a_web_login() { /* Bearer token of a device row inserted directly →
    GET /me 401 */ }
```

- [ ] **Step 2: Run `cargo test --locked --test accounts`.** Expected: FAIL.
- [ ] **Step 3: Implement** (R23–R25, R27, R39–R41, R49). Login purges expired sessions. `POST /setup` checks
  "no account yet" and inserts under one store lock (two racing first visits cannot both win). Never log a password,
  cookie or token.
- [ ] **Step 4: Glossary:** Account (a web app login: user name and password; all accounts see the same data),
  Web session (the 30-day login cookie `sibyl_session`).
- [ ] **Step 5: Run `cargo test --locked`.** Expected: all PASS.
- [ ] **Step 6: Commit** `git add server docs/GLOSSARY.md && git commit -m "feat(server): accounts, login, web sessions"`

---

### Task 6: Pairing and device tokens

**Files:**
- Create: `server/src/pairing.rs`, `server/src/store/devices.rs`, `server/src/api/pairing.rs`,
  `server/tests/pairing.rs`
- Modify: `server/src/api/mod.rs` (routes; `AppState` gains `pub pairing: Arc<Pairing>`), `server/src/auth.rs` (use
  `store::devices`), `server/tests/common/mod.rs` (`async fn device_token(&self, name: &str) -> String`: code via
  the web, then `/pair`), `docs/GLOSSARY.md`

**Interfaces:**
- Consumes: `AccountAuth`, `DeviceAuth`, `random_hex`, `sha256_hex`.
- Produces:
  - `pairing`: `pub struct Pairing` (a `Mutex<Option<ActiveCode { code, expires_at_ms, wrong: u32 }>>`) with
    `issue(&self, now_ms: i64) -> (String, i64)` (code, expires_at_ms = now + 600_000) and
    `redeem(&self, code: &str, now_ms: i64) -> bool` (true consumes it; a wrong code adds 1 to `wrong`, the 5th voids
    it; expired → false).
  - `store::devices`: `create(c, name, token_hash, now_ms) -> Result<i64>`, `by_token(c, token_hash) ->
    Result<Option<i64>>` (not revoked), `touch(c, id, now_ms)`, `list(c) -> Result<Vec<DeviceRow>>`,
    `revoke(c, id, now_ms) -> Result<bool>`; `pub struct DeviceRow { pub id: i64, pub name: String, pub created_at_ms:
    i64, pub last_seen_ms: Option<i64>, pub revoked: bool }` (Serialize).
  - Routes: `POST /pairing-codes`, `POST /pair`, `GET /device`, `GET /devices`, `DELETE /devices/{id}` (Contract
    table; R38). `name`
    1–64 characters else 422 `bad_name`; unknown device id → 404 `not_found`.

- [ ] **Step 1: Write the failing tests** (`tests/pairing.rs`)

```rust
#[tokio::test] async fn pairing_code_trades_for_a_token() {
    // POST /pairing-codes (cookie) → 201, code matches ^[0-9]{6}$, expires_at_ms == T0 + 600_000.
    // POST /pair {"code", "name":"SIBYL 4848S040"} → 201 {"token": 64 hex, "device_id": 1};
    // the token works: GET /api/v1/device with Bearer → {"device_id":1,"name":"SIBYL 4848S040"}.
    // Same code again → 401 bad_code.
    // devices.token_hash == sha256_hex(token). The store is in memory, so dump it: `VACUUM INTO
    // temp_dir()/dump.db` under the lock, read the file's bytes: the token's text is not in them (the hash is).
    // The reply has the same keys and JSON types as protocol/fixtures/pair-response.json.
}
#[tokio::test] async fn code_expires_after_ten_minutes() { /* advance(600_001) → 401 bad_code */ }
#[tokio::test] async fn five_wrong_codes_void_the_code() { /* 5 wrong (a code != issued) → 401 each; the right code
    → 401 bad_code; a new code works */ }
#[tokio::test] async fn a_new_code_replaces_the_old() { /* issue c1, issue c2; c1 → 401; c2 → 201 */ }
#[tokio::test] async fn pairing_codes_need_a_web_login() { /* no auth → 401; device Bearer → 401 */ }
#[tokio::test] async fn revoked_device_is_locked_out() {
    // GET /devices → one device, revoked false, last_seen_ms T0 after a call. DELETE /devices/1 → 204;
    // Bearer → 401 on GET /device; GET /devices shows revoked true; DELETE /devices/99 → 404.
}
#[tokio::test] async fn bad_device_name() { /* "" and 65 chars → 422 bad_name; the code survives a bad name */ }
```

- [ ] **Step 2: Run `cargo test --locked --test pairing`.** Expected: FAIL.
- [ ] **Step 3: Implement** (R23, R25, R26, R40). The name is checked before the code, so a bad name does not
  count as a wrong code. `redeem` compares with R40's constant-time fold. Never log a code or token.
- [ ] **Step 4: Glossary:** Pairing code (the 6 digits the web app shows for 10 minutes; typed on the device, traded
  once for a device token), Device token (the device's secret for the sync API; the server keeps only its hash; revoked
  from the web app).
- [ ] **Step 5: Run `cargo test --locked`.** Expected: all PASS.
- [ ] **Step 6: Commit** `git add server docs/GLOSSARY.md && git commit -m "feat(server): pairing codes and device tokens"`

---

### Task 7: Sync API: push, pull, Home Assistant options

**Files:**
- Create: `server/src/api/sync.rs`, `server/src/store/ha_options.rs`, `server/tests/sync_api.rs`
- Modify: `server/src/api/mod.rs` (routes; `DefaultBodyLimit::max(MAX_BODY_BYTES)` on `/sync`,
  `MAX_HA_OPTIONS_BYTES` on `/ha-options`)

**Interfaces:**
- Consumes: `PushRequest::validate`, `apply_batch`, `changes_since`, `DeviceAuth`, `AnyAuth`, `Clock`, `Invalid`.
- Produces: routes `POST /api/v1/sync`, `GET /api/v1/changes`, `PUT|GET /api/v1/ha-options`;
  `store::ha_options::{put(c, body: &str, now_ms), get(c) -> Result<Option<(String, i64)>>}`.
  `/sync`: body over the limit → 413 `batch_too_large` (map axum's length-limit rejection to R28's shape);
  `Invalid` → its status, code and `index` with top-level code `invalid_record` when `index` is set (`detail` is
  exactly the field code, e.g. `"bad_id"`, as in `error-invalid-record.json`), else its own code. A batch `writer`
  equal to `server_writer` → 422 `bad_writer` (R43). Reply only after commit (R42). Malformed JSON or a missing
  envelope field → R41's `bad_json` (no `index`: serde cannot name the record). `/changes`: `since` default 0 (negative → 400 `bad_since`),
  `limit` outside 1–500 → 400 `bad_limit`, `exclude_writer` not an id → 400 `bad_writer`.

- [ ] **Step 1: Write the failing tests** (`tests/sync_api.rs`; `push(app, token, &PushRequest) -> Resp` and
  `pull(app, auth, since, exclude) -> Resp` helpers local to the file)

```rust
#[tokio::test] async fn push_needs_a_device_token() { /* none → 401; web cookie → 401; revoked → 401 */ }
#[tokio::test] async fn server_writer_is_reserved() { /* batch with writer = server_writer → 422 bad_writer, no
    "index"; max_change_no == 19 (R43) */ }
#[tokio::test] async fn push_fixture_then_pull_it_back() {
    // push fixture("push-request.json") → 200, json == fixture("push-response.json") exactly (server_time_ms T0).
    // pull since = 19 (after the seed) → json == fixture("changes-response.json") exactly.
}
#[tokio::test] async fn resent_batch_after_lost_ack_changes_nothing() {          // Review Focus 1
    // push fixture → {acked_seq:3, stored:3}; m = max_change_no; push the same bytes again →
    // {acked_seq:3, stored:0, kept:3}; max_change_no == m; set records == 2; pull since m → empty.
}
#[tokio::test] async fn future_dated_record_is_stored_and_flagged() {          // Review Focus 2
    // device A pushes X with changed_at T0 + 365 days, sent_at the same → {future:1, server_time_ms:T0};
    // get(X).changed_at_ms unchanged. Device B pushes X at T0 → kept 1 (the skewed one still wins, R12).
    // Y stored exact at T0+1000 by W_A; Y incoming approximate at T0+1000 by W_B (higher writer) → kept 1.
}
#[tokio::test] async fn two_devices_converge_whatever_the_order() {             // Review Focus 3
    // va = X at T0+1000 by A (seq 1), vb = X at T0+2000 by B (seq 1). App 1: A pushes va, B pushes vb.
    // App 2: B pushes vb, then A pushes va → A's reply kept 1. Both apps: get(X) == vb (writer B, data of vb).
    // App 1: pull(A, since 19, exclude A) → [vb]; pull(B, since 19, exclude B) → [].
}
#[tokio::test] async fn oversized_or_broken_batch_stores_nothing() {            // Review Focus 4
    // 101 records → 413 batch_too_large; 100 records each data {"note": "x" * 12_000} (> 1 MiB) → 413
    // batch_too_large (R41's too_large renamed);
    // 100 records with records[57].id = "nope" → 422, json == fixture("error-invalid-record.json"); after all three:
    // max_change_no == 19. 100 valid records → 200 acked_seq 100, stored 100.
}
#[tokio::test] async fn pull_query_is_checked() { /* limit=abc → 400 bad_query (R41); limit=0 → 400 bad_limit;
    limit=501 → 400; since=-1 → 400
    bad_since; exclude_writer=xyz → 400 bad_writer; no auth → 401; web cookie → 200 */ }
#[tokio::test] async fn ha_options_keep_the_latest() {
    // GET (cookie) → {"options":null,"updated_at_ms":null}. PUT (device) protocol/fixtures/ha-options.json → 204;
    // clock +1000, PUT {"media_players":[]} → 204; GET → {"options":{"media_players":[]},"updated_at_ms":T0+1000}.
    // PUT [1,2] → 422 bad_options; PUT with cookie → 401; PUT 300 KiB → 413 too_large.
    // GET with a device Bearer → 200 too.
}
```

- [ ] **Step 2: Run `cargo test --locked --test sync_api`.** Expected: FAIL.
- [ ] **Step 3: Implement `api/sync.rs` and `store/ha_options.rs`.** `/sync` = validate → `apply_batch(now)` →
  `PushResponse { server_time_ms: now, .. }`. `/changes` excludes nothing unless asked.
- [ ] **Step 4: Run `cargo test --locked`.** Expected: all PASS.
- [ ] **Step 5: Commit** `git add server && git commit -m "feat(server): sync push, pull and Home Assistant options"`

---

### Task 8: Stats data points

**Files:**
- Create: `server/src/stats/{mod.rs,days.rs,history.rs,training_days.rs,muscle_groups.rs,exercises.rs}`,
  `server/src/api/stats.rs`, `server/tests/stats.rs`
- Modify: `server/src/api/mod.rs`, `server/tests/common/mod.rs` (helper below), `protocol/README.md` (the stats
  replies), `docs/GLOSSARY.md` (Range, New best, Bucket, Volume)

**Interfaces:**
- Consumes: `all_of_kind`, `AnyAuth`, `seed_id`.
- Produces:
  - `stats::days`: `#[derive(Copy, Clone, Eq, Ord, …)] pub struct Day(pub i32)` (days since 1970-01-01) with
    `parse(&str) -> Option<Day>` (strict `YYYY-MM-DD`, real dates only), `Display` (`YYYY-MM-DD`),
    `from_ms_utc(ms: i64) -> Day`, `week_start(self) -> Day` (Monday), `month_start(self) -> Day`, `plus(self, days: i32) -> Day`.
  - `stats::Range` enum `W4, W12, M6, Y1, All` with `parse(&str) -> Option<Range>` and
    `first_week(self, today: Day, first_training_day: Option<Day>) -> Day` (R21).
  - `stats::history`: `pub struct History { … }` with `load(c: &Connection) -> Result<History, StoreError>` holding
    exercises (id → name, primary, secondary, equipment, dumbbells, hidden), counted sets per R22 (`exercise_id, session_id, day, weight_g,
    reps, logged_at_ms`) and `weekly_target` (R37).
  - `training_days(h: &History, range: Range, today: Day) -> TrainingDays`,
    `muscle_groups(h, range, today) -> MuscleGroups`, `exercise_list(h, range, today) -> ExerciseList`,
    `exercise_series(h, id: &str, range, today) -> Option<ExerciseSeries>` — Serialize structs giving exactly:
    - training-days: `{"range":"12w","target":2,"weeks":[{"start":"2026-10-05","count":0,"fulfilled":false,"days":[]},…]}`
      one entry per week, oldest first, empty weeks included.
    - muscle-groups: `{"range","weeks":[{"start","groups":{"chest":{"main":3,"helping":0},…}}]}`, every week of the
      range, only non-zero groups, only the 12 keys of the Contract (other keys in data are ignored); main = counted sets whose exercise's primary is the group; helping = sets where it is secondary.
    - exercises: `{"range","exercises":[{"exercise_id","name","sessions":6,"last":{"day","weight_g","reps"}|null}]}`
      sorted by name; every exercise not hidden, plus hidden ones with sessions in range; `last` per R46.
    - exercise series: `{"exercise_id","name","range","sessions":6,"bucket":"session"|"month","points":[{"day",
      "weight_g","reps","volume_g","best"}]}`; top set = highest `weight_g`, then more reps, then earlier
      `logged_at_ms`; `volume_g` = Σ weight_g × reps × dumbbells of the session's counted sets of that exercise
      (R45); sessions in time order per R46; month buckets take
      the month's top set, sum the volume, `day` = the month's first day, `best` if any session in it was a best.
  - Routes (either auth): `/api/v1/stats/training-days`, `/muscle-groups`, `/exercises`, `/exercises/{id}`; query
    `range` (default `12w`, unknown → 400 `bad_range`), `today` (default `Day::from_ms_utc(now)`, bad → 400
    `bad_today`); unknown exercise → 404.
  - `tests/common`: `fn log_session(&self, day: &str, sets: &[(&str /*exercise id*/, i64 /*weight_g*/, i64 /*reps*/)]) -> String`
    (one batch as `W_DEV`: a new session (random id, `day`, `started_at_ms` T0) and its sets (`set_no` 1…,
    `logged_at_ms` = `changed_at_ms`), applied with `store::records::apply_batch` directly under the store lock — no
    HTTP, no token; `TestApp` gains `seq: AtomicI64` so `seq` and `changed_at_ms` = T0 + seq keep increasing across
    calls; returns the session id). Tests that need exact times (hidden sessions, later sets) build records with
    `rec`/`batch` instead.

- [ ] **Step 1: Write the failing tests** (`tests/stats.rs`; `BENCH`, `ROWS`, `DEADS` = the seed ids; `today=2026-12-24`)

```rust
#[test] fn day_arithmetic() { /* parse("2026-12-24").week_start() == "2026-12-21"; "1970-01-01" week_start
    "1969-12-29"; parse("2026-02-30") None; parse("2026-2-3") None; "2024-02-29" ok; month_start of 2026-12-24 =
    2026-12-01; from_ms_utc(T0) == "2026-12-24" */ }
#[tokio::test] async fn training_days_count_start_days_once() {
    // sessions: 12-21 (BENCH 1 set), 12-23 (ROWS 1 set), 12-14 (1 set), two on 12-07 (1 set each), one on 11-30 whose only set
    // is then hidden, one on 11-23 with no sets.
    // range=4w → weeks start 11-30, 12-07, 12-14, 12-21; counts 0, 1, 1, 2; fulfilled only 12-21;
    // 12-21 days ["2026-12-21","2026-12-23"]; target 2. range=12w → 12 weeks, first "2026-10-05".
    // settings record weekly_target 3 (later change) → 12-21 not fulfilled, target 3.
}
#[tokio::test] async fn a_later_set_revives_a_hidden_session() { /* session 12-21 hidden at T0+10, then a set with
    changed_at T0+20 → 12-21 counts; with the set at T0+5 instead → not counted */ }
#[tokio::test] async fn muscle_groups_count_main_and_helping() {
    // 12-21: BENCH 3 sets, ROWS 2 sets → week 12-21 groups == {"chest":{"main":3,"helping":0},
    // "triceps":{"main":0,"helping":3},"shoulders":{"main":0,"helping":3},"back":{"main":2,"helping":0},
    // "biceps":{"main":0,"helping":2},"traps":{"main":0,"helping":2}}; other weeks {}.
}
#[tokio::test] async fn exercise_series_marks_bests_like_the_mockup() {
    // DEADS sessions: 10-05 [(52500,8),(50000,10)], 10-12 [(55000,8)], 10-19 [(55000,6),(55000,8)],
    // 10-26 [(57500,8)], 11-02 [(57500,8)], 11-16 [(60000,8)].
    // range=12w → sessions 6, bucket "session", weights [52500,55000,55000,57500,57500,60000],
    // reps [8,8,8,8,8,8], best [false,true,false,true,false,true]; points[0].volume_g == 920_000.
    // range=4w (from 11-30) → 0 points, sessions 0; exercises list: Deadlifts sessions 6 at 12w with last
    // {"day":"2026-11-16","weight_g":60000,"reps":8}; Bench press sessions 0, last null; 15 entries.
    // exercises list at range=4w: Deadlifts sessions 0, last null (R46).
    // ROWS (dumbbell, no "dumbbells" field) one session 12-21 [(20000,10)] → its point's volume_g == 400_000 (R45).
}
#[tokio::test] async fn long_series_bucket_by_month() {
    // DEADS one set per day 2026-08-27 … 2026-12-24 (120 sessions, weight = 40000 + day index × 100) →
    // range=all: bucket "month", 5 points with days 08-01, 09-01, 10-01, 11-01, 12-01, sessions 120;
    // range=12w → bucket "session" (≤ 100 points: 81).
}
#[tokio::test] async fn stats_query_and_auth() { /* range=2w → 400 bad_range; today=2026-13-01 → 400 bad_today;
    /exercises/<unknown id> → 404; no auth → 401; device Bearer → 200; range=all with no sessions →
    one week (12-21) */ }
#[tokio::test] async fn sets_without_session_or_exercise_are_skipped() { /* a set whose session_id is unknown, and
    one whose exercise_id is unknown → no training day, no muscle group; a set with "weight_g":"heavy" skipped */ }
```

- [ ] **Step 2: Run `cargo test --locked --test stats`.** Expected: FAIL.
- [ ] **Step 3: Implement `stats/` and `api/stats.rs`** (R19–R22, R37). `days.rs` uses the civil-from-days algorithm
  (no date crate). Records are read under the store lock, computed after it is released.
- [ ] **Step 4: Glossary:** Range (the period a stats view covers: 4W, 12W, 6M, 1Y, ALL; weeks start Monday and end
  with the current week); New best (a session whose top set is heavier than every earlier session's top set of that
  exercise; the first session is not one); Bucket (how a per-exercise series groups its points: per session, or per
  calendar month past 100 points). Change Volume to "Weight × reps summed; a dumbbell exercise counts every dumbbell
  (8 kg × 10 with two dumbbells = 160 kg)" (R45).
- [ ] **Step 5: Run `cargo test --locked`.** Expected: all PASS.
- [ ] **Step 6: Commit** `git add server protocol docs/GLOSSARY.md && git commit -m "feat(server): stats data points"`

---

### Task 9: Config, backup, Docker image and the container smoke test

**Files:**
- Create: `server/src/config.rs`, `server/src/store/backup.rs`, `server/tests/backup.rs`, `server/Dockerfile`,
  `server/Dockerfile.dockerignore`, `server/compose.yaml`, `server/docker/cargo-config.toml`,
  `server/tools/docker-build.sh`, `server/tools/smoke.sh`
- Modify: `server/src/main.rs`, `server/README.md`, `ARCHITECTURE.md` (server modules, protocol files),
  `docs/DEVELOPMENT.md` (a "Server" section: test, vendor, build, smoke, run)

**Interfaces:**
- Consumes: everything above.
- Produces:
  - `config`: `pub struct Config { pub data_dir: PathBuf, pub listen: SocketAddr }`,
    `Config::from_vars(get: impl Fn(&str) -> Option<String>) -> Result<Config, String>` (R33 defaults; bad listen →
    Err), `Config::from_env()`; `db_path(&self) -> PathBuf` (`<data>/workout.db`), `backup_dir(&self)`.
  - `store::backup`: `pub fn backup_once(c: &Connection, dir: &Path, day: &str) -> Result<PathBuf, StoreError>`
    (`workout-<day>.db`, replaced if it exists, R44; creates `dir` when missing), `pub fn prune(dir: &Path, keep:
    usize) -> std::io::Result<usize>` (removes the oldest exact `workout-YYYY-MM-DD.db` names beyond `keep`, R44).
  - `main`: config → `Store::open` → `ensure_seeded` → backup now and every 24 h (tokio interval, `keep` 7) →
    `axum::serve` with graceful shutdown on SIGTERM and Ctrl-C; start-up line
    `workoutd <version> listening on <addr>, data <dir>`.
  - Image `sibyl-workoutd:local`: build stage `FROM rust:1-alpine` (`WORKDIR /src/server`, copy `server/` and
    `protocol/`, cargo config to `/src/server/.cargo/config.toml`, `cargo build --release --offline --locked`);
    runtime `FROM alpine:3`, user `workout` uid 10001, `/data` owned by it, `ENV WORKOUT_DATA_DIR=/data
    WORKOUT_LISTEN=0.0.0.0:8787`, `EXPOSE 8787`, `VOLUME /data`, `HEALTHCHECK CMD wget -qO-
    http://127.0.0.1:8787/api/v1/health || exit 1`, entrypoint `/usr/local/bin/workoutd`.
  - `Dockerfile.dockerignore`: `*`, then `!server`, `!protocol`, then `server/target`, `server/data`,
    `server/web/node_modules`.
  - `compose.yaml`: service `workoutd`, `image: sibyl-workoutd:local`, `pull_policy: never`, build context `..`
    with `dockerfile: server/Dockerfile`, `ports: ["8787:8787"]`, volume `workout-data:/data`,
    `restart: unless-stopped`. (Build with `tools/docker-build.sh`, not `compose build`, so the network stays off.)
  - `docker-build.sh`: refuses (exit 1, message) when `server/vendor` is missing, when `rust:1-alpine` or `alpine:3` is
    not local, or when the rust image's env lacks `RUST_VERSION=1.100.1`; then
    `docker build --network=none -f server/Dockerfile -t sibyl-workoutd:local <repo root>`; prints the image size.
  - `smoke.sh`: runs `workoutd-smoke` (`-p 127.0.0.1:18787:8787`, a fresh named volume `workoutd-smoke-data`),
    waits ≤ 20 s for health, then with curl + jq: setup `smoke`/`secret1` (cookie jar in a `mktemp -d`), pairing
    code, pair, push `protocol/fixtures/push-request.json` (expects `acked_seq` 3), pull `since=0` (expects 22
    records), `GET /api/v1/stats/training-days?range=4w&today=2026-12-24` (expects the 12-21 week `count` 1),
    `docker restart`, pull again (22, data survived), `docker exec` checks `/data/backup/workout-*.db` exists and the
    server process runs as uid 10001 (`docker exec workoutd-smoke stat -c %u /proc/1` prints `10001`; `id -u` would
    only show the exec's user); always removes the container and the volume (trap); last line `SMOKE OK`. R48: no
    token, cookie or code is printed (capture them in variables, print only status lines).

- [ ] **Step 1: Write the failing tests** (`tests/backup.rs`, plus config tests in the same file)

```rust
#[test] fn config_defaults_and_overrides() { /* no vars → data_dir "/data", listen 0.0.0.0:8787,
    db_path "/data/workout.db"; WORKOUT_LISTEN "127.0.0.1:9000" → that; "nonsense" → Err */ }
#[test] fn backup_is_a_readable_copy() { /* seeded file store; backup_once(dir, "2026-12-24") → dir/workout-2026-12-24.db;
    Store::open(that) → count 19, then drop it; hide a record in the source; second call same day → Ok, replaces it
    (the new copy shows the record hidden); no "*.tmp" left in dir */ }
#[test] fn prune_keeps_the_newest_seven() { /* 9 files workout-2026-12-16 … -24.db, plus "notes.txt",
    "workout-2026-12-01.db-wal" and "workout-2026-12-02.db.tmp" → prune(7) == 2; remaining oldest .db is
    workout-2026-12-18.db; the three other files kept */ }
```

- [ ] **Step 2: Run `cargo test --locked --test backup`.** Expected: FAIL.
- [ ] **Step 3: Implement `config.rs`, `store/backup.rs`, `main.rs`.** Backups run on the blocking pool
  (`spawn_blocking`) under the store lock; a failed backup logs and the server keeps running.
- [ ] **Step 4: Run `cargo test --locked`.** Expected: all PASS. Then run the binary locally:
  `WORKOUT_DATA_DIR=$(mktemp -d) WORKOUT_LISTEN=127.0.0.1:18788 cargo run --locked` in the background,
  `curl -s 127.0.0.1:18788/api/v1/health` → `{"ok":true,…}`, stop it.
- [ ] **Step 5: Write the Docker files and scripts (R48; the Dockerfile copies `server` to `/src/server` and
  `protocol` to `/src/protocol`, because `seed.rs` includes `../../protocol/seed.json`); `bash -n` all three scripts;
  commit** (this task has two commits: this one and Step 7's)
  `git add server ARCHITECTURE.md docs/DEVELOPMENT.md && git commit -m "feat(server): config, backups, offline Docker image, smoke test"`
- [ ] **Step 6: Build and smoke-test through the queue** (needs the commit):

```bash
Q=~/.claude/skills/caw-orchestrator/scripts/test-queue
id=$($Q enqueue --repo /Users/caw/git/esp32-workout-server --commit HEAD --label server-smoke \
  --setup "server/tools/vendor.sh" --cmd "server/tools/docker-build.sh && server/tools/smoke.sh")
$Q wait "$id" --tail 40
```

  Expected: exit 0, log ends with `SMOKE OK`, image size printed (≈ 15–25 MB). On failure: read the full log
  (`$Q result "$id" --tail 200`), fix, commit, enqueue again.
- [ ] **Step 7: Docs.** `server/README.md`: run (`docker compose -f server/compose.yaml up -d` after
  `tools/docker-build.sh`), env vars, port, volume, backups, first visit = setup page (plan 5; until then
  `POST /api/v1/setup` with curl), pairing flow; `ARCHITECTURE.md`: the server module table and `protocol/` files;
  `docs/DEVELOPMENT.md`: the commands. Commit `git commit -am "docs(server): run, build and smoke-test"`.

---

## After the last task (controller)

Whole-branch review, then merge `server-core` into `main` and push to `origin`; update `docs/RESUME.md`. The owner's
real data volume is made by the first `docker compose up` on the home server; that step and the first account are the
owner's (they type the password). Port 8787 on the Mac is held today by the probe container `workout-probe`
(RESUME "Toolchain"): tell the owner it must be stopped before that first `compose up`; agents never stop it.
