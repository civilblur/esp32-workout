# Final whole-branch review: plan 3b "firmware domain" (b76f779..3a97505)

Reviewer: opus, read-only. Read in passes, from source at HEAD (the tree is clean at 3a97505), with the diff stat
and the ledger as the map:
1. journal: model, codec, service, writer cache, inline and worker writers, LittleFS adapter, partition mount, device.sh;
2. the training store, load_training, session rules, record codecs, against protocol/README.md, fixtures and the
   server's stats reader (`server/src/stats/history.rs`, `protocol.rs` validate);
3. app wiring: app_main, Device, open_training, record_time_source, AppController, HomeController, SessionController;
4. the session screen, layers, split button and menu, the pill, delete_later and make_cover (LVGL lifetimes);
5. sim: sim_app (demo journal, safe start), app_states, home.running, session.double_tap and session.full;
6. docs: features/journal.md, DEVELOPMENT (safe start, journal partition), RESUME, GLOSSARY; shots home, home.journal_unavailable, session.rest.

No tests, sims or builds run: no cross-task risk needed `test-host.sh`, and the per-task runs (host 382, sim 57/0
dark and light, device build) are on record. The pictures generator and the drawings were only skimmed (Task 8's review covers them).

## Strengths

- **The never-lose path holds end to end.** A tap → `SessionController::log_set` (busy and hold-off guard) →
  `TrainingStore::log_set` (one write at a time, R9 stamp) → `WorkerJournalWriter` (own task, internal stack) →
  `Journal::append`: one encoded batch, a read-back check per line (`is_storable`), the reserve check, `fwrite`+`fflush`+`fsync`+`fclose`,
  and a cut-back on any error before the next append can land behind the bytes (journal.cpp:145-181). The
  state changes only in the job that runs after the append returned ok (training_store.cpp:213-224), so a set on screen is a set on flash.
  Replay: torn tails cut (or the journal turns read-only when the cut fails, so nothing is ever glued to a torn line),
  damaged lines skipped and counted, R9 on every record, sets put in `(logged_at_ms, seq)` order once at
  `finish_load`. `training_store.log_set_writes_session_and_set_once` reopens the files and compares the replayed
  state with the live one: the test the branch most needed.
- **Records are the Contract's.** The envelope's keys, `seq` left out at 0, ids as 32 lower hex. `session` always
  writes `day`, `variant` is 1-based or null, `started_at_ms`. `set` writes `set_no`, `weight_g`, `reps` and
  `logged_at_ms` in ms (session_record.cpp:39-83). These match `protocol/fixtures/records/{session,set}.json` and the
  fields `history.rs` reads. A batch has strictly rising `seq` and one writer, which is what the server's
  `validate` checks.
- **Thread rule kept and written down.** journal.h and worker_journal_writer.h say it. The only Journal getters
  outside the journal are on `app_main` before the loop starts (app_main.cpp:231-235). `make_record_id` shares no state
  with `append`. Every value the main loop reads comes from `WriterCache`, which changes only inside a main-loop job.
- **LVGL lifetimes are handled the same way everywhere.** `delete_later` + `make_cover` cancels its async delete on
  DELETE. The menu's watcher child replaces callbacks on the anchor. Callbacks are copied before they are called
  (`forward`, the pill, the menu rows, USE). Screens are deleted async when the next is adopted. Controllers hold
  `weak_ptr` guards. I found no handler that touches a deleted object and no callback added or removed during its own event.
- **The safe start writes nothing:** no format, no truncate, no meta write, read-only KV wrappers. The two exceptions,
  `erase-user-data` and `start_nvs`'s NVS recovery, are documented in start_plan.h and DEVELOPMENT. The sim's `app_states` checks a
  refused KV write and a refused `log_set` (`unsupported`), and compares the stores before and after.
- Checks with teeth: `session.double_tap` (two events in one frame, then a 200 ms finger double tap, then a tap 1 s
  later), `session.full` (steps the values first, then asserts they survive the refusal), `home.running`'s 2 h end
  with `advance_sim_app` and no tap.

## Issues

### Critical (Must Fix)

None.

### Important (Should Fix)

1. **A variant tap while the first set is being written leaves the session record on the old variant.**
   - Where: session_controller.cpp:230-248 (`set_variant`); session_screen.cpp:109-118 (the tags stay tappable);
     session_view_copy.cpp:71 (`is_busy` disables only LOG).
   - What: while the first LOG of a session is in flight there is no `session_id` yet, so `set_variant` changes only
     `variant_index_`. The session record being written carries the variant from the tap time. Then the screen shows
     the new variant's exercises and the later sets join the session, while the record says the old variant.
   - Why it matters: the record goes to the server as it is, so it disagrees with what the owner trained. HOME's card
     and the pill reopen the session on the old variant's list. The next suggestion's variant comes from it.
     The window is short (one append), but the outcome is wrong data, not a cosmetic slip.
   - Fix: make the variant tags (and the menu's undo row) follow `is_busy`, as LOG does. Or, in `log_set`'s on_done,
     write the variant when the new session's differs from `variant_index_`. The first fix is one line in the view
     plus a sim step (tap a tag between two events, expect the record's `variant`). Queued in the ledger for the final wave.
2. **docs/features/journal.md:25 states the reserve backwards:** "A full journal refuses new sets (a reserve is kept for
   edits)". The code is the other way round: an edit must leave 64 KiB, a set 16 KiB (record.h:47-48). Sets keep
   working after edits stop. This line is the one feature doc about the P1 rule, and a later agent "fixing" the code to
   match it would make sets the first thing refused. Task 12's I1, still open. Fix: "A full journal refuses edits
   first (they must leave 64 KB) and sets last (16 KB); nothing is deleted. HOME warns from 80 % used on."

### Minor (Nice to Have)

1. **The variant switch uses the edit reserve** (training_store.cpp:184, `save` → `AppendKind::edit`). With 16–64 KiB
   left, LOG works but a variant tap answers "Not saved: the training log is full" and reverts. Years away on a 4 MB
   journal, and the fix is one argument: use `AppendKind::set`, as `hide_set` does. Queued for the final wave.
2. **A check that can pass on a failed write:** training_store_test.cpp:344
   (`variant_switch_keeps_a_revived_session_counted`) ignores the write's answer. A refused or busy write leaves the
   session counted and the test passes (Task 4's m2, still open). Assert the answer is ok and `variant_index == 1`.
3. **Cost grows with the history and was measured only on an empty journal.**
   - `find_running_session` and `get_prefill` call `is_set_counted` for almost every set, because sets are in time
     order; each call is a linear `find_session`. That makes them O(sets × sessions) (session_rules.cpp:41-44, 90-94).
   - `SessionController::read` also computes a whole `make_home_summary` (training days, heat map) just for
     `running` (session_controller.cpp:73). It runs on every tap and every second of the rest timer, on the main
     loop, which holds the LVGL lock.
   - Each append calls `esp_littlefs_info` three times (journal.cpp:162, 196-201), and each call walks the file system.
   - The journal task's stack high-water mark is not logged.
   - None of this blocks the merge: the owner starts with zero records. Carry to plan 3c (STATS adds more of the
     same): walk the sets from the back, index sessions by id, and measure a year of demo history on the board.
4. **A failed append whose cut also fails** (journal.cpp:169-175) turns the journal read-only, but a complete line may
   stay in the file (`fclose` failed after `fsync`). The screen said "Not saved". After the restart the set is there,
   and if the owner logged it again it is there twice. It takes two flash faults in a row, so it is rare. Document it
   in features/journal.md, or route it to plan 4 (a sync-time duplicate check).
5. **LOG on a journal that is unavailable or read-only says "Not saved. Try again"** (session_controller.cpp:381:
   `unsupported` → `log_failed`), and trying again never works. HOME disables the card's action
   (home_view_copy.cpp:202), but OTHER ROUTINE and the pill still open the session screen (Task 9's m2). Route to plan 3c: a
   distinct message, or LOG disabled with the storage line.
6. **The safe start can still erase all of NVS** through `start_nvs`'s NO_FREE_PAGES / NEW_VERSION recovery
   (app_main.cpp:330; Task 6's M6). It is documented, but the safe-start screen says "Your settings are saved." Route to
   plan 3c: skip the erase when `is_stores_read_only`.
7. **Carried items live only in the git-ignored ledger.** `.superpowers/` is in .gitignore, so these are lost with the
   folder unless RESUME takes them:
   - Task 2's parked no-yield-inside-a-month item (with the "journal open time with real data unmeasured" note);
   - Task 3's routine-item keys and the dropped unparsable ids (plan 5);
   - Task 1's m2 partial replay before an open error;
   - minor 3 above.

   Also, RESUME's "Carry into plan 3b / 3c" section and its plan 3a bullet ("V1.2.0 … 👉 Owner: look") are stale
   (Task 12's m3).
8. start_plan.h's exception note leaves out `start_nvs` (Task 12's m1): half a sentence.

## Triage of the ledger's deferred, carried and queued items

**Fix before merge (one small final wave, then merge):**
- Important 1: the variant race (queued "for the final fix wave"). Gate the variant tags and the undo row on `is_busy`.
- Important 2: the features/journal.md reserve line (Task 12's I1).
- Minor 1: the variant switch with the set reserve (queued for the final wave).
- Minor 2: the vacuous assertion (Task 4's m2): one line, and "checks that assert nothing" is a focus of this review.
- Minor 7 and 8: RESUME carries and start_plan.h. These are docs only, and without them the routed items disappear.

**Plan 3c (screens):**
- Task 9's m1 (view key without routine id / variant index), m2 (= minor 5), m3 (a running session without a routine),
  m4–m7 (sim checks, the long name, OTHER ROUTINE tags).
- Task 10's m4 (+1 MIN sizing in the slice), m5 (the 5 px strip over the menu), m6 (two-line "Shoulder press"), m7
  (disabled look during the hold-off: an owner look), m9 (no hold-off after ‹ HOME and back).
- Task 11's m1–m5 (dumbbell shortage with smaller chips, USE below the fold, two weak sim asserts, USE width in the
  slice).
- Task 8's M1 (clip culling, with minor 3's measurement), M2–M5.
- Task 7's keyboard.cpp watch latent (callbacks from the watched object's own event).
- Task 6's M2 (one source for "read-only"), M3 (snapshot the stores before the start), M4, M5 (sim only), M6 (= minor 6).
- Task 5's m2 (clamp the reminder on a clock behind), m4 (tests just after local midnight), m5 (`weekly_target` ≤ 0).
- Task 3's m3 (cJSON allocation failures in nested builders), m4 (fractions truncated in routine items), m5.
- Task 4's m4 and Task 5's m1 (the device counts a set whose exercise has no record; the server does not): align when STATS
  comes to the device.
- Minor 3 (cost with history) and minor 5.

**Plan 4 (sync):**
- Task 1's m1: record-id reuse after a damaged newest line (already in RESUME; persist the acked id counter with the ack).
- Task 1's m3–m5: a fixture round-trip, including the `records` in `push-request.json` and `changes-response.json`,
  next-seq-after-failure and damaged-last-line tests.
- Task 4's m5: a clock set back keeps a session running (with the clock work).
- Minor 4: a duplicate after a double flash fault.

**Plan 5 (web app):**
- Task 3's m1/m2 (routine-item extra keys, unparsable item ids dropped on a device rewrite; ruling in force).
- Task 4's m1: `set_no` repeats after the web hides a middle set.

**Tools, any time:** Task 2's m3 (`restore` resets between its two pieces), m5, m6 (offsets not checked as hex).

**Done or no action:** Task 2's m1, m2 and m4 (the yield between months; parked within a month), Task 6's M1
(documented), Task 7's m1–m7 and Minor 2, Task 9's I1 (GLOSSARY), Task 10's m1 (SET 4), m2, m3 (busy is now
silent), m8, m10, m11, Task 12's m2–m4 (folded into minor 7 above). The Sibyl boot screen is its own plan after this merge (ruling).

## Declined to judge

- How close the screens come to the mockups beyond the three shots I opened: per-task reviews and the owner's look on
  the board cover it.
- How the exercise pictures and muscle icons are drawn, and the make_pictures.mjs generator (Task 8's review).
- The Sibyl boot screen and the Wi-Fi fold into it: ruled out of 3b.
- Server code beyond the fields the device must match (plan 2's review).
- The 3a carry items in RESUME's "3b:" list (unused copy rows and the rest): not in plan 3b's tasks. Only their
  staleness in RESUME is flagged (minor 7).
- LittleFS's own guarantees (a commit at `fsync`, an atomic `rename`): taken as documented by littlefs, not tested here.

## Recommendations

- Run the final wave as one implementer and one re-review: the items are small and touch only the session controller
  and view, training_store.cpp, one test, and docs.
- In plan 3c, before STATS: a demo history of about a year in the sim and on the board. Log the session tick's
  time, HOME's update time and one append's latency, plus the journal task's stack high-water mark. Then decide on
  indexing.

## Assessment

**Ready to merge: With fixes**

**Reasoning:** The never-lose core is sound: confirm only after fsync, cut back a failed append, read-only when a cut
fails, R9 replay with a reopen test. Records match the Contract, and the thread and LVGL lifetime rules hold across the
new screens. Before the merge: one real race (a variant tap during the first write) and one doc that states the P1
reserve backwards, plus four small cheap items.
