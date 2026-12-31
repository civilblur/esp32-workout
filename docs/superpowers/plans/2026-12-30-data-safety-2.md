# Data safety, plan 2 of 2: undo wrong data (outline)

Outline only: a full plan is written once plan 1 (`docs/superpowers/plans/2026-12-30-data-safety.md`) is merged and its
change log has run in production, and once the owner has answered Q7 below. Spec:
`docs/superpowers/specs/2026-12-30-data-safety-design.md`, the parts marked [plan 2] ("Undo wrong data", the `restored`
entry's `dropped` and `until_ms`, rule 12's `reassert`).

## Owner question first (Q7)

Should "undo wrong data" drop **every server-written edit** after a time (`--until <time>`: the web's own edits too),
or **only one MCP token's** edits (`--undo-token <name> --since <time>`)?

- `--until <time>`: one rule for everything the server wrote; also undoes what the owner did by hand on the web after
  that time.
- `--undo-token <name> --since <time>` (**recommended**): undoes only what one assistant did (the entries whose `by` is
  `mcp:<that token's id>`), never the owner's own web edits; simpler to explain and to check; the token can be revoked
  in the same step.

Either way: device record versions, pictures and security entries are always replayed; a set that is dropped comes
back hidden (Q3).

## Parts

1. **Time input** (orchestrator ruling on Q5): `<time>` needs `Z` or an explicit offset (`2026-12-30T21:15+01:00`); a
   time with neither is refused with an example; the confirmation shows it as UTC and local
   (`WORKOUTD_LOCAL_OFFSET`, as plan 1's list).
2. **`--list-changes <copy>`** (`workoutd`, `restore.sh --changes`): the entries after a copy, one line each (n, UTC and
   local time, who by name: account, MCP token or device, owner, summary such as "2 sets, 1 session" or "exercise
   Skull crushers"); reads the log while the server runs (plan 1's reader).
3. **The drop rule** in `restore::model::plan`: `Mode::Until(i64)` or `Mode::UndoToken { token_id, since_ms }`
   (per Q7); only server-written record entries are dropped; the log's server writer (plan 1's `started` entry)
   decides which versions are server-written.
4. **`Records::reassert(dropped: &[Record]) -> Result<usize, StoreError>`** (one logged write, `by` `restore`): for each
   id a dropped entry touched, the stored data and hidden flag again, or (not stored) the newest dropped version
   hidden; time `max(now, newest dropped changed_at_ms + 1, stored changed_at_ms + 1)`. Boundary rule 12 gains
   `reassert`. The summary lists the reasserted ids. README: a board edit made offline before the restore and synced
   after it loses to a reassert of the same id (exercises, settings, a hide; never a logged set).
5. **Dropped ranges**: `log/restored` gains `dropped: [[a, b]…]` and `until_ms` (or the token); every later replay
   leaves out the dropped ranges of every `restored` entry above the copy's place; a partial restore then keeps the
   same log instead of plan 1's new log (and `--no-replay` on a covered copy moves to this rule too).
6. **Undoing a restore**: a `before-restore-…` copy restores by default with that restore's own entries (`by`
   `restore`) and the server-written record versions after it dropped, device and security entries replayed;
   `--replay-all` replays the server-written ones too.
7. **Tests to carry over**: `plan_until_drops_only_server_written_records_after_it`,
   `plan_keeps_device_records_pictures_and_security_after_until`, `an_earlier_restores_dropped_entries_stay_dropped`,
   `reassert_beats_every_dropped_version`, `reassert_of_a_record_not_stored_stores_it_hidden`,
   `until_keeps_a_later_web_set_hidden`, `undoing_a_restore_drops_its_own_entries`,
   `a_time_without_an_offset_is_refused`.
8. **Drill runs B and C**: B, a bad MCP run after time T (3 exercises renamed, 2 sets), 2 new board sets, restore with
   the chosen mode → the exercises as before, the 2 MCP sets present and hidden, every board set present, board and
   server agree after a sync. C, undo B's restore from its safety copy → the bad names back, board and server agree.
