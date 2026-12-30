# Data safety before production: a change log, a restore tool, and security state that survives a restore

Status: design revised after the expert review (`.superpowers/reviews/2026-12-30-data-safety-review.md`, verdict
"build after fixes"; every finding is answered in "Review findings" at the end). Nothing is built yet. Two plans:

- **Plan 1** (`docs/superpowers/plans/2026-12-30-data-safety.md`), enough for production: the server lock, the change
  log, every owner through it, the boundary rules, the first copy of a day kept, `--restore` in its default and
  `--no-replay` modes with the safety copy and the swap, `--list-backups` and removing a safety copy, `restore.sh`, the
  README, drill runs A (plain binary) and D (Docker).
- **Plan 2** (`docs/superpowers/plans/2026-12-30-data-safety-2.md`, outline only), "undo wrong data": `--until` (or
  `--undo-token`, owner question Q7), reassert, dropped ranges, undoing a restore, `--list-changes`; built on a log that
  has already run in production, with its own drill runs B and C.

Each section below says **[plan 1]** or **[plan 2]** where it is not all plan 1.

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
- The board and the web disagree afterwards: the board keeps pulled versions the server no longer has.
- The README's restore steps have 7 errors (findings 1, 3, 4, 5, 6, 7, 11) and leave room for more mistakes (findings
  8, 9, 10).

The owner's constraints (2026-12-30): backups and the new log may stay on the same disk (the owner copies that content
to a remote place already); a local tool is enough; plain HTTP is the normal case (nothing here touches the browser).

## Decisions

| # | Decision | Plan | One line why |
| --- | --- | --- | --- |
| D1 | **A server change log**: every change the owners commit is also appended, before the commit, to `<data>/changes/<log id>/<YYYY-MM-DD>.jsonl`; a restore replays the entries newer than the copy through the owners | 1 | The only option that brings back every web, MCP and board write, every picture and the security state, with no client online |
| D2 | Rejected: WAL archiving | — | Page-level: replays only onto the exact file it was cut from, carries a damaged page along, needs the server to control checkpoints, cannot keep the board's records while dropping a bad MCP edit |
| D3 | Security changes are replayed like the data; every web login ends on a restore | 1 | Revoked things stay revoked, changed passwords stay changed; logins are bookkeeping, so ending them all closes "a logout is undone" for one login |
| D4 | `workoutd --restore <copy>` does the whole restore inside the binary; `server/tools/restore.sh` lists, asks, stops, runs it, starts and waits for health | 1 | One tested path for Docker and the plain binary; no shell `cp`/`rm`, no host `sqlite3`, files made by the server's own user |
| D5 | A server lock (`<data>/workoutd.lock`); `--restore` and `--downgrade-to` refuse while it is held | 1 | Drill finding 9 |
| D6 | The first copy of a day stays; later changes that day are in the change log | 1 | Drill findings 4 and 10 |
| D7 | Database version 4 adds `change_log_state` (log id, last committed entry, server writer), written in the same transaction as each logged change | 1 | Makes "which entries are committed" exact, gives every copy its place in the log, fences out a server that would write without logging |
| D8 | **The design depends on `PRAGMA synchronous = FULL`** (set in `Store::init` today) and on one connection under one mutex; a test pins the pragma | 1 | Only then does "an entry above the database's `n`" mean "never committed" after a power cut, and `n` order equal commit order |
| D9 | Writes are refused at runtime outside the log's helpers: the connection is `query_only` except inside them, and bookkeeping runs under an SQLite authorizer limited to the bookkeeping columns | 1 | Text rules alone cannot force every write through the log (review Important 2) |
| D10 | `--until`, reassert, dropped ranges, undoing a restore, `--list-changes` | 2 | Only "undo wrong data" needs them; the drill's losses and an accidental wipe are closed without them (review Important 5) |

## The options weighed (D1, D2)

| Option | Covers | Against it |
| --- | --- | --- |
| **A. Server change log** (chosen) | every web, MCP and board record version, every new picture, accounts, devices, MCP tokens, board HA options; also with the board off or lost; the board's pulled copies equal the replayed versions | one more file per day in the volume; every owner's write path passes through one helper; disk about the size of the changes since the oldest kept backup (pictures included) |
| B. The board pushes its pulled records after "another database" | most web/MCP records, if the board pulled them | firmware, protocol and server change; no pictures, accounts or tokens; nothing written while the board was off |
| C. The web replica pushes back what the new database lacks | what one open browser had cached | several tabs and phones with stale caches; the cache empties on the first pull |
| D. Hourly backups | shrinks the window to an hour | does not close it; security state still goes back |
| E. WAL archiving (D2) | everything, to any point in time | see D2; a new kind of file the owner cannot read; the replay bypasses the owners |
| F. SQLite's session extension | every row change | a new rusqlite feature that applies rows directly, bypassing the owners |

## Goals

- G1. After a restore of any covered copy in the default mode, the server holds what it held just before the restore:
  every record version (kind, hidden, data, writer, `changed_at_ms`), every picture, the accounts with their passwords,
  the devices, the MCP tokens and the board's HA options. Web logins are the one exception (all end).
- G2. A restore never deletes anything: the live database becomes a safety copy inside the volume; a live database
  that cannot be read is kept as its raw files.
- G3. "Never lose a logged set" (REQUIREMENTS P1, Y3) holds through a restore: no swap happens while an entry failed
  to replay (unless the owner says `--accept-partial`); `--no-replay` still replays every `set` and `session` version
  (re-review R1); plan 2's partial modes bring a dropped set back hidden.
- G4. One owner writes the change log, through one entry point; a committed change of an owner is in the log or the
  write fails; enforced at runtime (D9), by the compiler and by the boundary test ("Enforcement").
- G5. One command in Docker and with the plain binary; refuses under a running server; needs nothing on the host but
  Docker (or the binary) and a shell.
- G6. The README's restore section matches what the tool does; the drill's 7 README errors are fixed.

## Non-goals

- No remote copy (the owner does that). No change to the API, the board, the web app or the firmware.
- No undo of a single record. No replay across change logs: after a downgrade, a lost log or a partial restore a new
  log starts, and older copies restore as they were.
- Home Assistant's session file (`home-assistant.json`) stays outside the database, its backups and the log.

## The change log [plan 1]

### Files

```
<data>/changes/                            0700, owned by the db slice
<data>/changes/<log id>/                   one folder per log (32 hex, random, made when the log starts)
<data>/changes/<log id>/GENERATION         0600, the log's generation, then `unreadable <folder>` lines and an
                                           `incomplete-listing` line when it was numbered past what it could not read
<data>/changes/<log id>/2026-12-30.jsonl   0600, entries appended while that file is the current day file
<data>/changes/.new-<log id>/              a log being started; never read; removed by the next start
```

**A log starts atomically**: built in `.new-<id>/` (`GENERATION`, then entry 1, each `fsync`ed), renamed to `<id>/`,
then `changes/` `fsync`ed. An interrupted start leaves only a `.new-*` folder (review I1).

**The order of logs is explicit, never the clock** (the Pi has no clock of its own and can step back): a new log's
generation is one more than the highest readable one in `changes/` (1 for the first). Pruning never removes
`GENERATION`. **A start never refuses over the order** (the server must keep taking sets): a folder without a readable
generation is quarantined, the new log numbered past the readable ones and naming it (`GENERATION`, its `started`
body `unreadable`, a server line with "quarantined"); an entry of `changes/` that cannot be read at all marks the new
log `incomplete-listing` (`started` body `incomplete_listing: true`). Only `changes/` that cannot be listed at all
stops a start. Where the newest log is needed (a restore whose live database cannot be read), it is the highest
generation; a folder that cannot be listed, one without a readable generation, two logs with the same generation, a log
with no readable entry, a log that names a present folder as unreadable, or an `incomplete-listing` log beside another
is an error, and the copy then counts as not covered (`--no-replay` only, every MCP token revoked). A restore with a
readable live database takes its log from the live database and never needs the order.

Each line is one entry, JSON, ended by `\n`:

```json
{"n": 1042, "at_ms": 1798106400000, "by": "mcp:3", "owner": "records", "kind": "versions", "body": {…}}
```

- `n`: 1, 2, 3 … within a log, given under the store lock, **never used twice** (a failed write's number stays used:
  its line is voided, below). The order of `n` is the order of commits.
- `at_ms` = `max(the last entry's at_ms, now)`, and the day file is `max(the last file's day, the UTC day of now)`: a
  clock stepped back at boot (a host without a clock chip) never writes into an older, maybe pruned, file.
- `by`: the credential's `id_scope()` (`web:<account id>`, `mcp:<token id>`, `device-writer:<writer>`), or `seed`,
  `restore`, `setup`, `pairing`. For reading the log only; replay ignores it (plan 2's undo uses it).
- `owner` and `kind` say which owner replays it; `body` is that owner's own JSON, which `db` never reads.

| owner | kind | body | Replayed as |
| --- | --- | --- | --- |
| `records` | `versions` | `{"records": [Record…]}`: every version the write stored (the ones that won), whole: id, kind, `changed_at_ms`, approx, writer, seq, hidden, data | `apply_records` (the conflict rule; no credential, no content rules, as a push) |
| `pictures` | `added` | `{"id", "bytes": <base64>, "created_at_ms"}` (only a new picture) | insert unless stored; no size limit; the id must equal the bytes' id |
| `accounts` | `created` | `{"id", "username", "password_hash", "created_at_ms"}` | insert with that id |
| `accounts` | `password` | `{"id", "password_hash"}` | set the hash |
| `accounts` | `removed` | `{"id", "username"}` | delete (web sessions and MCP tokens go by cascade, as live) |
| `devices` | `paired` | `{"id", "name", "token_hash", "created_at_ms"}` | insert with that id |
| `devices` | `revoked` | `{"id", "at_ms"}` | revoke (keeps an earlier time) |
| `mcp_access` | `created` | `{"id", "name", "account_id", "account_stamp", "token_hash", "created_at_ms"}` | insert with that id (`sqlite_sequence` follows) |
| `mcp_access` | `revoked` | `{"id", "at_ms"}` | revoke |
| `home_assistant` | `options` | `{"body": <the options object>}` (only when the body changed) | store the body |
| `log` | `started` | `{"server_writer", "covers_copy": <file name> or null, "reason"}`: always entry 1 of a log | nothing; gives the restore the server writer, and makes `covers_copy` covered from 0 |
| `log` | `void` | `{"from": n, "to": n}` | nothing: entries `from..=to` never committed |
| `log` | `restored` | `{"copy", "copy_n", "mode", "db_id"}` (plan 2 adds `"dropped": [[a, b]…]`, `"until_ms"`) | nothing |

Password and token **hashes** are in the log, as they are in the database and its backups; never a password or a
token. The log is the same kind of secret as the database: 0700/0600, inside the volume. A remote copy needs
`changes/` beside `backup/`: a copy without its log is "not covered" (README).

### Writing: write-ahead, then commit

All changes that matter go through one helper of the db slice, `Locked::write(now_ms, closure)`:

1. If a `void` is pending (step 6), append it first; if that fails, the write fails (fail closed).
2. Begin a transaction with `query_only` off for its scope; run the owner's closure, which does its SQL and returns
   `(T, Vec<Change>)`.
3. If the closure changed rows (`Connection::total_changes()` moved) and returned no change: roll back and fail with
   `StoreError::Internal("unlogged write")`.
4. If there are changes and the store has a log: give each the next `n`, append the lines, `fsync` the file (and its
   folder when the file is new). Before every append (the `void` included) the file is cut back to its last `\n` if it
   does not end with one, and its length is noted; on any append error the file is cut back to that length and
   `fsync`ed (best effort), so a disk-full append never leaves half a line in the middle of the log (re-review R2).
   Then: roll back, mark those numbers used, set the pending `void` for them, and fail (`StoreError::Io`). The database
   never gets ahead of the log.
5. Set `change_log_state.n` to the last `n` in the same transaction; commit. `query_only` comes back on through a
   guard on every exit path, a panic included (re-review R3).
6. A failed commit sets the pending `void` for those entries and tries to append it at once; if that fails it stays
   pending, and **every logged write fails until it is written** (step 1). A write that cannot be logged is refused
   anyway, so this adds no new risk, and no later commit can hide an uncommitted entry behind a higher `n`.

The log lives inside the store's mutex beside the connection, so an append is under the store lock by construction: no
second lock, no change to the lock order. A refused write (stale, invalid, a repeat that stores nothing) has no change
and appends nothing.

**Bookkeeping** (web sessions, `devices.last_seen_ms`, `mcp_tokens.last_used_ms`, `ha_options.updated_at_ms`, and
`change_log_state` itself) goes through `Locked::bookkeeping(closure)`: `query_only` off and an SQLite authorizer
(rusqlite's `hooks` feature, a feature of the crate already vendored, no new dependency) that allows `INSERT`,
`UPDATE` and `DELETE` only on `BOOKKEEPING_TABLES` and `UPDATE` only of a column in `BOOKKEEPING_COLUMNS`; anything
else is `SQLITE_AUTH`. These are exactly the backup digest's lists, so "not logged" and "not counted" stay one list.
SQLite checks an authorizer when a statement is prepared, and installing one expires every prepared statement, so the
authorizer is installed on entry to `bookkeeping` and removed on exit (never left in place behind a flag): a statement
cached in `write` and reused in `bookkeeping` is prepared again under it (re-review R3).

`db_id` and `server_writer` are made when a database is opened (`Store::init`, and the restore build), never lazily:
`db_id_in` and `server_writer_in` only read. Otherwise the first write on a fresh or restored database would change a
`meta` row, and a repeated push that stores nothing would fail as an "unlogged write".

A failed log write fails the request with 500 `internal`: the board keeps the batch in its journal and sends it again,
the web outbox keeps the write and tries again. The server says `change log: <error>; write refused`.

The seed (`apply_seed`) is logged like any write (it stores nothing on most starts).

### Starting: which log, and which entries are void

`Store::open_for_server(path, backup_dir, changes_dir, day)` opens the log after the migrations and the `db_id` and
writer rows:

| Database's `change_log_state` | Log folder | What happens |
| --- | --- | --- |
| no row (a new database, the first start on version 4, or after `--downgrade-to 3`) | any | a new log: new id, entry 1 `log/started {server_writer, covers_copy}`; `covers_copy` is the `workout-pre-v4-<day>.db` this start just made, else null |
| `(id, n)` | `<id>/` ends at `n` | go on |
| `(id, n)` | ends at `m > n` | append `log/void {from: n+1, to: m}`: written ahead, never committed |
| `(id, n)` | ends at `m < n`, or no folder | a new log (`reason: "log behind the database"`), and a server line: `change log <id> ends at <m> but the database is at <n>: a new change log starts; older copies restore as they were` |

A torn tail (bytes after the last `\n`) is cut first, as the board's journal does (GLOSSARY "Torn tail"); it was
never committed. Only the start check cuts it; when it cannot, the next append does (`write_lines` cuts before it
writes), and the reader skips it meanwhile. When the `void` for entries ahead of the database cannot be written (a
full disk), the server starts with it pending and the state row at `n`: reads and pulls work, and every logged write
writes the `void` first and fails until it can. `.new-*` folders are removed first. A server's store refuses a logged
write when no log is attached (`log_required`), never commits it unlogged.

### Reading

`LogReader` reads a log read-only, also while the server appends: it skips a partial last line without cutting it,
sorts every entry by `n`, and refuses a duplicate `n` or a gap no `void` explains ("change log <id> is damaged at
<n>"). Entries in `void` ranges are left out of what it gives. It holds only each entry's number, time, owner, kind
and the few body fields the checks need (a `void`'s range, a `started` entry's writer and copy), never a picture's
bytes; a restore reads whole, from the files, only the entries it replays (review minor 7).

### Every copy knows its place

`change_log_state` is a table, so `VACUUM INTO` carries it into every copy: daily backups, the copy before a migration,
the safety copy. A copy's **place** is its `(log id, n)`; a copy made just before the first version-4 start has no
row, but is the state at `n = 0` of the log whose `started` entry names it in `covers_copy`. A copy is **covered** when
its log is the current one and the reader gives every entry after its place (no gap). The backup digest leaves the
table out (bookkeeping).

### Keeping and pruning

At each daily backup, after `prune`: a day file of the current log is removed when every entry in it is at or below
the smallest `n` among the kept daily backups of that log; folders of other logs are removed when no kept daily backup
names them. Today's file always stays. When no kept daily backup has a place in the log (the first days after the
upgrade), 8 days of files are kept. Safety copies and copies before a migration are not counted: after a week they may
be "not covered" (`--list-backups` says so).

### Database version 4

`migrations/0004_change_log.sql`: `CREATE TABLE change_log_state (id INTEGER PRIMARY KEY CHECK (id = 1), log_id TEXT
NOT NULL, n INTEGER NOT NULL);`. Owner: `db`. `0004_change_log.down.sql`: `DROP TABLE change_log_state;`. A version-3
server refuses a version-4 database ("database is version 4, this server knows up to 3"), so a server that does not log
cannot write into a logged database unnoticed. The way back is `--downgrade-to 3` (or `2`: the steps run in one
transaction, 4 → 3 → 2), **before** the older image is started: an older image alone refuses the database and, under
compose's `unless-stopped`, restarts again and again (README).

## Restore

### `workoutd --restore <copy> [--no-replay] [--accept-partial]` [plan 1]

`<copy>` is a name in `<data>/backup/`: a day `YYYY-MM-DD` (= `workout-YYYY-MM-DD.db`), `before-restore-<stamp>`,
`pre-v<N>-<day>`, or the whole file name. A `/` or `..` is refused. All steps run inside the binary, as the server's
user (in Docker: `docker compose run --rm --no-deps workoutd --restore …`, uid 10001, umask 077):

1. **Refuse** (exit 1, nothing changed) when: the server lock is held ("the server is running: stop it first"); the
   data folder is not owned by this user ("run as the server's user"); the copy is missing; its `PRAGMA
   integrity_check` is not `ok` (opened read-only, immutable); its version is above `SCHEMA_VERSION`; the log is
   damaged (reader refusal); or the log does not cover the copy and `--no-replay` was not given ("the change log does
   not cover <copy>: what was written after it cannot come back; run again with --no-replay to restore it as it was").
2. **Read the live database's place, then make the safety copy.** The live database is opened without the log; its
   `change_log_state.n` tells which entries were committed. Entries of the current log above it were never committed
   (a crash, then a restore with no start in between): the restore appends `log/void` for them before anything else.
   Then the safety copy `backup/workout-before-restore-<YYYYMMDDTHHMMSSZ>.db`, made as a backup (`.tmp`, `VACUUM INTO`,
   no `db_id`, 0600, rename, `fsync` of the folder; it carries its place). Never pruned, never compared by the daily
   skip, listed with its size, removed with `--remove-copy`. When the live database cannot be read, its files
   (`workout.db`, `-wal`, `-shm`, `-journal`) are copied as they are into `backup/damaged-<stamp>/`, the whole tail of
   the log is replayed (it favours keeping a set, P1) and the summary says "the live database could not be read: every
   change after the copy was replayed, also any that may not have been committed". The log replayed is then the
   newest log, the one with the highest generation ("Files"); a copy of an older log is not covered, and a log folder
   that cannot be read makes the copy not covered too; the summary says which log was replayed (re-review R6).
3. **Build the restored database beside the live one**: copy the chosen copy to `<data>/workout.db.restore` (0600) and
   open it with `Store::open_for_restore` (migrations run, no copy before them: the chosen copy is that; `db_id` made;
   `server_writer` set from the log's `started` entry when the copy has none; `synchronous = OFF`, since it is a
   scratch file; the current log attached without the start check). Build the owners on it and replay (next section).
   `synchronous = OFF` is set after `init` (which sets `FULL`); the pin test on `FULL` covers `open` and
   `open_for_server` only (re-review, M8's conditions). Then set `change_log_state` to the log's last entry, end every
   web login, apply the security fallback when uncovered, append `log/restored`, run `PRAGMA quick_check`. When the
   restore starts a new log (`--no-replay`, an uncovered copy), the build is then copied as a backup to
   `backup/workout-after-restore-<stamp>.db` (never pruned, like the safety copy): it carries its place in the new log,
   so the new log has a covered copy before the next day's backup (re-review R5). Checkpoint, close, `fsync` the file
   once. The live database stays closed during this step: one store at a time appends.
4. **Stop on any failure** before the swap: an entry that cannot be replayed, `quick_check`, a disk error. Exit 2,
   nothing changed: the `.restore` files are removed, the entries step 3 appended are voided (pending void as in
   "Writing"; the next start would void them too), and every failed entry is printed with its `n`, owner and error.
   `--accept-partial` lets the swap go ahead with the failed entries left out (they stay in the log and the safety
   copy); the summary lists them.
5. **Swap**: remove a leftover `workout.db-wal`, `-shm`, `-journal` (already kept by step 2 when damaged); `rename`
   `workout.db.restore` over `workout.db` (one folder, so atomic); `fsync` the folder.
6. **Print** the summary: the copy, the safety copy (or the damaged folder), the new `db_id`, entries replayed per
   owner, the accounts, devices and MCP tokens now live, "every web login has ended: log in again". Exit 0 (or 3 with
   `--accept-partial` and failed entries).

### Replay [plan 1]

The reader's entries of the current log with `n` above the copy's place, in order, `void` ranges left out (plan 2 also
leaves out dropped ranges). Each entry goes to its owner's replay entry point (`owner` field), which writes it through
`Locked::commit_replayed(n, closure)` (refused unless the store was opened by `open_for_restore`): `query_only` off and no unlogged-write guard (its rows are those of an entry already
logged; re-review R7), `change_log_state.n = n`, nothing appended. On the build file each commit costs no `fsync` (`synchronous = OFF`), so a
week of a few thousand entries replays in seconds on an SD card.

**Modes in plan 1:**

| Mode | What is replayed | Log afterwards |
| --- | --- | --- |
| default (a covered copy) | every entry | the same log goes on |
| `--no-replay` | when the log covers the copy: device record versions, pictures, accounts, devices, MCP tokens, HA options, and the server-written versions of kind `set` and `session` (re-review R1: a logged set is never lost; a wipe that hid sets stays recoverable with SHOW), and a server-written version of a record the build does not hold yet (a creation, as first made, so a set never names a missing exercise; review minor 10); nothing when it does not. The other server-written record versions (edits of exercises, routines, settings, rotation … the copy holds) are not replayed | a new log (`started` with `reason: "partial restore"`, `covers_copy` the after-restore copy): older copies then restore only as they were, so no later replay mixes the skipped versions back in |

A `--no-replay` restore of a covered copy prints "<k> web and MCP edits since the copy were not brought back; the
board and open browsers may still show some of them" (plan 2's reassert closes that).

**Security without a covering log** (`--no-replay` on an uncovered copy): every MCP token is revoked (each one logged),
every web login ends, and the summary lists the accounts and devices with "an account removed, a password changed or a
device revoked since <copy> is back as it was then: check these", and how many records the replaced database had changed
after the copy's newest change (they are only in its safety copy; review minor 12). Devices are not revoked (pairing
the board again is work on the device).

### Listing and removing [plan 1]

- `workoutd --list-backups`: every copy in `backup/` (daily, before restore, before a migration) and every
  `damaged-…` folder, newest first: name, made (UTC and local), size, records, sets, pictures, accounts, and the
  change log ("covered: 37 changes after it" or "not covered: restores as it was"). Reads the copies (immutable) and
  the log (reader) only, so it also runs while the server runs.
- `workoutd --remove-copy <name>`: removes one `before-restore-…`, `pre-v…` copy or `damaged-…` folder (never a daily
  copy: those are pruned), after printing its size. No lock needed: it does not touch the live database.
- **Local time:** the image has no time zone data and runs in UTC, so `restore.sh` passes the host's current offset
  (`WORKOUTD_LOCAL_OFFSET=$(date +%z)`) and times print as `2026-12-30 20:15 UTC (21:15 local)`. The offset is today's,
  so a copy from before a daylight-saving change may be an hour off in the local column; the UTC column is exact.

### `server/tools/restore.sh` [plan 1]

```
server/tools/restore.sh                         list the copies
server/tools/restore.sh <copy> [--no-replay] [--accept-partial] [--yes]
server/tools/restore.sh --remove <name>         remove a safety copy, a copy before a migration or a damaged folder
  Docker (default): [--compose-file <file>] [--project <name>]   default server/compose.yaml, service workoutd
  Plain binary:     --binary <path> --data <dir> [--url <http://host:port>]
```

Docker: lists (`run --rm --no-deps workoutd --list-backups`), shows the chosen copy's row, asks `Restore <copy>? The
server stops for it. [y/N]` (unless `--yes`), `stop`s the service and checks `ps --status running -q` is empty, runs
`run --rm --no-deps workoutd --restore …`, then **always** `start`s the service again (the live database is consistent
after every exit code: restored, or untouched), waits up to 60 s for `exec -T workoutd wget -qO-
http://127.0.0.1:8787/api/v1/health`, and prints the server's lines since the start. Exit: the restore's code, or 4
when health did not come.

Plain binary: the script does not stop or start the server (it cannot know how it runs); the binary refuses while the
server holds the lock. It runs `WORKOUT_DATA_DIR=<dir> <binary> --list-backups` and `--restore …`, says "start workoutd
again", and with `--url` waits up to 120 s for `<url>/api/v1/health`.

Nothing is written outside the volume (or `--data`); nothing goes into the repo (drill finding 5).

### Undo wrong data [plan 2]

Outline in plan 2; the design it builds on:

- **`--until <time>`** replays server-written record versions up to `<time>` and drops the later ones; device record
  versions, pictures and security entries are always replayed (the board resends its records anyway). `<time>` must
  carry `Z` or an explicit offset (`2026-12-30T21:15+01:00`); a time with neither is refused; the confirmation shows it
  in UTC and local time. **Owner question Q7**: drop every server-written edit after `<time>`, or only one MCP token's
  (`--undo-token <name> --since <time>`, recommended: simpler, and it never touches what the owner did by hand).
- **Reassert**: for every record id a dropped entry touched, one new server version beats every client's copy: the
  stored data again, or (when not stored) the newest dropped version **hidden**, so a set is never gone (G3). A board
  edit made offline before the restore and synced after it loses to a reassert of the same id (exercises, settings, a
  hide; never a logged set, whose new id is in no dropped entry): the README says so and the summary lists the
  reasserted ids.
- **Dropped ranges**: the `restored` entry lists the dropped entries; every later replay leaves them out, so a partial
  restore keeps the same log instead of starting a new one.
- **Undoing a restore**: restoring a `before-restore-…` copy drops that restore's own entries (`by` `restore`) and the
  server-written record versions after it, and replays device and security entries.
- **`--list-changes <copy>`**: the entries after a copy, one line each (n, UTC and local time, who, owner, summary), to
  pick `<time>`.

### The server lock [plan 1]

`<data>/workoutd.lock` (0600), held with `File::try_lock` (std) by the serving process from before the database opens
until it exits; the kernel lets it go when the process dies. `--restore` and `--downgrade-to` take it and refuse when
it is held. In Docker both containers share the volume and the VM's kernel, so the lock holds across them. A mixed
setup (a host binary and a container on one bind mount) is not supported.

### Daily backups [plan 1]

- The first copy of a day stays: when `workout-<today>.db` exists, the backup is skipped with `backup skipped:
  workout-<today>.db is kept; later changes are in the change log`. Otherwise as today: written when the content
  differs from the newest copy, 7 kept, oldest first.
- So a start after a restore never replaces today's copy (finding 4), and a restart after a bad change keeps the day's
  good copy (finding 10).
- The digest also leaves out `change_log_state`.

## Enforcement (G4) [plan 1]

The owner of `<data>/changes/` is `db` (`slices/db/change_log.rs`); its entry points are `Locked::write` (append, then
commit) and `Locked::replay` (commit without append); `Locked::bookkeeping` is the one unlogged path. What makes every
committed change pass through them:

1. **Runtime, the real guarantee (D9).** The connection is `PRAGMA query_only = 1` except inside `Locked::write`,
   `Locked::replay`, `Locked::bookkeeping` and the db slice's own init, migrations and copies: any other write fails
   with `SQLITE_READONLY`, in every test of every path. Inside `write` and `replay`, the unlogged-write guard; inside
   `bookkeeping`, the authorizer.
2. **Compiler.** `change_log` is a private module of `db`; `Locked::{write, replay, bookkeeping}`, `Change`,
   `WriteTx` and `Bookkeeping` are `pub(in crate::slices)`.
3. **Boundary test, fast lints** (`server/tests/slice_boundaries.rs`, each with passing and failing fixtures):
   - rule 9: `.transaction(`, `.unchecked_transaction(`, `.savepoint(`, `Transaction::new`, `.commit()`, `query_only`
     and `.authorizer(` only in `src/slices/db/`;
   - rule 10: in a slice's `store.rs`, a function whose body holds a write statement (rule 4's `INSERT`, `UPDATE`,
     `DELETE`, `REPLACE`), **or names a `const`/`static` that holds one**, takes `&WriteTx` or `&Bookkeeping`;
   - rule 11: file writes only in `src/slices/db/{backup.rs, change_log.rs, files.rs, lock.rs}` and
     `src/slices/home_assistant/session_file.rs`: `File::create`, `File::options`, `OpenOptions`, `fs::write`,
     `fs::rename`, `fs::remove_file`, `fs::remove_dir_all`, `fs::copy`, `create_dir`, `DirBuilder`, `set_permissions`,
     `try_lock`, matched on resolved paths (`use std::fs as f; f::write` counts, as rule 2 resolves aliases), and any
     `tokio::fs` write;
   - rule 12: a `replay` entry point is called only from `src/slices/restore/` (plan 2 adds `reassert`);
   - `ALLOWED` gains `restore ──► db, records, pictures, accounts, devices, mcp_access, home_assistant` and
     `api ──► restore` (`src/main.rs` is in the `api` role); `OWNERS` gains `change_log_state ──► db`.
4. **Replay proof.** `server/tests/restore.rs` calls every write entry point once on a server with a log, after a
   backup, then restores that backup and compares the content digest and every table (less bookkeeping) with the
   state before the restore. A write that logs too little or the wrong body fails it.

## Slices after this

| Slice | Owns | New entry points |
| --- | --- | --- |
| `db` | `meta`, `change_log_state`, the database file, the backups, **the change log, the server lock** | `Store::open_for_server(path, backup_dir, changes_dir, day)`, `Store::open_for_restore`; slices only: `Locked::{write, replay, bookkeeping}`, `Change`, `WriteTx`, `Bookkeeping`, `LogReader`, `files::{resolve_copy, check_copy, live_place, safety_copy, build_beside, swap_in, discard, remove_copy}`; `ServerLock::take`; `downgrade` takes the lock and goes several versions down |
| `records` | as today | `replay(&LoggedChange)` (plan 2: `reassert`) |
| `pictures`, `accounts`, `devices`, `mcp_access`, `home_assistant` | as today | each `replay(&LoggedChange)`; `accounts::end_all_logins()` (bookkeeping); `mcp_access::revoke_all()` (logged) |
| **`restore`** (new, no tables) | nothing | `list_backups`, `remove_copy`, `run(RestoreRequest) -> RestoreReport` (plan 2: `list_changes`); writes only through the owners |

`main.rs` gains `--list-backups`, `--remove-copy <name>`, `--restore <copy> [--no-replay] [--accept-partial]`, takes the
server lock before it opens the database, and keeps `--downgrade-to <n>` behind the lock.

## Owner questions (each has a default the plans build)

| # | Question | Default built |
| --- | --- | --- |
| Q1 | Should a restore end every web login? | Yes: the web keeps unsent writes and sends them after the login |
| Q2 | A copy the change log does not cover: end every MCP token too? Revoke the devices? | MCP tokens: yes. Devices: no, listed with a warning |
| Q3 | (plan 2) A web or MCP set logged after `--until`'s time? | It comes back hidden (SHOW restores it) |
| Q4 | The first copy of a day stays; later changes that day live in the change log. OK? | Yes |
| Q5 | Times | Orchestrator ruling: `--until` (plan 2) needs `Z` or an explicit offset, a time with neither is refused; every time shows both UTC and local (plan 1's backup list too) |
| Q6 | Safety copies | Never pruned; `--remove-copy` / `restore.sh --remove` removes one; sizes shown in the list (orchestrator ruling) |
| Q7 | (plan 2) `--until` drops every server-written edit after the time, or only one MCP token's (`--undo-token <name> --since <time>`)? | Open, asked before plan 2; recommended `--undo-token` |

## Risks

- **A write path forgets to log.** `query_only` refuses any write outside the helpers; the guard catches a closure
  that writes and returns nothing; the authorizer keeps bookkeeping to its columns; the replay proof catches a wrong
  body.
- **The log is lost, cut or damaged.** Detected at start (a new log) or by the reader (a restore refuses); a restore of
  an uncovered copy needs `--no-replay`, so it never claims to bring back what it cannot.
- **Disk full.** The log write fails before the commit: refused, retried by the board or the web; a pending `void`
  blocks logged writes until it is written. The restore fails before the swap and changes nothing.
- **`synchronous` changed later.** The design's crash reasoning needs `FULL` (D8); `db::tests::the_store_runs_with_synchronous_full` fails if it changes.
- **fsync cost.** One extra `fsync` per write under the store lock (10–40 ms on an SD card, a few writes a minute).
- **Restore during a stepped clock.** `at_ms` and the day file never go back (Files).
- **A commit that fails at `fsync` but is durable after all** (the "fsyncgate" case): SQLite reports an error, the
  entries are voided, yet recovery at the next open may find the commit frame. The database then holds a change the
  log calls void, and a client's retry stores nothing new. Very rare; a restore of a copy before it loses that change.
  Not handled in plan 1 (review minor 2).
- **DDL passes the unlogged-write guard.** `total_changes()` does not count `CREATE`, `DROP`, `ALTER` or `PRAGMA
  user_version`, so a closure that only runs DDL is not caught by the guard. Rules 3, 4 and 10 keep SQL in the
  owners' `store.rs`, and migrations run only in `db` (review minor 6).
- **A replay helper on a live path.** `Locked::commit_replayed`, `advance_to_log_end` and `void_uncommitted` commit
  without appending: they refuse unless the store was opened by `open_for_restore` (review I2), and boundary rule 12
  keeps `.replay(` in the restore slice.

## Drill findings and where each is answered

| Finding | Answer |
| --- | --- |
| 1 README gives the wrong reason for the loss | README rewritten: the board keeps and resends its records; with the change log nothing written since the copy is lost |
| 2 Web/MCP writes lost, the board keeps showing them | D1 replay (plan 1); reassert for partial modes (plan 2) |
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

## Review findings (2026-12-30 expert review) and what was done

| # | Finding | Done |
| --- | --- | --- |
| I1 | An entry never committed can still be replayed (crash then restore; a hole after a failed `void`; number reuse) | Fixed: the restore reads the live place and voids the entries above it before replaying, or replays the tail and says so when the live database is unreadable ("Restore" step 2); a failed commit leaves a pending `void` that blocks every logged write until written ("Writing" steps 1, 6); a number is never used twice and the reader refuses a duplicate or an unexplained gap ("Files", "Reading"). Plan 1 Tasks 2, 3, 9, 10 |
| I2 | Text rules can't force every write through the log | Fixed: `query_only` outside the helpers and an authorizer for bookkeeping (D9, "Enforcement" 1); rule 10 also catches a module-level `const`. Plan 1 Tasks 2, 7 |
| I3 | `db_id` and the server writer made lazily break the guard and the restore | Fixed: both made at open, the accessors only read; the writer is in the log's `started` entry and set on a restored copy that lacks it ("Writing", "Restore" step 3). Plan 1 Tasks 2, 3, 10 |
| I4 | A partial replay still swaps | Fixed: any failure stops before the swap (exit 2), `--accept-partial` for the owner's explicit choice ("Restore" step 4). Plan 1 Task 10 |
| I5 | More scope than production needs first | Fixed: two plans; plan 2 (outline) holds `--until`, reassert, dropped ranges, undoing a restore, `--list-changes`; plan 1's `--no-replay` starts a new log instead of keeping dropped ranges (D10, "Replay") |
| M6 | Day files and clock steps | Fixed: `at_ms` and the day file never go back; the reader sorts by `n` and checks numbers ("Files", "Reading"). Plan 1 Tasks 2, 3 |
| M7 | fsync the folder after each rename | Fixed: safety copy, swap and a new log folder `fsync` their folder ("Restore" steps 2, 5; "Writing" step 4). Plan 1 Tasks 2, 9 |
| M8 | Replay speed | Fixed: the build file runs with `synchronous = OFF` and is `fsync`ed once before the swap ("Replay"). A transaction across owners was not taken: each owner takes the lock itself; with no `fsync` per commit the per-entry commits are cheap. Plan 1 Tasks 3, 10 |
| M9 | Reading a live log | Fixed: the reader skips a partial last line without cutting it; only the start check cuts ("Reading"). Plan 1 Task 3 |
| M10 | No coverage in the first week | Fixed: `started.covers_copy` names `workout-pre-v4-<day>.db`, covered from 0 ("Starting", "Every copy knows its place"). Plan 1 Task 3 |
| M11 | Rule 11 can be evaded | Fixed: `File::options`, aliases resolved, `tokio::fs`, with fixtures ("Enforcement" 3). Plan 1 Task 7 |
| M12 | Undoing a restore under-specified | Moved to plan 2 and specified: drops that restore's own entries (`by` `restore`) ("Undo wrong data") |
| M13 | Reassert can override an offline board edit | Plan 2: said in the README's `--until` text; the summary lists the reasserted ids ("Undo wrong data") |
| M14 | Tasks 2 and 8 too big | Fixed: plan 1 splits Task 2 into Tasks 2 (version 4, `write`, guard, append) and 3 (start check, reader, coverage), and Task 8 into Tasks 9 (`db::files`) and 10 (`restore`); findings I1–I4 in plan 1's Review Focus |
| M15 | Left out: remote copy needs `changes/`; image rollback order; safety copy sizes | Fixed: README items in plan 1 Task 13; sizes and `--remove-copy` in `--list-backups` ("Listing and removing"), plan 1 Tasks 9, 11 |
| Ruling | The design depends on `synchronous = FULL` | D8; pinned by `db::tests::the_store_runs_with_synchronous_full` (plan 1 Task 2) |

## Re-review (2026-12-30, `127ddcb4`) and what was done

| # | Finding | Done |
| --- | --- | --- |
| R1 | `--no-replay` drops web and MCP sets | Fixed (option a): `--no-replay` still replays the server-written `set` and `session` versions ("Replay" modes, G3). Plan 1 Task 10, test `no_replay_keeps_web_and_mcp_sets` |
| R2 | A failed append can leave half a line mid-log | Fixed: cut back to the last `\n` before every append, cut back to the noted length after a failed one ("Writing" step 4). Plan 1 Task 2, test `a_disk_full_append_leaves_no_partial_line` |
| R3 | Authorizer and `query_only` handling | Fixed: authorizer installed and removed per `bookkeeping` call; `query_only` restored by a guard on every exit ("Writing"). Plan 1 Task 2, tests `a_cached_records_update_is_refused_in_bookkeeping`, `query_only_is_back_on_after_a_failed_write` |
| R4 | Tasks 2–6 leave the server red | Fixed: `query_only` enforcement sits behind `db::ENFORCE_QUERY_ONLY` (false until Task 6, which turns it on once the last writer moved); the guard tests turn it on for their own store |
| R5 | No covered copy of a new log for up to a day | Fixed: `workout-after-restore-<stamp>.db` made from the build ("Restore" step 3). It carries its own place in the new log, so it is covered without `covers_copy`; the new log's `started.covers_copy` names it as well, for `--list-backups` |
| R6 | Which log with an unreadable live database | Fixed: the newest log by generation (never the clock); a copy of an older log is not covered; any unreadable log folder fails closed; printed ("Restore" step 2, "Files") |
| R7 | `Locked::replay` wording | Fixed: no guard in `replay` ("Replay") |
| M8 conditions | `OFF` after `init`; the `FULL` pin on `open`/`open_for_server` only | Written in "Restore" step 3; plan 1 Tasks 2, 3 |
