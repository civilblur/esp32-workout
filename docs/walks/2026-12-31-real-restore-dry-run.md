# Real-data restore dry run, 2026-12-31

The restore of `docs/walks/2026-12-31-restore-drill-change-log.md`, run on the owner's real data as deployed now.
Image: `sibyl-workoutd:local` (`c0c53e48`), database version 4, change log on. The owner approved (2026-12-31) one
read-only copy of today's backup and the change log out of the live volume. The orchestrator approved the exact
command before it ran.

Script: `2026-12-31-real-restore-dry-run/run.sh`, with `compare.py` beside it.

## How

1. **Read-only copy.** One command names the live volume, and it ran once:

   ```
   docker run --rm --network none -v server_workout-data:/live:ro --entrypoint sh sibyl-workoutd:local \
     -c "cd /live && tar -cf - backup/workout-2026-12-31.db changes" > <scratch>/live-copy.tar
   ```

   - The volume is mounted `:ro`; the script refuses to run without that.
   - The live container, compose, port 8787 and `server/.env` were never touched. The live `workoutd` kept running
     (healthy) throughout.
   - The tar was `chmod 600` and kept in a 0700 scratch folder.
2. **A throwaway volume** (`real-restore-dry-run-<pid>`), loaded from the tar by the image itself.
3. **`workoutd --list-backups`, then `workoutd --restore 2026-12-31`**, both the image's own binary (`docker run --rm`,
   no network).
   - The copy holds no live database, so this is the "live database cannot be read" path. The log replayed is the
     newest one by generation, every entry after the copy's place.
   - The list therefore says "not covered": the list takes the log from the live database. The restore itself takes
     the newest log by generation instead.
4. **A throwaway server** on the restored volume: `docker run -d --rm` on a free `127.0.0.1` port, a health check,
   then stopped by its container id.
5. **Compare.**
   - The restored database is checked against the backup copy plus every change log entry after the copy's place.
     `compare.py` applies those entries itself, without the server: records by the protocol's conflict rule
     (`conflict.rs` `wins`), then pictures, accounts, devices, MCP tokens and the HA options as their owners replay
     them.
   - Records are compared per id on kind, hidden, data, writer, time and approx, plus an aggregate content hash.
   - Secrets are compared only as hashes of their hashes, and nothing is printed but counts and hashes.
6. **Clean up:** the throwaway volume, the tar and the extracted files are deleted, trap-driven even on failure.

The script was rehearsed first, end to end, on a throwaway volume (`LIVE_VOLUME=real-restore-rehearsal`) filled with
drill A's data: 65 entries replayed (272 record versions) and all 7 checks passed.

## Results (real data)

| Step | Result |
| --- | --- |
| Copied | 1 backup copy (`workout-2026-12-31.db`, made 01:01 UTC) and `changes/` (1 log): 102 912 bytes, sha256 `d366b98e4eade190…` |
| `--list-backups` | the copy: 96 KB, 32 records, 1 set, 0 pictures, 1 account |
| `--restore 2026-12-31` | exit 0. Log `74506893…` replayed: no owner entries after the copy's place (entry 1, `started`). New database id. "every web login has ended" |
| Throwaway server | healthy; `backup skipped: workout-2026-12-31.db is kept; later changes are in the change log`; stopped |
| Records | backup 32, restored 32 (15 exercises, 3 routines, 2 sessions + 1 hidden, 1 set + 2 hidden, settings, HA settings, rotation, handle, 2 triggers, 2 weight chips); max `change_no` 71 = 71 |
| **records missing / extra / changed** | **PASS 0 / 0 / 0** |
| records aggregate content hash | **PASS** `269dbfba13de93ec` = `269dbfba13de93ec` |
| pictures | **PASS** 0 differ (0 pictures) |
| accounts (id, name, hash) | **PASS** 0 differ (1 account) |
| devices (id, name, hash, revoked) | **PASS** 0 differ (1 device, live) |
| MCP tokens | **PASS** 0 differ (none) |
| HA options body | **PASS** equal |
| Clean up | the throwaway volume is gone, the scratch folder is empty, no throwaway container is left |

## What this does and does not prove

- **Proven on real data:** the deployed image restores the owner's real backup copy, with its real v4 schema and
  content, and its real change log. The restored database holds exactly what the copy plus the log hold, and the
  server starts on it and keeps today's copy.
- **Not exercised on real data:** replaying owner changes. Today's log held only its `started` entry. The server
  (re)started at 01:01 UTC with the release, wrote today's copy, and nothing has been written since. The replay
  path is proven by the rehearsal above, by drill A (`2026-12-31-restore-drill-change-log.md`) and by the unit and
  integration tests. Running `run.sh` again on a day with real activity would cover replay on real data too. Any new
  run needs the owner's and orchestrator's fresh approval, because it reads the live volume.
- **A restore beside a live database** (the "placed" path, where the log comes from the live database) was not run.
  The copy took no live database, because a copy taken while the server runs can be inconsistent.
