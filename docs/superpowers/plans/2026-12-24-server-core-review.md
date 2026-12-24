# Server core plan: review changelog (2026-12-24)

Review of `2026-12-24-server-core.md` against the spec, REQUIREMENTS (P1, Y3, Y9), GLOSSARY, OWNER-ROUTINE,
STATS-AUDIT and the machine (cargo 1.100.1 + clippy, crate cache, `rust:1-alpine` RUST_VERSION 1.100.1 and `alpine:3`
local, buildx 0.39, the earlier offline probe's vendor tree). All fixes are edits to the plan; new decisions are
rulings R39–R50.

Counts: 2 blocker, 9 important, 28 minor. Fixed: 2 + 9 + 24 = 35. Skipped: 4 minor.

## Blockers

| Finding | Fix |
| --- | --- |
| Argon2 salt: the usual `argon2::password_hash::rand_core::OsRng` does not exist in this dependency set (password-hash's `rand_core` 0.6 has no `getrandom` feature; checked in the vendored Cargo.toml), so Task 5 does not compile from the canonical example, and the plan freezes dependencies | Fixed: R39, a 16-byte salt from `rand::rng()` through `SaltString::encode_b64`; parameters pinned |
| Task 6 test "the token text is nowhere in the database file dump", but `TestApp` is in memory: there is no file | Fixed: `VACUUM INTO temp_dir()/dump.db`, then search the bytes |

## Important

| Finding | Fix |
| --- | --- |
| Fixture values left open (record ids, times, `server_time_ms: …`, changes-response, pair, error, ha-options), though the firmware will test against them | Fixed: exact contents in Task 2; Task 7 compares push-response, changes-response and error-invalid-record exactly |
| Exercise `volume_g` ignores the dumbbell count; STATS-AUDIT (owner-approved) says "exercise volume (both dumbbells)", E6 says the weight is per dumbbell | Fixed: R45 (`dumbbells` field, default 2 for dumbbell equipment), test line, Volume entry in the glossary |
| Argon2 parameters "the crate's defaults": not pinned, not tested | Fixed: R39 (Argon2id v19, m=19456, t=2, p=1); test checks the PHC prefix and that the salt differs |
| Login "same answer" for a wrong name and a wrong password, but only a known name runs argon2: timing gives user names away | Fixed: R39, an unknown name verifies against a dummy PHC |
| P1: nothing said that `/sync` answers only after the transaction commits | Fixed: R42; Review Focus 1 names it |
| Backup "replaced if it exists": `VACUUM INTO` refuses an existing file; the test opens the backup with `Store::open` (leaves `-wal`/`-shm`), which a glob prune would count or delete | Fixed: R44 (write `.tmp`, rename; prune exact names only); both tests extended |
| `cargo clippy --all-targets -D warnings` fails on `tests/common` helpers unused by some test binaries (dead_code) | Fixed: R47, `#![allow(dead_code)]` |
| "Map axum's length-limit rejection to R28's shape" with no mechanism; `#[derive(FromRequest)]` needs axum's `macros` feature, which is off | Fixed: R41, hand-written `JsonBody<T>` / `QueryParams<T>` in Task 1 (`not_json`, `bad_json`, `too_large`, `bad_query`); tests in Tasks 5 and 7 |
| `log_session` (Task 8): HTTP or store, which token, seq across calls: unspecified | Fixed: direct `apply_batch` under the lock, `TestApp.seq: AtomicI64` |

## Minor

| Finding | Fix |
| --- | --- |
| Constant-time compare not addressed | Fixed: R40 (hash lookups, argon2 verify, constant-time fold for the code, strict bearer format) |
| A device could push with the server's writer id | Fixed: R43 + test `server_writer_is_reserved` |
| Several versions of one id in one batch (append-only outbox) not covered | Fixed: R50 + test `two_versions_in_one_batch_apply_in_order` |
| R22 wording circular ("a counted set" decides whether the session counts) | Fixed: reworded |
| Exercises list `last`: in range or all history? Order of two sessions on one day for bests | Fixed: R46 + 4w test line |
| Contract: `logged_at_ms`, `equipment` are server-read but not bold | Fixed |
| Status codes: no 404, 415/413 codes, 500; ha-options 413 code; logout without cookie; revoking twice | Fixed: Contract status line, Task 7 test |
| Login limiter window semantics, counting blocked attempts, memory | Fixed: R49 |
| User name lowercased before or after the check; lengths in bytes or chars | Fixed: R24 |
| Pairing code and token generation not stated | Fixed: R26 |
| `Cargo.toml` `[package]` missing (health test expects version 0.1.0) | Fixed: Task 1 |
| Smoke uid check with `docker exec id -u` checks the exec's user, not the server's | Fixed: `stat -c %u /proc/1` |
| Scripts must work from the queue worktree root; smoke log must not hold secrets | Fixed: R48 |
| Dockerfile copy layout needed by `include_str!("../../protocol/seed.json")` | Fixed: Task 9 Step 5 |
| Task 9 has two commits, Global says one per task | Fixed: Global note |
| Training-days test: sets of the two 12-07 sessions unstated | Fixed |
| Port 8787 on the Mac is held by `workout-probe`; the owner's first `compose up` would clash | Fixed: note in "After the last task" |
| `std::sync::MutexGuard` across `.await`; poisoned lock | Fixed: R29 |
| `bad_time` validation untested | Fixed: test case |
| Query parse failure (`limit=abc`) untested | Fixed: test case |
| Non-GET request to a non-`/api` path | Fixed: 404 JSON (Task 1) |
| Two racing first visits to `POST /setup` | Fixed: check and insert under one lock (Task 5) |
| Muscle group keys outside the 12 | Fixed: ignored (Task 8) |
| Glossary: New best, Bucket missing; Volume wording | Fixed: Task 8 Step 4 |
| Anyone on the LAN can lock the owner's name out with 5 wrong logins | Skipped: spec asks for rate limiting; LAN only; a restart clears it |
| A device a year ahead keeps winning its own later edits after its clock is fixed | Skipped: R12's accepted cost; plan 4 warns on `future` |
| The image is built for the Mac's architecture | Skipped: the probe shows the Mac is the host serving 8787 |
| `sent_at_ms` is carried but unused | Skipped: harmless, useful for plan 4 diagnostics |

## Checked and fine

- All 19 seed ids match `sha256("sibyl-seed/<kind>/<slug>")[..32]`.
- T0 = 1798106400000 is Thursday 2026-12-24 10:00 UTC; 12w starts 2026-10-05, 4w starts 2026-11-30; 08-27…12-24 is
  120 days, 10-05…12-24 is 81; first deadlift volume 920000 g; the best flags match `Stats.dc.html`'s `isBest`.
- The pinned crate majors are in the local cargo cache (axum 0.8.9, rusqlite 0.37.0 / libsqlite3-sys 0.35, argon2
  0.5.3, sha2 0.10.9, rand 0.9.5, rust-embed 8.14, tower 0.5.3, http-body-util 0.1.5); rusqlite 0.37's
  `pragma_update` accepts `journal_mode` (rows ignored).
- Offline Docker build: both base images local, `RUST_VERSION=1.100.1`, buildx present (so
  `server/Dockerfile.dockerignore` is honoured), the earlier probe built the same stack with `--network=none`.
- The five Review Focus failure modes each have a named test in their owning task.
- Sync rules against P1/Y3 and the spec: no deletes, all-or-nothing batches, `acked_seq` covers stored and lost
  records, change numbers only on a real change, pull paging cannot skip a change, seed versions compare equal.
