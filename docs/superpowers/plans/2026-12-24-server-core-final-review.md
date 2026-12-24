# Final whole-branch review: plan 2 "server core" (3b3c7e5..5a4275f)

Reviewer: opus, read-only. I read the diff in passes:

1. store (records, mod, backup, devices, accounts, ha_options) and the migration;
2. api (mod, sync, accounts, pairing, extract, stats, web, health), auth.rs, pairing.rs, protocol.rs, conflict.rs,
   error.rs, ids.rs, seed.rs;
3. main.rs, config.rs, Dockerfile, the dockerignore, compose.yaml, the cargo config, tools/*.sh;
4. stats/*, the test list, server/README.md, protocol/README.md, the fixtures, and the ledger with task reviews 3, 5, 6, 7, 8
   and 9.

Cross-checks:

- I recomputed every seed id in `protocol/seed.json` with Python: all 19 follow R17, and every exercise and routine
  id the seed refers to exists.
- I read firmware plan 3b (`docs/superpowers/plans/2026-12-24-firmware-domain.md` on main): its seed lines and its
  record and data-key lines.
- `cargo test --locked` (once): **82 passed, 0 failed** (accounts 17, backup 6, health 4, pairing 10,
  protocol_fixtures 4, seed 5, stats 10, store_open 4, store_records 12, sync_api 10).
- I did not run clippy or fmt (the ledger records both clean at 5a4275f) and did not run docker.

## Strengths

- **The never-lose core is right and minimal.**
  - Push → store → pull is one `std::sync::Mutex<Connection>`, so commit order equals `change_no` order.
  - `apply_batch` is one transaction with `synchronous=FULL`. The reply is built only after `tx.commit()?`
    (records.rs:109-134, sync.rs:46-58).
  - A resent batch is a full tie in `wins`, so the result is kept, nothing is bumped and the same `acked_seq` comes
    back.
  - `change_no = max+1` never reuses a number (rows are never deleted, and `UNIQUE` backs this up).
  - Paging takes `limit+1` rows for `more`. `next` is taken before the `exclude_writer` filter, so a row changed
    mid-pull moves past every earlier cursor and is never skipped.
  - Each of these is pinned by a test: `identical_resend_is_kept_without_bump`,
    `resent_batch_after_lost_ack_changes_nothing`, `paging_never_skips_a_change`,
    `exclude_writer_still_advances_next`, `a_failing_record_rolls_the_whole_batch_back` (SQL trigger),
    `two_devices_converge_whatever_the_order`.
- **Every route has the auth the Contract names.**
  - Auth: health, setup, login, logout and pair need none. me, accounts, pairing-codes, devices and the DELETE need
    web. device, sync and PUT ha-options need a device. changes, GET ha-options and stats take either.
  - The auth extractor comes before the body extractor, so a request without auth never gets a parse error back.
  - `AnyAuth` never falls back from a bearer header to a cookie.
- **Secrets.**
  - Only hashes are stored: argon2id PHC strings, and SHA-256 of session and device tokens.
  - Tokens are shape-checked before any lookup, and every comparison is constant-time.
  - The only secret ever logged is `setup token: …` (main.rs:44), and only when the server made the token itself.
    `internal error: {e}` carries rusqlite errors, which hold no bound values.
  - smoke.sh moves every credential through stdin and 0600 files.
- **Seeds**: ids match R17 exactly. Seeding is atomic with `meta.seeded`. Plan 3b's corrected slugs (`routine-a`,
  `routine-b`, `main`, `main`, `exercise/<picture>`) match seed.json.
- **Errors**: one `ApiError` shape, and R41's extractors (`JsonBody`, `QueryParams`, `PathParam`) keep axum's
  plain-text rejections out.
- **Backups**: `VACUUM INTO` a `.tmp` file, then a rename. Pruning is strict about names. Files are 0600 under
  `umask 077`, and the server refuses to start when a file can't be tightened.
- **Offline image**: `--network=none`, vendored crates, `--locked --offline`, and the Rust version checked. The
  image is about 6 MB.

## Issues

### Critical (Must Fix)

None.

### Important (Should Fix)

**I-1. The Contract and the code disagree on the error body of a bad record, and some codes are missing from
protocol/README.md.**

- Where: protocol/README.md "Push" and "Endpoints"; the code is at api/sync.rs:36-41, api/pairing.rs:36-42,
  api/sync.rs:80-91 and api/sync.rs:106-111.
- What's wrong with the bad-record reply:
  - The README says "Any other fault → 422 with the `code` below and, for a record fault, its `index`".
  - The code instead sends `{"error":"invalid_record","detail":"bad_id","index":57}`. The table's code goes in
    `detail`, and `error` is always `invalid_record` (only `fixtures/error-invalid-record.json` shows this).
  - A firmware author reading the prose will match `error == "bad_id"` and never see it.
- Codes the routes plan 4 calls return but the README never names:
  - `/pair`: 422 `bad_name` (1–64 characters, checked before the code).
  - `/changes`: 400 `bad_since`, `bad_limit` and `bad_writer`.
  - `PUT /ha-options`: 422 `bad_options` (not an object), 413 `too_large`.
- The check order also differs (deferred T7 minor 1): the server-writer test runs after `validate()`, while the
  README says the batch writer is checked before the records.
- Why it matters: plan 4 is written against this README.
- Fix (docs only):
  - Say that a record fault is `error: "invalid_record"`, `detail: <code>`, `index`, and that a batch fault is
    `error: <code>`.
  - List the codes above.
  - Reword the order: "…batch writer (the seed writer here; the server's own writer after the records)", or pass
    the server writer into `validate`.

**I-2. Firmware plan 3b's record envelope and data keys differ from the Contract, and the session record has no
`day`.**

- Where: firmware plan 3b on main, lines 53-56 and 308-314.
- What differs:
  - Envelope: plan 3b has `changed_at` in seconds and `approximate`; the Contract has `changed_at_ms` and `approx`.
  - Kind names: plan 3b says `chip`; the Contract reserves `weight_chip`.
  - Exercise: `short_name` and `dumbbell_count` against `short` and `dumbbells`.
  - Routine: `entries` and `variant_position` against `items` with `{"variant_block":true}`.
  - Session: `variant_index` and `started_at` against `variant` and `started_at_ms`, and there is no **`day`**.
  - Set: `set_number` and `logged_at` against `set_no` and `logged_at_ms`.
- Why it matters:
  - The server's stats read session `day` (R19). A session without it is dropped (stats/history.rs:98-102), so
    every graph and the training-day count would be empty.
  - A `dumbbell_count` field is ignored, so the volume falls back to the equipment default.
  - Plan 3b's ruling, "if `protocol/fixtures/records/` … already exist … their field names win", only helps if plan
    2 is on main when 3b Task 3 runs. That is not guaranteed today, because main has moved on without plan 2.
- Fix:
  - Merge plan 2 before 3b Task 3 starts.
  - Patch 3b's "Records" and "Data keys" lines to the Contract's names: ms times, `approx`, `weight_chip`, session
    `day` = the Stockholm local date at start.
  - This is not a server code change.

**I-3. Handle and weight-chip seeds exist only in plan 3b, and `meta.seeded` keeps them out of the server for good.**

- Where: seed.rs:27-35, protocol/seed.json, plan 3b lines 319 and 354.
- What's wrong:
  - Plan 3b seeds a handle ("Dumbbell handle", 1.25 kg × 2) and two chip records (`handle/default`, `chip/2.5`,
    `chip/0.5`). seed.json, R17's "single source for both sides", has neither.
  - A device never pushes seed records (R17), so the web app (plan 5, "edit weight chips") would never see them
    until the device edits one.
  - Adding them to seed.json later won't reach a database that is already seeded, because `ensure_seeded` returns
    early once `meta.seeded` is set.
- Fix, before the server's first real deployment. Either:
  - (a) add the `handle` and `weight_chip` seed records to seed.json now (data fields from 3b: handle
    `name weight_g count is_default`, chip `weight_g count`, plus the exercises' `handle_id` if 3b keeps it); or
  - (b) apply the seed set on every start and drop the early return.
- Option (b) is safe by the conflict rule:
  - Seed versions have time 0, so any stored edit or hide is later and wins.
  - An identical seed record is a full tie and is kept.
  - Nothing is resurrected, and seed records added later reach old databases.
  - `seeding_happens_once_and_never_resurrects` would change to "re-seeding resurrects nothing".
- I recommend (b) plus (a).

**I-4. Restoring a backup silently breaks pull cursors and acks (route to plan 4; not a merge blocker).**

- Where: the Contract's `/changes` and `/sync`; server/README.md "Data and backups".
- What goes wrong:
  - A restored backup has a lower `max(change_no)` than the cursors devices hold. New changes get numbers ≤ a
    device's `since` and are never pulled until the numbers pass it.
  - `next = since`, `more = false` gives the device no signal.
  - Records acked after the backup are gone from the server, but the device has advanced its acked number and
    won't resend them.
  - Up to 24 h of sets would be missing from the graphs while the device still holds them.
- Fix (additive to the Contract, so plan 4 can do it, but decide it when plan 4's Contract section is written):
  - Add a random `db_id` (in `meta`, made with the database) to the `/changes` and `/sync` replies.
  - A device that sees a new `db_id` resets `since` to 0 and resends its whole journal. The server's comparison
    makes that harmless.
  - Add the restore steps (deferred T9 minor 5) to the README.

### Minor (Nice to Have)

1. **api/mod.rs:58: a wrong method gets a bare 405** with an empty body, against "every error body is
   `{"error","detail"}`" (axum 0.8.9 needs `Router::method_not_allowed_fallback`). The firmware won't hit it.
   Route: plan 5.
2. **protocol/README.md Endpoints** has smaller gaps:
   - `/logout`'s auth column says "web", but it needs none (it always answers 204).
   - `/setup` and `POST /accounts` can answer 422 `bad_username` or `bad_password`; `/accounts` also 409
     `username_taken`.
   - Route: plan 5, or fold into I-1.
3. **stats/exercises.rs:89 (deferred T8 minor 1)**: `weight_g * reps * n` and the sums are unchecked on opaque
   values. A huge value wraps silently in release (`overflow-checks` is off). Use `saturating_mul` and
   `saturating_add`. Route: before merge (one line).
4. **compose.yaml and server/README.md (deferred T9 minors 2 and 3)**:
   - compose doesn't pass `WORKOUTD_SETUP_TOKEN` through, so the README's env table is wrong under compose.
   - "The container `workoutd`" is really `server-workoutd-1`.
   - The owner follows these on the first deployment. Route: before merge (docs).
5. **Dockerfile:9**: `alpine:3` is a floating local tag. docker-build.sh checks the Rust image's version but not
   the runtime base, so two builds can differ in their runtime layer. Pin both images by digest, or check the
   alpine version as the Rust one is checked. Route: plan 5.
6. **Dockerfile:16**: the healthcheck hard-codes port 8787 although `WORKOUT_LISTEN` can change it (T9 minor 7).
   Route: plan 5.
7. **store/backup.rs:111-119 (T9 minor 6)**: a failed backup leaves `workout-<day>.db.tmp` for good, because
   prune ignores `.tmp`. A restart also replaces that day's good copy with the current state. Route: plan 5.
8. **api/sync.rs:126 (T7 minor 2)**: a stored HA options body that doesn't parse becomes `"options": null` instead
   of a logged 500. Route: plan 5.
9. **A 422 for one record blocks the outbox for good.** The whole batch is refused, and `acked_seq` is a single
   high-water mark. The record isn't lost (it stays in the journal), but nothing after it syncs.
   - The Contract should say what a device does with a record fault, for example: push records `[..index]` alone
     so they are acked, then show a sync error naming the record.
   - Route: plan 4.
10. **Monthly series (deferred T8)**: `all` capped at 520 weeks can produce up to 121 monthly points, not the spec's
    ~100. The device must size for 121. Route: plan 4 (state it in the Contract).
11. **Any paired device may push under another's writer id (deferred T7).** This doesn't break never-lose, because
    the server keeps no per-writer state. Route: a later ruling (plan 4).
12. **argon2 runs on the async worker (T5 minor 1)**: about 50 ms per login on one worker. It is accepted under
    R29/R39. Route: plan 5, if ever.
13. **store/records.rs:47-54, 83 (T3 minor 1)**: `same_content` can never decide anything, because `wins` already
    keeps the stored version on a full tie. It is harmless; delete it or keep it as a guard. Route: plan 5.
14. **Test gaps** (T7 minor 3; T8 minors 2-3; T9 minor 1):
    - `error == "unauthorized"` is not asserted on the 401s;
    - no unauthenticated `PUT /ha-options` test;
    - the month-bucket volume sum is not asserted;
    - no hidden-exercise list case;
    - no unit test for `only_owner_writes`.

    Route: plan 5.

## Triage of the ledger's deferred minors and rulings

**Must fix before merge** (all docs except one line of code):

- T2 README gaps and T7 minor 1 (the bad_writer order): fold into I-1.
- T8 minor 1: saturating volume (Minor 3).
- T9 minors 2 and 3: compose and README setup token, container name (Minor 4).

Also before merge: the I-3 decision, and the I-2 merge order plus the 3b patch.

**Plan 4 (firmware sync client):**

- I-4 together with T9 minor 5 (restore steps, `db_id`);
- T7 device → writer binding (Minor 11);
- T8 monthly ≤ 121 points (Minor 10);
- the outbox-blocking 422 (Minor 9);
- the T6 redeem order: keep as is. Fail-closed is right; add a comment.

**Plan 5 (web app):**

- T5 minor 1 (argon2 with `spawn_blocking`);
- T5 weak `dummy_ready` test;
- T6 minors 4-6;
- T7 minors 2-3;
- T8 minors 2-5;
- T9 minors 1, 6 and 7;
- the bare 405;
- the accounts codes in the README;
- the alpine pin.

**Rulings: all stand.**

- seed.json wins for plan 3b. It stands, but its text still needs the I-2 and I-3 patch.
- One implementer at a time: process only.
- The accepted username tell after more than 1024 unknown names: one owner on a LAN; fine.
- Cleartext on the LAN, with Tailscale for remote use: matches the spec.
- The symlink and TOCTOU hardening stop (a symlinked `workout.db` is accepted): the data volume belongs to the
  container; fine.

## Declined to judge

- **CSRF on cookie routes**: there is no CSRF token. `SameSite=Lax`, the JSON-only bodies and the lack of CORS cover
  the bodiless POSTs (`/pairing-codes`, `/logout`). Set aside as plan 5's web concern.
- **Performance of `History::load`** (every record of 4 kinds per stats request, under the store lock): at about
  2,600 sets a year it is fine for R29's tiny load. Not measured.
- **Whether the seed content (equipment, sets × reps) matches the owner's wishes**: the ledger's ruling and its
  handover item cover this. I checked ids and referential integrity, not taste.
- **Docker build reproducibility, bit for bit**: not judged beyond Minor 5. I may not run docker.
- **Firmware plan 3b's own design** beyond its seed and record lines (the task told me to read only those): I-2 and
  I-3 come from those lines.

## Assessment

**Ready to merge: With fixes**

**Reasoning:**

- The server's never-lose and never-duplicate path, its auth and its secret handling are correct, and they are
  pinned by tests that exercise the real failure modes.
- What remains before merge:
  - the Contract text the firmware will be written against (I-1);
  - the cross-plan alignment of record names and seeds (I-2, I-3);
  - a one-line overflow guard and the deployment docs.

None of it touches the sync core.
