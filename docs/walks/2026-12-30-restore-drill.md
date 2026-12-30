# Restore drill, 2026-12-30

A database restore from start to finish on a populated throwaway server: fill it as real use would, let it write
its backups, change a lot, restore the backup by `server/README.md` "From a backup", then check what came back and
what did not. Findings only: no product code changed.

## Setup

- Server: `workoutd` built from the ui-batch-4 worktree (06:34, a minute before its tip `9a0f2714` was committed; the backup and database code
  is the same as main's `054314de`), on `127.0.0.1:18797` with a data folder in the scratchpad. Then a second run with
  the deployed image `sibyl-workoutd:054314de` (`docker run`, its own volume `restore-drill-data`, port 18798). Both
  were removed at the end. Port 8787, compose, `server/.env` and the `workout-data` volume were never touched.
- Clients: `docs/walks/2026-12-30-restore-drill/drill.py` plays the web app (cookie, `POST /api/v1/records`,
  pictures), the board (device token, `POST /sync` and `GET /changes`, with a journal that follows the firmware's
  rules: see "The board" below) and an MCP client (`/mcp`, legacy era). Run with `DRILL_STATE=<0700 folder>`.
- Populated (both runs): accounts `owner` and `guest`; one paired board; 15 board sessions over 5 weeks with 153
  sets, a board exercise, 2 triggers, a handle, board `settings` and `ha_settings`; HA options (`PUT
  /api/v1/ha-options`); 3 pictures (5, 30 and 120 KB) on a new web exercise and two seed exercises; web edits of
  Routine A, settings, rotation, `ha_settings`; a web session of 6 sets with a correction; a board set hidden from the
  web; an MCP token with 3 `log_set` and a `save_exercise`. 211 records in all.

## What was proven

| Step | Result |
| --- | --- |
| Backup on start | `backup written: …/backup/workout-2026-12-30.db` on start; the copy is the live database less the `db_id` row (sqlite dumps differ by that line only) |
| Bookkeeping is skipped | logout + login, a device request, a board sync with nothing new, an MCP read, the same HA options sent again, then restart: `backup skipped: nothing changed since workout-2026-12-30.db` (sha256 unchanged). A restart with nothing at all: skipped |
| A real change is written | one web settings edit, restart: `backup written`, today's file replaced (new sha256) |
| 7 kept, oldest first | 10 older-dated copies placed by hand (12-20 … 12-29) beside today's, restart: 12-20 … 12-23 removed, 12-24 … 12-30 kept; `workout-pre-v3-2026-12-01.db` and an unrelated `notes.txt` kept |
| Restore, plain binary | stop, safety copy, `rm` of `-wal/-shm/-journal`, `cp` of the backup, start: every one of the 211 records equal (kind, hidden, data, writer, time), accounts, device, MCP token list and HA options as at backup time; `backup skipped` on that start |
| Restore, Docker | the README's commands with `docker run --rm -v restore-drill-data:/data --entrypoint sh sibyl-workoutd:054314de` in place of `docker compose run … workoutd`: the same result; the copied file is uid 10001, 0600 |
| Pictures | the 3 pictures of the backup come back byte for byte (sha256 of `GET /api/v1/pictures/{id}` equal to the uploaded bytes) |
| Database id | changed on both restores (`92ce7aa2…` → `93a3923f…`, `d5c71960…` → `042c2ae6…`) |
| Board after restore | first sync: "another database" on the pull reply, whole journal sent again (199 own records), 25 stored, 174 kept, then pulled from 0 (39). Every board record made after the backup is back (2 sessions, 20 sets, the undo, an exercise edit, a settings edit). A second sync sends nothing |
| Logins and tokens | `owner` logs in, and the drill's cookie from before the backup still works (`web_sessions` is in the copy). A login made after the backup is not in the restored `web_sessions`, so that browser goes back to the login page (by the schema). The MCP token of the backup works; the device token works (`GET /api/v1/device` 200) |
| Pre-migration copy | a v3 copy taken to v2 with `--downgrade-to 2`, then opened by the server: `database is version 2: copied to …/backup/workout-pre-v3-2026-12-30.db before the migration to 3`. The copy is version 2, 250 records, 5 pictures, no `db_id` (so restoring it makes a new id) and equal to the v2 file less `db_id`. Same with the image: `docker run --rm -v …:/data sibyl-workoutd:054314de --downgrade-to 2`, then start |
| `--downgrade-to 2` | version 3 → 2 keeps every row: the sqlite dump equals the v3 dump less `mcp_tokens`; MCP tokens give 401 afterwards. The `db_id` stays (devices do not resend). Refused with exit 1 and nothing changed: from 2 to 2, from 2 to 1, no database, no number |

Could not:

- **The 24 h tick.** The binary has no clock seam (`SystemClock`, `tokio::time::interval(24 h)`), so only the
  backup on start was seen. Day names and prune order were checked with hand-placed dated files instead; the 24 h
  path is covered by `server/tests/backup.rs` only with explicit day strings.
- **Home Assistant login after a restore.** No Home Assistant in the drill. By the code, a restore swaps only
  `workout.db`; `<data>/home-assistant.json` is not touched, so the web's Home Assistant login stays as it was
  (the README is right).
- **The web app in a browser.** The replica and outbox were judged by code (`server/web/src/model/replica.ts`,
  `outbox.ts`) and their tests (`new_db_id_resets_the_replica`, `a new db_id empties the cache`), and one outbox write
  was replayed over HTTP. No Orca browser walk.
- **The README's `rm -f /data/workout.db-wal …` inside `sh -c`** (Docker run) was refused by this environment's
  safety check, so only the `cp` part ran; `ls -ln /data` showed no `-wal`, `-shm` or `-journal` after the graceful
  stop, so the result is the same. The plain-binary run did the `rm`.

## The board

Read in `firmware/components/journal` and `firmware/components/sync`: the journal is append-only, one file per UTC
month, and nothing in it removes a file or a confirmed record (the only cut is a torn tail). `read_outbox` gives every
own record above the acknowledged number, so after "another database" (marks `{0, new db_id, 0}`) the board sends
**every record it ever wrote**. Pulled records (the web's and MCP's, writer = the server) are kept too but never pushed
(R17; a push with the server's writer is refused anyway, R43). The GLOSSARY's "only acknowledged months may be dropped
when the journal fills" is not built. At about 350 bytes a set line and 39 own records a week, 4 MB lasts about 6
years of own records alone (pulled records also take room).

So the board loses nothing in a restore, and the README's reason for the loss is wrong (finding 1).

## Data that a restore loses today

Numbers from the drill (the same in both runs). After the chosen backup: the board logged 2 sessions with 20 sets,
undid one, edited its exercise and settings; the web uploaded 2 pictures, edited 2 exercises and settings and
`ha_settings`, made an exercise, logged a session of 5 sets plus a correction, and hid a board set; MCP logged 4 sets
(4 sessions), corrected one and edited an exercise; a second MCP token was made and the first revoked; account `late`
added and `guest` removed.

| What | After the restore and the board's resend |
| --- | --- |
| Board records since the backup (25 versions) | **all back** |
| Web sets since the backup | **6 of 6 lost** (5 sets + 1 correction), and their session |
| MCP sets since the backup | **5 of 5 lost** (4 sets + 1 correction), and their 4 sessions |
| Web/MCP exercise edits | lost: 3 exercises (name, weight, picture, note), 1 new exercise |
| Web settings and `ha_settings` edits | lost (settings shows the board's later version, without the web's values) |
| Web undo of a board set | lost: the set shows again on the server and the web |
| Pictures uploaded since | **2 of 2 lost** (60 KB and 200 KB) |
| A web outbox write sent after the restore | stored, but its session was lost: an orphan set nobody shows |
| Accounts | `late` gone; `guest` (removed) back, with its old password |
| MCP tokens | the new one gone (401); **the revoked one works again** (ping 200) |

Worse than the loss: **the board and the web disagree after it**. The board still holds what it pulled before the
restore: 17 records the server no longer has (11 sets, 5 sessions, 1 exercise), 1 set hidden on the board but shown on
the web, 5 records with other data (3 exercises, settings, `ha_settings`). Nothing ever sends them back, so the two
stay apart until each record is edited again.

### Ways to close the gap

Only what the server wrote itself (web and MCP edits, pictures, accounts, tokens) is lost; the board covers its own.

| Option | What it takes | Covers | Cost |
| --- | --- | --- | --- |
| **A. Server change log** (recommended) | Every record version the server stores, and every new picture, also appended to `<data>/changes/YYYY-MM-DD.jsonl` (fsync, 0600), kept 8 days (one longer than the oldest backup). The restore tool replays the versions newer than the backup through the normal conflict rule | every web, MCP and board record and every picture since the backup, also with no client online; the board then agrees with the server again (its pulled copies equal the replayed versions) | server only, one slice-owned writer and a replay command; disk about the size of a week of changes plus pictures; the log must be outside the backups and shown in the README |
| B. Board pushes its pulled records after "another database" | a protocol change (a restore-only push that may carry the server's writer and no `seq`), firmware and server | web/MCP records the board had pulled (it pulls every 15 min and on each changes notice), so most of them | firmware, protocol and server change; no pictures, nothing written while the board was off; resend time grows (about 2 s per 50 records) |
| C. Web replica pushes back what the new database lacks | before `pullAll` empties the cache, compare and re-write the server-writer records | only what one open browser had cached, only if it is opened before another tab pulls | web only, but unreliable (several tabs, phones with stale caches, the cache is emptied on the first pull) |
| D. More frequent backups (hourly while something changes) | a second set of names, `workout-YYYY-MM-DDTHH.db`, 24 kept | shrinks the window to an hour, does not close it | small server change; more disk (about 0.3 MB each here) |

Whatever is chosen, after a restore the server should also re-apply security changes: revoked MCP tokens and devices,
removed accounts and changed passwords (finding 3). Option A can carry those as events in the same log.

## Findings

### Major

1. **The README's reason for the loss is wrong.** `server/README.md` "From a backup": "A restore loses what was
   synced since the copy (the board has dropped those sets from its journal)". The board drops nothing (see "The
   board"); in the drill all 25 board versions came back. What is lost is what the server wrote itself.
   Fix: "A restore loses what the web app and MCP wrote since the copy (sets, edits, pictures, accounts, tokens): the
   board keeps every record it wrote and sends them all again by itself."
2. **Web and MCP writes since the backup are lost, and the board keeps showing them.** Steps: populate, back up, log a
   set on the web and with MCP, let the board sync, restore, let the board sync. The server and the web lack them; the
   board shows them (17 records only on the board, 1 hide state and 5 records differ). Fix: option A above.
3. **Revoked MCP tokens and removed accounts come back.** Steps: back up, revoke an MCP token and remove an account,
   restore. The token works again (`ping` 200) and the account logs in with its old password. The README warns only
   about devices ("a device revoked since then is accepted again"). Fix now: the README lists MCP tokens, accounts and
   passwords beside devices; later the restore tool prints the restored tokens, devices and accounts, or option A
   re-applies them.
4. **Restoring an older copy overwrites today's backup.** Steps: with `workout-2026-12-29.db` and
   `workout-2026-12-30.db` present, restore the 12-29 copy and start: `backup written: …/workout-2026-12-30.db`, now
   with 12-29's content. Today's state is then only in the optional safety copy. Fix: the safety copy becomes a step
   (or the tool below), and the README says what the start after a restore does.
5. **The safety copy lands in the git checkout.** "first copy it out with `docker compose -f server/compose.yaml cp
   workoutd:/data ./data-before-restore`" puts the whole data folder (password and token hashes, the training
   history, `home-assistant.json` with Home Assistant tokens) in the repo root; `.gitignore` ignores `server/data/`,
   not `data-before-restore/`, so `git add -A` would commit it. Fix: copy to a folder outside the repo, or into the
   volume (`/data/backup/workout-before-restore-<time>.db`, never pruned, as the pre-migration copy).
6. **A hand-made copy copied back with `docker cp` stops the server.** The README says to delete the `db_id` row
   "before copying it back in" but not how. `docker cp copyback.db <container>:/data/workout.db` leaves it uid 501,
   gid 0, 0600; the server (uid 10001) exits with `unable to open database file: /data/workout.db` (under compose's
   `unless-stopped` it would be restarted again and again). Fix: give the command, through the image as uid 10001 (`run --rm --no-deps
   --entrypoint sh workoutd -c 'cp … && chmod 600 …'` with the file in the volume), or let the tool do it.

### Minor

7. **The README puts the safety copy after the commands.** "This overwrites the current database. To keep it, first
   copy it out …, after the `stop`" comes after the block that overwrites it. Fix: make it the block's second line.
8. **An outbox write can land as an orphan.** A web set waiting in the outbox for a session that was confirmed after
   the backup is stored after the restore (200) but its session is gone, so no page counts it (`counted.ts` needs a
   dated session). Fix: option A brings the session back; otherwise the outbox could re-send the session with its sets.
9. **`--downgrade-to 2` runs under a running server.** With the server up, the downgrade succeeded (exit 0, version
   2) and the server kept serving with version 3 code on a version 2 file. The README says to stop first; nothing
   enforces it. The same for the `cp` of a restore. Fix: the tool checks the server is stopped (or the downgrade takes
   an exclusive lock and refuses).
10. **A restart after a bad change replaces today's good copy.** The backup on start replaces the day's file, so a
    restart (or a crash and the restart policy) after wrong data was written keeps only yesterday's state of the good
    data. By design; worth one line in the README.
11. **The README's bookkeeping list misses MCP tokens.** "Bookkeeping does not count as a change: web sessions …, a
    device's last-seen time, and the time Home Assistant options were last sent …, and the database id." The code also
    leaves out `mcp_tokens.last_used_ms` (an MCP read and a restart: skipped). Fix: add "an MCP token's last-used
    time".

Severity counts: 0 blocker, 6 major, 5 minor.

## Proposal: a restore tool

Yes, a small local tool would make this safer: most of the findings are steps a person can skip or get wrong.
`server/tools/restore.sh <date | file>`:

1. Shows the backups (`ls /data/backup`) and, for the chosen one, its record, set and picture counts beside the live
   database's, then asks to go on.
2. Stops the service and checks it stopped (no swap or downgrade under a running server, finding 9).
3. Copies the live database (with its `-wal`) to `/data/backup/workout-before-restore-<UTC time>.db` through the
   image, as uid 10001, without its `db_id` (findings 4, 5, 7). That name is not a daily one, so it is never pruned or
   compared, and an undo is `restore.sh before-restore-<time>`.
4. Runs `PRAGMA integrity_check` on the chosen copy; removes `-wal`, `-shm`, `-journal`; copies it in, 0600, uid
   10001 (finding 6).
5. Starts the service, waits for health, prints the new `db_id` and the restored accounts, devices and MCP tokens
   with "revoke again what you revoked since <date>" (finding 3); with option A, replays the change log first.

Everything inside the volume, through the image, so the same tool works for compose and needs no host `sqlite3`.
