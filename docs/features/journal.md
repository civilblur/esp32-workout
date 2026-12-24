# Journal

The device's durable store of every record, the logged sets first of all. A set the screen shows as logged is on
flash, and nothing deletes it before the server has it (REQUIREMENTS P1, Y3).

## What it does

- Keeps `meta.json` (writer id, acknowledged number) and one append-only file per UTC month (`YYYY-MM.jl`) on the
  4 MB `journal` partition (LittleFS at `/journal`). A line is the protocol's record envelope as JSON, plus a CRC-32.
- At each start the seeds, then every journal record, are replayed into the training store (`history::load_training`).
  The newest version of a record wins (R9).
- Appends run on the `journal` task; the answer comes back as a main-loop job, and only an ok changes the state. Sync's
  jobs (outbox read, mark write) share that queue; only appends count in `is_busy`, so LOG never waits for them.

## Files

`firmware/components/journal/` (`model/`, `service/journal.h`, `port/`, `adapter/`), `history/service/training_store.h`
and `load_training.h`, `firmware/tools/device.sh journal-init`. Host tests: `tests/host/journal/`, `tests/host/history/`.

## Rules

- No line it has confirmed is deleted or rewritten. It cuts only a torn tail and the bytes of a failed append.
- The partition is formatted only when its first two 4 KB blocks are blank. Otherwise it is left as it is and the
  journal is unavailable.
- A replay that fails part way (a month file that can't be read) keeps what was read on screen: the seeds and the
  records before the error. The journal is unavailable, so nothing is written.
- A safe start opens it read-only. `erase-user-data` never touches it.
- A full journal refuses edits first (they must leave `kEditReserveBytes`, 64 KiB, free) and logged sets, undo and
  the variant switch last (`kSetReserveBytes`, 16 KiB); nothing is deleted. HOME warns from `kWarnUsedPercent` (80 %)
  used on.
- The boot log: `app: journal: <ok|read only|unavailable>, <n> records, <n> skipped, writer <8 hex>, <n> ms`. Measured
  on the board with an empty journal: 112–115 ms, `app_main` with at least 5,020 of 8,192 B of stack never used.
- Recovery and restore: [DEVELOPMENT.md](../DEVELOPMENT.md), "The journal partition".

## Sync marks

`meta.json` is `{"v":1,"writer":…,"ack":…,"db":…,"since":…,"ids":…}`, replaced whole at each write. The sync writes the
[sync marks](../GLOSSARY.md) through `write_sync_marks`; the journal fills in the rest.

| Key | Meaning |
| --- | --- |
| `ack` | the acknowledged sequence number: the server has every own record up to it |
| `db` | the server's database id; empty: no server seen |
| `since` | the pull cursor |
| `ids` | the record-id counter at this write, so an id already sent is not made again when its line is damaged |

A missing or bad `db`, `since` or `ids` reads as empty or 0, so an older `meta.json` opens as "no server seen".

- The outbox (`read_outbox`) is this journal's own records above a sequence number, oldest first. A month file that
  can't be read fails the whole read, so the ack never passes records that were not sent.
- The record-id counter comes from this journal's own appends and `ids`, never from pulled records. A pulled record
  whose id has this writer's prefix and a counter never issued here is refused (a web edit of an own record is taken),
  and at the counter's maximum no more ids are made: nothing is written under a reused id.
- Pulled records (`AppendKind::pulled`) keep their writer, have no sequence number, use the edit reserve and leave the
  time floor for approximate times alone.
- Known limit, two flash faults in a row: if an append fails and cutting its bytes off fails too, the journal turns
  read-only, and the next start reads those bytes as records. A set logged again after that is then there twice, and
  sync does not remove one: two identical sets in a row are normal training, so undo one by hand.

## Sim scenarios

`home.journal_full`, `home.journal_unavailable`, `session.full`, `app_states` (a safe start writes nothing). The
simulator keeps the journal in memory (`demo::MemoryJournalFiles`), filled with the demo history
(`demo/demo_training.h`).
