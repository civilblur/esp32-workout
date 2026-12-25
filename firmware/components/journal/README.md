# journal

The durable record store on the device (LittleFS): never loses a logged set.

- `model/record.h`: a record (the protocol's envelope, `protocol/README.md`), the conflict rule (R9), the reserves.
- `model/record_line.h`: the line on flash: the envelope as JSON, a space, its CRC-32.
- `model/record_time.h`: the time a new record gets, with or without a set clock.
- `model/record_data.h`: what the slices' codecs share; a data key a codec doesn't know is kept and written back.
- `model/seed_records.h`: the records of `protocol/seed.json`, built in. `seed_records.inc` is generated: after a change
  to `seed.json` run `python3 -I firmware/tools/make_seed_records.py` from the repo root (the host tests fail until then).
- `model/sync_marks.h`: what sync keeps in the journal (acknowledged number, database id, pull cursor).
- `service/journal.h`: `meta.json` (writer id, sync marks, record-id counter) and one append-only file per UTC month
  (`YYYY-MM.jl`). The only bytes it ever cuts are a torn tail and those of a failed append. `read_outbox` reads the
  records the server hasn't confirmed.
- `port/journal_files.h`: the folder (tests and simulator: `demo::MemoryJournalFiles`).
- `port/journal_writer.h`, `service/inline_journal_writer.h`: how the app appends and sync reads the outbox and writes
  the marks; `on_done` runs as a main-loop job. Sync's jobs share the appends' queue; only appends count in `is_busy`,
  in both writers (`WriterCache` counts sync's jobs apart). The device writer's queue holds 8 jobs; a full one answers
  `busy`, to an append too.

- `model/mount_rule.h`: only a blank partition is ever formatted.
- `adapter/` (device only): `journal_partition.h` (mounts LittleFS at `/journal`), `littlefs_journal_files.h`,
  `worker_journal_writer.h` (the writer's jobs on the `journal` task).
- `service/writer_cache.h`: the main loop's copy of the status, last sequence number, newest change time, writer id and
  sync marks. With a writer, the app reads these from the writer, never from the `Journal`.

Host tests: `tests/host/journal/`.
