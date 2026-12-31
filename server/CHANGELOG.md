# Changelog

## Unreleased

### Breaking Changes

- Database version 4 (`change_log_state`). A version-3 server refuses it; go back with
  `workoutd --downgrade-to 3` (or `2`) **before** starting an older image (README "Back to an older server").
- A second backup on the same day keeps the day's first copy (`Backup::Kept`) instead of replacing it.
- The server takes `<data>/workoutd.lock`: a second server on the same data folder refuses to start, and
  `--downgrade-to` refuses while the server runs.
- `workoutd` refuses any command-line argument it does not know (the usage line, exit 1).

### Added

- Shared live state: the `live_session` slice, an in-memory projection over `records.changes` that decides the live
  session state by rules L1–L7 (canonical session and twins, rest end, next exercise; GLOSSARY "Live session state"). It
  writes nothing.
- `GET /api/v1/stream?live=1` sends `{"type":"live",…}`: at most 1 KiB, at least 200 ms apart, one at open and one for
  every new change number. A stream without `?live=1` never gets one.
- The push reply carries `change_no` (the newest after the push).
- The record kind `rest_change` (`{session_id, set_id, add_ms}`, insert-only, hideable; `add_ms` 1000–600000), checked
  by the records owner; `+1 MIN` on every device writes one.
- `rules::counted`: the "counted" rule shared by `stats`, `training` and `live_session`.
- The change log: every committed change is first appended to `<data>/changes/<log id>/<day>.jsonl` (`fsync`ed), with
  a `GENERATION` file per log; pruned with the backups. Writes go through `Locked::write`; the connection is
  `query_only` elsewhere; boundary rules 9–12 keep it so.
- `workoutd --restore <copy> [--no-replay] [--accept-partial]`: a safety copy first, the copy rebuilt beside the live
  database with the change log replayed through the owners, then one rename. Exit 0, 1 refused, 2 nothing changed,
  3 restored with changes left out.
- `workoutd --list-backups` (sizes, counts, change log coverage; runs beside the server) and
  `workoutd --remove-copy <name>`.
- `server/tools/restore.sh` for Docker and the plain binary (`restore.test.sh` tests the plain-binary mode).
- Each change log folder holds a `GENERATION` file (the order of logs, never the clock). A log starts in
  `changes/.new-<id>/` and is renamed into place. The server always starts: beside a log folder it cannot read it
  numbers past it, names it and logs `… quarantined …`; a restore of an unreadable live database then counts copies as
  not covered. A full disk at start leaves the start's `void` pending (writes fail until there is room).
- `WORKOUTD_LOCAL_OFFSET` (`+HHMM`): times print in UTC and local.

### Fixed

- Pushed record `data` deeper than 16 levels is refused (`data_too_deep`), as on the web.
- The README's restore steps (the restore drill's findings 1, 3–7, 11).
