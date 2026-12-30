# Data safety before production: a change log, a restore tool, and security state that survives a restore

Status: design, awaiting the independent expert review (owner's rule for architecture changes). Plan:
`docs/superpowers/plans/2026-12-30-data-safety.md`. Nothing is built yet.

## Intent

The owner wants to take the app to production and asked whether there are safeguards "regarding accidental wipe or
wrong data being added to the database" (`docs/OWNER-NOTES.md`, 2026-12-30). The restore drill
(`docs/walks/2026-12-30-restore-drill.md`) showed what a restore from a daily backup does today:

- Board records come back: the board's journal is append-only and sends every own record again when the database id
  changes.
- **Everything the server wrote itself since the backup is lost**: web and MCP sets and their sessions, corrections,
  hides, exercise, routine, settings and `ha_settings` edits, uploaded pictures.
- **Security state goes back**: a removed account logs in again with its old password, a revoked MCP token works
  again, a new MCP token or account is gone.
- The board and the web disagree afterwards: the board keeps pulled versions the server no longer has, and nothing
  ever sends them back.
- The README's restore steps have 7 errors (findings 1, 3, 4, 5, 6, 7, 11) and leave room for 4 more mistakes
  (findings 8, 9, 10, and "the restore overwrites today's backup").

The owner's constraints (2026-12-30): backups and the new log may stay on the same disk (the owner copies that content
to a remote place already); a local tool is enough; plain HTTP is the normal case (not relevant here: nothing in this
design touches the browser).

## Decisions

| # | Decision | One line why |
| --- | --- | --- |
| D1 | **A server change log**: every change the owners commit is also appended, before the commit, to `<data>/changes/<log id>/<YYYY-MM-DD>.jsonl`; a restore replays the entries newer than the copy through the owners | The only option that brings back every web, MCP and board write, every picture and the security state, with no client online |
| D2 | Rejected: WAL archiving (point-in-time by shipping SQLite's WAL frames) | Page-level: replays only onto the exact file it was cut from, carries a damaged page along, needs the server to control checkpoints, and cannot keep the board's records while dropping a bad MCP edit |
| D3 | Security changes are replayed like the data (accounts made and removed, passwords changed, devices paired and revoked, MCP tokens made and revoked); every web login ends on a restore | Replay keeps revoked things revoked and changed passwords changed; logins are bookkeeping (not logged), so ending them all closes the "a logout is undone" gap at the cost of one login |
| D4 | `workoutd --restore <copy>` does the whole restore inside the binary (lock, safety copy, checks, replay, atomic swap); `server/tools/restore.sh` only lists, asks, stops, runs it, starts and waits for health | One tested code path for Docker and the plain binary; no shell `cp`/`rm` in `sh -c`, no host `sqlite3`, files made by the server's own user |
| D5 | A server lock (`<data>/workoutd.lock`) held by the serving process; `--restore` and `--downgrade-to` refuse while it is held | Finding 9: a downgrade or a restore under a running server |
| D6 | The first copy of a day stays; later changes that day are in the change log | Findings 4 and 10: a restart (or a start after a restore) after a bad change no longer replaces that day's good copy |
| D7 | Database version 4 adds `change_log_state` (the log's id and the number of the last committed entry), written in the same transaction as each logged change | Makes "which entries are committed" exact (write-ahead, then commit), gives every backup its place in the log for free, and fences out an older server that would write without logging |

## The options weighed (D1, D2)

| Option | Covers | Against it |
| --- | --- | --- |
| **A. Server change log** (chosen) | every web, MCP and board record version, every new picture, accounts, devices, MCP tokens, board HA options; also with the board off or lost; the board's pulled copies equal the replayed versions, so the two agree again | one more file per day in the volume; every owner's write path passes through one helper; disk about the size of the changes since the oldest kept backup (pictures included) |
| B. The board pushes its pulled records after "another database" | most web/MCP records, if the board pulled them | firmware, protocol and server change; no pictures, accounts or tokens; nothing written while the board was off |
| C. The web replica pushes back what the new database lacks | what one open browser had cached | several tabs and phones with stale caches; the cache empties on the first pull |
| D. Hourly backups | shrinks the window to an hour | does not close it; security state still goes back |
| E. WAL archiving (D2) | everything, to any point in time | see D2; also a new kind of file the owner cannot read, and the replay bypasses the owners |
| F. SQLite's session extension (changesets) | every row change | a new rusqlite feature (vendor and offline build change); applies rows directly, bypassing the owners (against the slice rule) |

## Goals

- G1. After a restore of any kept daily copy, with the change log intact, the server holds what it held just before
  the restore: every record version (kind, hidden, data, writer, `changed_at_ms`), every picture, the accounts with
  their passwords, the devices, the MCP tokens and the board's HA options. Web logins are the one exception (all end).
- G2. A restore never deletes anything: the live database becomes a safety copy inside the volume; a live database
  that cannot be read is kept as its raw files.
- G3. "Never lose a logged set" (REQUIREMENTS P1, Y3) holds through a restore, also a partial one (`--until`): a set
  that is not replayed comes back hidden, never gone.
- G4. One owner writes the change log, through one entry point; every committed change of an owner is in it or the
  write fails; the compiler, the boundary test and a runtime guard enforce it (section "Enforcement").
- G5. The restore is one command in Docker and with the plain binary, refuses under a running server, and needs
  nothing on the host but Docker (or the binary) and a shell.
- G6. The README's restore section matches what the tool does; the drill's 7 README errors are fixed.

## Non-goals

- No remote copy (the owner does that). No change to the API, the board, the web app or the firmware.
- No undo of a single record ("show me last week's version of this exercise"); `--until` works on time only.
- No replay across change logs (after a downgrade or a lost log a new log starts; older copies restore as they were).
- Home Assistant's session file (`home-assistant.json`) stays outside the database, its backups and the log, as today.

## The change log

### Files

```
<data>/changes/                      0700, owned by the db slice
<data>/changes/<log id>/             one folder per log (32 hex, random, made when the log starts)
<data>/changes/<log id>/2026-12-30.jsonl   0600, the entries appended on that UTC day
```

Each line is one entry, JSON, ended by `\n`:

```json
{"n": 1042, "at_ms": 1798106400000, "by": "mcp:3", "owner": "records", "kind": "versions", "body": {…}}
```

- `n`: 1, 2, 3 … within a log, no gaps; given under the store lock, so the order of `n` is the order of commits.
- `at_ms`: the server's clock when appended. `by`: the credential's `id_scope()` (`web:<account id>`, `mcp:<token id>`,
  `device:<id>`), or `seed`, `restore`, `setup`, `pairing`. Only for reading the log (`--list-changes`); replay ignores it.
- `owner` and `kind` say which owner replays it; `body` is that owner's own JSON, which `db` never reads.

| owner | kind | body | Replayed as |
| --- | --- | --- | --- |
| `records` | `versions` | `{"records": [Record…]}`: every version the write stored (the ones that won), whole: id, kind, `changed_at_ms`, approx, writer, seq, hidden, data | `store::apply_records` (the conflict rule; no credential, no content rules, as a push) |
| `pictures` | `added` | `{"id", "bytes": <base64>, "created_at_ms"}` (only a new picture) | insert unless stored; no size limit (it fit when made); the id must equal the bytes' id |
| `accounts` | `created` | `{"id", "username", "password_hash", "created_at_ms"}` | insert with that id |
| `accounts` | `password` | `{"id", "password_hash"}` | set the hash |
| `accounts` | `removed` | `{"id", "username"}` | delete (its web sessions and MCP tokens go by cascade, as live) |
| `devices` | `paired` | `{"id", "name", "token_hash", "created_at_ms"}` | insert with that id |
| `devices` | `revoked` | `{"id", "at_ms"}` | revoke (keeps an earlier time) |
| `mcp_access` | `created` | `{"id", "name", "account_id", "account_stamp", "token_hash", "created_at_ms"}` | insert with that id (`sqlite_sequence` follows) |
| `mcp_access` | `revoked` | `{"id", "at_ms"}` | revoke |
| `home_assistant` | `options` | `{"body": <the options object>}` (only when the body changed) | store the body |
| `log` | `void` | `{"from": n, "to": n}` | nothing: entries `from..=to` never committed |
| `log` | `restored` | `{"copy", "copy_n", "until_ms" or null, "dropped": [[a, b]…], "db_id"}` | nothing itself; its `dropped` ranges stay dropped in every later replay |

Password and token **hashes** are in the log, as they are in the database and its backups; never a password or a
token. The log is the same kind of secret as the database: 0700/0600, inside the volume, copied with it.

### Writing: write-ahead, then commit

All changes that matter go through one helper of the db slice, `Locked::write`:

1. begin a transaction; run the owner's closure, which does its SQL and returns `(T, Vec<Change>)`;
2. if the closure changed rows (`Connection::total_changes()` moved) and returned no change: roll back and fail with
   `StoreError::Internal("unlogged write")` (the runtime guard, G4);
3. if there are changes and the store has a log: give each the next `n`, append the lines, `fsync` the file (and its
   folder when the file is new); on any error roll back and fail (`StoreError::Io`), so the database never gets ahead
   of the log;
4. set `change_log_state.n` to the last `n` in the same transaction; commit;
5. a failed commit appends `log/void` for those entries (best effort; the start check below covers a crash).

The log lives inside the store's mutex beside the connection, so an append is under the store lock by construction: no
second lock, no change to the lock order. A refused write (stale, invalid, a repeat that stores nothing) has no change
and appends nothing. Bookkeeping writes (web sessions, `devices.last_seen_ms`, `mcp_tokens.last_used_ms`,
`ha_options.updated_at_ms`) go through `Locked::bookkeeping`, which logs nothing; they are exactly the backup digest's
bookkeeping lists (`BOOKKEEPING_TABLES`, `BOOKKEEPING_COLUMNS`), plus the new `change_log_state`.

A failed log write fails the request with 500 `internal` (as any store error today): the board keeps the batch in its
journal and sends it again, the web outbox keeps the write and tries again. Nothing is lost; the server says
`change log: <error>; write refused` in its log.

The seed (`apply_seed`) is logged like any write (it stores nothing on most starts).

### Starting: which log, and which entries are void

`Store::open_for_server(path, backup_dir, changes_dir, day)` opens the log after the migrations:

| Database's `change_log_state` | Log folder | What happens |
| --- | --- | --- |
| no row (a new database, or one that came back from `--downgrade-to 3`) | any | a new log: new id, `n` 0, the row written |
| `(id, n)` | `<id>/` with last entry `n` | go on |
| `(id, n)` | last entry `m > n` | append `log/void {from: n+1, to: m}`: those were written ahead and never committed |
| `(id, n)` | last entry `m < n`, or no folder | a new log, and a line in the server log: `change log <id> ends at <m> but the database is at <n>: a new change log starts; older copies restore as they were` |

A torn tail (bytes after the last `\n`, from a power cut) is cut first, as the board's journal does (GLOSSARY "Torn
tail"); it was never committed (write-ahead, then commit).

### Every copy knows its place

`change_log_state` is a table, so `VACUUM INTO` carries it into every copy: the daily backups, the copy before a
migration and the safety copy. A copy with `(id, n)` is **covered** when the current log is `id` and holds every entry
after `n` (no gap). The backup digest leaves the table out (it moves with every logged change, which also changes what
the digest counts).

### Keeping and pruning

At each daily backup, after `prune`: a day file of the current log is removed when every entry in it is at or below
the smallest `n` among the kept daily backups of that log; folders of other logs are removed when no kept daily backup
names them. Today's file always stays. When no kept daily backup has a place in the log (the first days after the
upgrade), 8 days of files are kept. The safety copies and the copies before a migration are not counted: after a week
they may be "not covered" and restore as they were (`--list-backups` says so).

### Database version 4

`migrations/0004_change_log.sql`: `CREATE TABLE change_log_state (id INTEGER PRIMARY KEY CHECK (id = 1), log_id TEXT
NOT NULL, n INTEGER NOT NULL);` Owner: `db`. `0004_change_log.down.sql`: `DROP TABLE change_log_state;`. A version-3
server refuses a version-4 database ("database is version 4, this server knows up to 3"), so a server that does not log
cannot write into a logged database unnoticed; the way back is `--downgrade-to 3` (or `2`: the steps run in one
transaction, 4 → 3 → 2), after which the next logging server starts a new log. The copy before the migration
(`workout-pre-v4-<day>.db`) is made as today.

## Restore

### `workoutd --restore <copy> [--until <time> | --no-replay | --replay-all] `

`<copy>` is a name in `<data>/backup/`: a day `YYYY-MM-DD` (= `workout-YYYY-MM-DD.db`), `before-restore-<stamp>`,
`pre-v<N>-<day>`, or the whole file name. A `/` or `..` is refused. Steps, all inside the binary, which runs as the
server's user (in Docker: `docker compose run --rm --no-deps workoutd --restore …`, uid 10001, umask 077):

1. **Refuse** (exit 1, nothing changed) when: the server lock is held ("the server is running: stop it first"); the
   data folder is not owned by this user ("run as the server's user"); the copy is missing; its `PRAGMA
   integrity_check` is not `ok` (opened read-only, immutable); its version is above `SCHEMA_VERSION`; or the change log
   does not cover it and neither `--no-replay` nor `--until` was given ("the change log does not cover <copy>: what was
   written after it cannot come back; run again with --no-replay to restore it as it was").
2. **Safety copy** of the live database: `backup/workout-before-restore-<YYYYMMDDTHHMMSSZ>.db`, made as a backup
   (through a `.tmp`, `VACUUM INTO`, no `db_id`, 0600; it carries its place in the log). Never pruned, never compared
   by the daily skip; listed by `--list-backups`; removed by hand. When the live database cannot be read, its files
   (`workout.db`, `-wal`, `-shm`, `-journal`) are copied as they are into `backup/damaged-<stamp>/` instead.
3. **Build the restored database beside the live one**: copy the chosen copy to `<data>/workout.db.restore`
   (0600), open it with `Store::open_for_restore` (migrations run; no copy before them: the chosen copy is that; the
   current log is attached without the start check, which would call the entries after the copy `void`), build the
   owners on it, and replay (next section). Then set its `change_log_state.n` to the log's last entry, write the
   reasserted versions, end every web login, append `log/restored`, run `PRAGMA quick_check`, close (checkpoint: no
   `-wal` left). The live database is opened only for the safety copy, without the log, and closed before this step:
   one store at a time appends.
4. **Swap**: close the live database; remove a leftover `workout.db-wal`, `-shm`, `-journal` (already kept by step 2
   when it was damaged); `rename` `workout.db.restore` over `workout.db` (one folder, so atomic). A failure before the
   rename removes the `.restore` files and leaves the live database as it was (exit 2). The entries appended in step 3
   are then ahead of the live database's `n` and become `void` at the next start, as any uncommitted entry.
5. **Print** the summary: the copy, the safety copy, the new `db_id`, how many entries were replayed per owner and how
   many dropped, the accounts, devices and MCP tokens now live, and "every web login has ended". Exit 0, or 3 when some
   entries could not be replayed (each one printed with its `n`, owner and the error; the rest were replayed).

### Replay

Entries of the current log with `n` above the copy's `n`, in order, without:

- the `void` ranges;
- the `dropped` ranges of every `restored` entry above the copy's `n` (an earlier restore's choice stays);
- the dropped entries of this restore (below).

Each entry goes to its owner's replay entry point (`owner` field), which writes it through `Locked::replay(n, …)`: the
same transaction rules, `change_log_state.n` set to that `n`, nothing appended (the entry is already in the log).

**Modes** (only server-written record versions can be dropped; device record versions, pictures, accounts, devices,
MCP tokens and HA options are always replayed):

| Mode | Server-written record versions after the copy | For |
| --- | --- | --- |
| default (a daily copy, the copy before a migration) | all replayed | a damaged or lost database |
| `--until <time>` | replayed up to `<time>` (`at_ms` ≤ it), dropped after | wrong data written after a known time (a bad MCP run) |
| `--no-replay` | all dropped | going back to the copy as it was, for the server's own edits |
| default for a `before-restore-…` copy | all dropped (as `--no-replay`); `--replay-all` replays them | undoing a restore |

Why the board's records are never dropped: the board sends every own record again after the restore anyway; dropping
them would only make the server and the board fight. A wrong board set is corrected on the board, as today.

**Dropped versions must not come back from a client.** The board and the web hold the dropped versions they pulled,
and the board keeps a pulled version that beats the one it pulls next (the drill: 17 records only on the board). So
after the replay, for every record id touched by a dropped entry, the records owner writes one new server version
(`Records::reassert`), logged like any write:

- the record is stored: its stored data and hidden flag again, at time `max(now, newest dropped changed_at_ms + 1,
  stored changed_at_ms + 1)`, so it beats every copy a client holds;
- the record is not stored (the dropped entry made it): the newest dropped version, **hidden**, at that time. A set
  logged on the web or by MCP after `<time>` is so kept, hidden everywhere, and SHOW brings it back (G3).

**Security without a covering log** (`--no-replay` on a copy the log does not cover): every MCP token is revoked
(each one logged), every web login ends, and the summary lists the accounts and devices with "an account removed, a
password changed or a device revoked since <copy> is back as it was then: check these". Devices are not revoked (the
owner would have to pair the board again on the device).

### Listing

- `workoutd --list-backups`: every file in `backup/` that is a copy (daily, before restore, before a migration), newest
  first: name, size, records, sets, pictures, accounts, and the change log ("covered: 37 changes after it" or "not
  covered: restores as it was"). Reads the copies (immutable) and the log only, so it also runs while the server runs.
- `workoutd --list-changes <copy>`: the entries after that copy, one line each: `n`, UTC time, who (account name, MCP
  token name, device name), owner and a short summary ("2 sets, 1 session", "exercise Skull crushers", "MCP token
  removed"). For picking `--until`.

Times on screen and in `--until` are UTC, `YYYY-MM-DDTHH:MM[:SS]Z`, as the backups' names are UTC days.

### `server/tools/restore.sh`

```
server/tools/restore.sh                         list the copies
server/tools/restore.sh --changes <copy>        what came after a copy
server/tools/restore.sh <copy> [--until <time> | --no-replay | --replay-all] [--yes]
  Docker (default): [--compose-file <file>] [--project <name>]   default server/compose.yaml, service workoutd
  Plain binary:     --binary <path> --data <dir> [--url <http://host:port>]
```

Docker: lists (`run --rm --no-deps workoutd --list-backups`), shows the chosen copy's row, asks `Restore <copy>? The
server stops for it. [y/N]` (unless `--yes`), `stop`s the service and checks `ps --status running -q` is empty, runs
`run --rm --no-deps workoutd --restore …`, then **always** `start`s the service again (the live database is consistent
after every exit code: restored, or untouched), waits up to 60 s for `exec -T workoutd wget -qO-
http://127.0.0.1:8787/api/v1/health`, and prints the server's lines since the start (`backup …`). Exit: the restore's
code, or 4 when health did not come.

Plain binary: the script cannot know how the server is run, so it does not stop or start it; the binary refuses while
the server holds the lock. It runs `WORKOUT_DATA_DIR=<dir> <binary> --list-backups` and `--restore …`, says "start
workoutd again", and with `--url` waits up to 120 s for `<url>/api/v1/health`.

Nothing is written outside the volume (or `--data`); nothing goes into the repo (finding 5).

### The server lock

`<data>/workoutd.lock` (0600), held with `File::try_lock` (std) by the serving process from before the database opens
until it exits; the kernel lets it go when the process dies, so a crash leaves no stale lock. `--restore` and
`--downgrade-to` take it too and refuse when it is held. In Docker both containers share the volume and the VM's kernel,
so the lock holds across them. A mixed setup (a host binary and a container on one bind mount) is not supported.

### Daily backups

- The first copy of a day stays: when `workout-<today>.db` exists, the backup is skipped with `backup skipped:
  workout-<today>.db is kept; later changes are in the change log`. Otherwise as today: written when the content
  differs from the newest copy, 7 kept, oldest first.
- So a start after a restore never replaces today's copy (finding 4), and a restart after a bad change keeps the day's
  good copy (finding 10).
- The digest also leaves out `change_log_state`.

## Enforcement (G4)

The slice rule: one owner writes, through one entry point. Here the owner of `<data>/changes/` is `db`
(`slices/db/change_log.rs`); its entry points are `Locked::write` (append, then commit) and `Locked::replay` (commit
without append). What makes every committed change pass through them:

1. **Compiler.** `change_log` is a private module of `db`; `Locked::write`, `Locked::replay`, `Locked::bookkeeping`,
   `Change` and `WriteTx` are `pub(in crate::slices)`. Adapters cannot reach any of it.
2. **Boundary test, new rules** (`server/tests/slice_boundaries.rs`, each with a passing and a failing fixture):
   - rule 9: `.transaction(`, `.unchecked_transaction(`, `.savepoint(`, `Transaction::new` and `.commit()` only in
     `src/slices/db/`: a slice cannot commit around the log;
   - rule 10: in a slice's `store.rs`, a function whose body holds a write statement (rule 4's `INSERT`, `UPDATE`,
     `DELETE`, `REPLACE`) takes `&WriteTx` or `&Bookkeeping`; a `&Bookkeeping` function writes only a table in
     `BOOKKEEPING_TABLES` or a column in `BOOKKEEPING_COLUMNS` (made `pub` in `slices/db/backup.rs` so the test reads
     the same lists);
   - rule 11: file writes (`File::create`, `OpenOptions`, `fs::write`, `fs::rename`, `fs::remove_file`, `fs::copy`,
     `create_dir`, `DirBuilder`, `set_permissions`, `try_lock`) only in `src/slices/db/{backup.rs, change_log.rs,
     files.rs, lock.rs}` and `src/slices/home_assistant/session_file.rs`;
   - rule 12: a `replay` or `reassert` entry point is called only from `src/slices/restore/`;
   - `ALLOWED` gains `restore ──► db, records, pictures, accounts, devices, mcp_access, home_assistant` and
     `api ──► restore` (`src/main.rs` is in the `api` role); `OWNERS` gains `change_log_state ──► db`.
3. **Runtime guard.** `Locked::write` fails a closure that changed rows and returned no change, in every test of every
   write that exists today.
4. **Replay proof.** `server/tests/restore.rs` calls every write entry point once on a server with a log, after a
   backup, then restores that backup and compares the content digest and every table (less bookkeeping) with the
   state before the restore. A write that logs too little or the wrong body fails it.

## Slices after this

| Slice | Owns | New entry points |
| --- | --- | --- |
| `db` | `meta`, `change_log_state`, the database file, the backups, **the change log, the server lock** | `Store::open_for_server(path, backup_dir, changes_dir, day)`; slices only: `Locked::{write, replay, bookkeeping}`, `Change`, `WriteTx`, `Bookkeeping`, `change_log::Reader` (entries after a place, coverage), `files::{safety_copy, build_beside, swap_in}`; `ServerLock::take(data_dir)`; `downgrade` takes the lock and goes several versions down |
| `records` | as today | `replay(&LoggedChange)`, `reassert(ids, dropped)` |
| `pictures`, `accounts`, `devices`, `mcp_access`, `home_assistant` | as today | each `replay(&LoggedChange)`; `accounts::end_all_logins()` (bookkeeping); `mcp_access::revoke_all()` (logged) |
| **`restore`** (new, no tables) | nothing | `Restore::list_backups`, `list_changes`, `run(RestoreRequest) -> RestoreReport`; writes only through the owners |

`main.rs` gains `--list-backups`, `--list-changes <copy>`, `--restore <copy> [mode]`, takes the server lock before it
opens the database, and keeps `--downgrade-to <n>` (now behind the lock).

## Owner questions (each has a default the plan builds)

| # | Question | Default built |
| --- | --- | --- |
| Q1 | Should a restore end every web login, so everyone logs in once more? | Yes: a logout since the copy cannot come back that way; the web keeps unsent writes and sends them after the login |
| Q2 | A copy the change log does not cover (older than about a week, or after a downgrade): end every MCP token too? Revoke the devices? | MCP tokens: yes (cheap to make again). Devices: no, listed with a warning (pairing the board again is work on the device) |
| Q3 | With `--until`, what happens to a web or MCP set logged after that time? | It comes back hidden (SHOW restores it); never gone (P1) |
| Q4 | The first copy of a day stays and later changes that day live in the change log. OK? | Yes |
| Q5 | `--until` times and the backup list in UTC? | Yes, `YYYY-MM-DDTHH:MMZ`, as the backup names |
| Q6 | Safety copies (`workout-before-restore-…`) are never pruned: remove by hand? | Yes, as the copies before a migration |

## Risks

- **A write path forgets to log.** The runtime guard catches a closure that writes and returns nothing; the replay
  proof catches a wrong body; rules 9 and 10 stop a commit or a write statement around the helper.
- **The log is lost or cut.** Detected at start (the database is ahead of the log): a new log starts and older copies
  say "not covered". A restore of an uncovered copy needs `--no-replay`, so it never claims to bring back what it cannot.
- **Disk full.** The log write fails before the commit: the write is refused and retried by the board or the web; the
  restore's safety copy or build fails before the swap and changes nothing.
- **fsync cost.** One extra `fsync` per write under the store lock; the server is sized for one home (OWNER-NOTES
  2026-12-29) and writes are a few per minute.
- **Restoring a copy made between an earlier restore's copy and that restore** replays later writes onto data that
  restore dropped; the result is still complete (nothing is lost, the dropped data stays in that copy) but mixed.
  Rare; `--list-changes` shows the `restored` entries.
- **Replay of an entry fails** (should not happen: entries were committed once on the same lineage): reported with its
  `n`, the rest replayed, exit 3; the safety copy undoes the restore.

## Drill findings and where each is answered

| Finding | Answer |
| --- | --- |
| 1 README gives the wrong reason for the loss | README rewritten: the board keeps and resends its records; with the change log nothing written since the copy is lost |
| 2 Web/MCP writes lost, the board keeps showing them | D1 replay; `reassert` for `--until` |
| 3 Revoked MCP tokens and removed accounts come back | D3 |
| 4 Restoring an older copy overwrites today's backup | D6 |
| 5 The safety copy lands in the git checkout | the safety copy is made by the binary inside the volume |
| 6 A hand copy copied back stops the server | no hand copy: the binary writes every file as the server's user |
| 7 The README puts the safety copy after the commands | the README's steps are the tool's; the safety copy is the tool's step 2 |
| 8 An outbox write lands as an orphan | the session is replayed, so the set has its session |
| 9 `--downgrade-to` runs under a running server | D5 |
| 10 A restart after a bad change replaces today's copy | D6 |
| 11 The README's bookkeeping list misses MCP tokens | README fixed ("an MCP token's last-used time") |

The slices spec's line "Restoring a backup stays only for a damaged file (a backup can be a day old, and sets the
board sent since are gone from its journal)" (`2026-12-29-server-slices-and-mcp-design.md`, "Upgrade and rollback") is
corrected to point here.
