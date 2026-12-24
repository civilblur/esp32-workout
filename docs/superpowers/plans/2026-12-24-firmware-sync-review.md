# Plan 4 (firmware sync) review: changelog

Review of `2026-12-24-firmware-sync.md` before unattended execution, against the design spec ("Sync"), REQUIREMENTS
P1/Y3/Y6, the Contract (`protocol/README.md`, `protocol/fixtures/`), `server/src` (sync, records, backup, pairing,
stats), the firmware on `main` (journal, `WorkerJournalWriter`/`InlineJournalWriter`/`WriterCache`, `record_line`,
`TrainingStore`, `HttpClient` + `EspHttpClient`, `FakeHttpClient`, `MemoryJournalFiles`, app wiring) and plan 3c.
Every fix is edited into the plan; no code was built or run.

Counts: 2 blockers, 9 important, 15 minor. Fixed: 2 + 9 + 12 = 23. Skipped: 3 minors. One ruling overturned.

## Blockers

| # | Finding | Fix |
| --- | --- | --- |
| B1 | Task 3: `InlineJournalWriter::get_values()` reads the journal directly whenever `is_busy()` is false, and sync jobs never make it busy, so `get_sync_marks()` would show a mark write's new marks before its `on_done` ran: `inline_writer.marks_cache_moves_in_the_job` could not pass. | `WriterCache` gets `begin_job()`/`finish_job_later` with its own count and `is_settled()`; the inline writer reads the journal only when settled. |
| B2 | Global Constraints said "the ack moves only after a 2xx reply"; Tasks 7/9 move it past a record refused at index 0 (a 422). Two rules an implementer can't both follow. | The constraint now names the index-0 skip (record kept, counted, logged) and says an outbox read that couldn't read a file moves nothing. |

## Important

| # | Finding | Fix |
| --- | --- | --- |
| I1 | Task 1: a `db_id` written into each backup copy comes back unchanged if the same copy is restored twice. Devices that synced after the first restore keep their ack and never resend what the second one dropped, so those sets are missing on the server for good. The ruling admitted this cost. | **Ruling overturned.** The copy holds no `db_id` (`backup_once` deletes the row), and `Store::init` makes one when the database has none, so every restore gets a new id. New test `restored_copy_gets_a_new_db_id_each_time`. The README says a hand-made copy keeps its id and how to clear it. |
| I2 | Tasks 7/9: a pull page never adopted the reply's `db_id`. A device that never pushed (fresh board, pull only) keeps an empty id forever. After a restore its cursor is above the server's change numbers, so new web changes never reach it. | `judge_pull`'s page carries the reply's id (or the known one), and the cycle writes it with the cursor. New test `sync.pull_only_device_notices_a_restore`. |
| I3 | Task 2: if `read_outbox` skipped a month file it couldn't read and answered with the rest, the ack would move to the batch's last seq, past the unread file's records. Those would never be sent. | Any needed file that can't be read fails the whole call (`storage_failed`). The cycle ends offline. Tests `journal.outbox_fails_on_an_unreadable_file` and `sync.unreadable_journal_moves_no_ack`. |
| I4 | Task 2: with only a per-file largest seq, each batch of a full resend rereads and parses every later month on the journal task. That happens on the first pairing of a journal with months of training, and on every `db_id` change. It is O(n²) and holds LOG's appends behind it. | `file_seqs_` keeps min and max per file. Files are read in order of min, and reading stops once the batch is full. Test `journal.outbox_reads_only_the_files_it_needs` (adds a read counter to `MemoryJournalFiles`). |
| I5 | Task 9: a reply still in flight from the old token or server, arriving after unpair, an address change or a new pair, could set `is_rejected` on the new pairing (a 401) or write the old server's `db_id` into the marks. | Those three actions end the running cycle: the attempt number moves, `is_wanted` turns false and the late reply is dropped. Test `sync.old_replies_never_touch_a_new_pairing` (DemoSyncServer's `revoke()` now covers only the tokens issued so far). |
| I6 | Tasks 9/12, LVGL lifetime: `pair`'s `on_done` (no address: failed at once) and `on_status_changed` could run inside the tap's own event (the 6th digit, keyboard SAVE, UNPAIR). The controller would then close the page that owns the event's object. | Both always run from a posted job. Every page change in Task 12 is posted. A Global Constraint says so. Sim scenario `server.address_saved`. |
| I7 | Tasks 7/9, tight loops: a reply with `acked_seq` below the batch's last seq ("min(reply, last)") resends the same batch without delay. So does a page with `more` and `next == since`, and a `db_id` that changes on every reply (two servers at one address, which means endless full resends). | A short ack → retry with backoff. `more` with `next == since` → refused (`bad_next`). A second `db_changed` in one cycle → refused (`db_id_unstable`). Tests in `sync_rules_test` and `sync.unstable_db_id_stops` (DemoSyncServer `has_unstable_db_id`). |
| I8 | Task 13: the Docker check ran on the compose volume `workout-data`, the owner's database. It created a throwaway account, paired a curl device and pushed the fixture's session and two sets. Records are never removed (R7), so those fake sets would stay in the owner's history and sync to the board. | It now extends and runs `server/tools/smoke.sh` (own container, volume and port, removed at the end) through the test queue, adding `db_id` checks. `compose up -d` only leaves the real server running for the owner. |
| I9 | Task 9: `synced_at_unix_s` needs the wall clock, but `SyncPorts` has none. | Taken from `record_time()` when it is not approximate. |

## Minor

| # | Finding | Fix / skip |
| --- | --- | --- |
| m1 | Task 4: `store_pulled` would write records its codec refuses. They never enter `versions_`, so every re-pull writes them again, which breaks "the journal gains no line". | Fixed: they are left out and counted. Test `store_pulled_leaves_out_what_its_codec_refuses`. |
| m2 | Task 2: pulled records move `newest_change_ms_`, which is the floor for the device's approximate times (`record_time_source.cpp`). A web record with a clock that runs ahead would push it. | Fixed: it counts own records only (seq > 0), which changes nothing for a 3b journal. Test `journal.pulled_records_leave_the_time_floor`. |
| m3 | Task 6: a pulled record that carries a `seq` makes the whole pulled append `input_invalid` on every retry, so the pull is stuck. | Fixed: `parse_changes_reply` sets `seq` to 0. Test added. |
| m4 | Task 7: a 2xx pull reply that doesn't parse was retried forever. The firmware's cJSON nesting limit is 32 (the page's levels included) and the server accepts `data` nested 128 deep, so one deep record would stop the pull silently. | Fixed: unparsable → shrink, down to a page of 1 and then refused (visible). The Contract (Task 1) says `data` nests at most 16 levels, for plan 5. |
| m5 | Task 9: `read_outbox` errors (busy, failed) had no rule in the cycle. | Fixed: busy → again in 1 s; any other error → offline, logged. |
| m6 | Task 9: `/pair`'s priority, a failed token write, and whether a cycle follows pairing were not stated (the test expects a sync within 3 s). | Fixed: interactive; failed token write → `failed`; a cycle at once. |
| m7 | Task 5: `esp_http_client_write` may write less than asked. | Fixed: write until done, within the deadline. |
| m8 | Task 5: `fakes.http_request_keeps_method_body_and_token` asserts only the fake. | Fixed: labelled as a port pin. The adapter is first proven when the owner pairs the board; no host test can reach it. |
| m9 | Task 8: it didn't say how DemoSyncServer reads and writes JSON, when a delayed request takes effect, or what `revoke()` does to later tokens. | Fixed: it uses `shared` JSON and `decode_record_json`, with no new encoders in Task 6; the effect comes at arrival; tokens issued later work. |
| m10 | Task 2: the downgrade ruling's cost ("a full resend") was inaccurate. A 3b firmware ignores the new keys and rewrites meta only when it has no writer. | Fixed: wording corrected (ruling stands). |
| m11 | Task 9: the HTTP worker's 2 s gap per host (`request_gap.h`) makes a full resend take minutes, and the refused-record count is per run. | Fixed: both written into `docs/features/sync.md` as known limits. |
| m12 | Task 1: a hand-made copy of the live database (`data-before-restore`) keeps the live id. | Fixed: README "Restore" says to delete its `db_id` row first. |
| m13 | Record-id reuse when an id was sent, its reply lost, its line damaged, and the board restarted, all before the next marks write. | Skip: needs three faults at once; the `ids` ruling covers the ordinary damaged-line case. |
| m14 | A 413 on a push is refused rather than retried with a smaller batch. | Skip: 50 records × 16 KiB of data stays under the 1 MiB body cap. |
| m15 | With records waiting, the status word shows `N WAITING` even when sync is refused, so `SYNC STOPPED` only shows with an empty outbox. | Skip: a design choice consistent with Y6; Settings → Server says "Refused by the server". |

## Rulings

- Overturned: Task 1 "the `db_id` changes in every backup copy". Restoring one copy twice goes unnoticed and drops acked
  sets on the server. Replaced by "a copy holds no `db_id`; the server makes one when it opens it".
- Wording corrected, ruling stands: Task 2 "meta.json keeps `"v":1`" (its cost).
- Standing, checked against the code: no device → writer binding; seeds never changed in place; the `ids` counter at
  each marks write; dropping old months unbuilt; no dedupe after a double flash fault; sync jobs outside `is_busy`;
  unknown pulled kinds not stored; STATS from the journal; the 60 s deadline in the service (the transport bounds each
  step by its 20 s deadline, but one `esp_http_client_read` can still overrun it); `/pair` resent on a stale
  connection; no mDNS; the index-0 skip; 401 → not paired; no `workoutd` adapter test; the sync schedule; a read-only
  journal pushes; no HA options; the Server page layout; a new address forgets the token.
