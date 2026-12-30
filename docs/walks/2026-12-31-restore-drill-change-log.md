# Restore drill with the change log, 2026-12-31

The restore drill of 2026-12-30 (`docs/walks/2026-12-30-restore-drill.md`) again, on the `data-safety` branch: the
server now writes every change to a change log before it commits, and `server/tools/restore.sh` restores a copy and
replays that log on it (`docs/superpowers/specs/2026-12-30-data-safety-design.md`). Run on 2026-12-30 (UTC); the file
is named for the plan.

## Setup

- Server: `workoutd` built from `data-safety` (debug build), on a free port (`127.0.0.1:63072`) with a data folder in
  the scratchpad, started and stopped by its pid. Port 8787, compose, `server/.env`, the `workout-data` volume and
  the board were never touched.
- Clients: `docs/walks/2026-12-30-restore-drill/drill.py`, with the new commands `restore`, `verify-full`,
  `security-check`, `crash-loop`, `crash-check` and `board-view-diff --expect-none`. `change` now also adds the
  account `late` and has it change its own password through its own login.
- Populated as the first drill: accounts `owner` and `guest`, a paired board, 15 board sessions with 153 sets and 7
  other board records, HA options, 3 pictures, web edits, a web session of 6 sets with a correction, a board set
  hidden from the web, an MCP token with 3 `log_set` and a `save_exercise`.

## Run A: plain binary

| Step | Result |
| --- | --- |
| Backups | first start: `backup written: …/workout-2026-12-30.db` (the database before setup); the restart after `populate`: `backup skipped: workout-2026-12-30.db is kept; later changes are in the change log`. So today's copy is older than everything populated, and the restore has to replay all of it |
| After the copy | `change`: board 2 sessions, 20 sets, an undo, an exercise and a settings edit; web 2 pictures, 2 exercise edits, a new exercise, settings and HA edits, a session of 5 sets and a correction, a board set hidden; MCP 4 `log_set`, a `correct_set`, a `save_exercise`; a second MCP token made, the first revoked; `late` added and its password changed; `guest` removed |
| Snapshot before the restore | 250 records (19 exercises, 26 sessions, 188 sets, 6 hidden sets, …), accounts `late`, `owner`, device 1 live, MCP token 2, 5 pictures |
| `restore.sh --binary … 2026-12-30 --yes` (server stopped) | exit 0. Safety copy `backup/workout-before-restore-20261230T154651Z.db`; log replayed `6180063f…`; replayed: records 35 entries, pictures 5, accounts 5, devices 1, MCP tokens 3, HA options 1; new database id; "every web login has ended: log in again" |
| `verify-full before-restore` | **0 differences**: 250 records then and now (kind, hidden, data, writer, time), pictures byte for byte, accounts, devices, MCP token list, HA options |
| `security-check` | **6/6**: the revoked MCP token 401, the new one 200, `guest` 401, `late` with its new password 200 and its old one 401, the cookie from before the restore 401 |
| Board | first sync: "server database changed": 199 own records sent again, all 199 kept (none new), 58 pulled. `board-view-diff --expect-none`: nothing only on the board, no hidden or data difference (exit 0) |
| Today's copy | the start after the restore: `backup skipped: workout-2026-12-30.db is kept`; sha256 of today's copy unchanged through the restore and two starts |

### The crash case

`crash-loop` posted web sessions with one set each (one batch per request) while the server was killed with SIGKILL
after 4 s; it recorded every batch answered 200. Then `restore.sh … 2026-12-30 --yes` without starting the server in
between, and a start:

| | Result |
| --- | --- |
| Batches answered 200 before the kill | 730 |
| Missing after the restore | **0** |
| Sets without their session | **0** |
| Today's copy | sha256 unchanged |

The kill landed between two requests: the log had no entry above the database's place, so no `void` was needed. The
entry-above-the-place case (written, never committed) is covered by the unit test
`restore_after_a_crash_does_not_replay_the_uncommitted_tail`.

The log afterwards: one log (generation 1), 784 lines, two `restored` entries; the backup folder holds today's copy
and the two safety copies.

## Run D: Docker

Queued through the orchestrator's shared test queue (it builds the image): `run-d.sh` in this folder runs Run A's
first part against the image with `restore.sh --compose-file <temp compose> --project restore-drill` (port
`127.0.0.1:18798`, volume `restore-drill-data`, both removed at the end). Results: pending, to be added from the
queue's log.
