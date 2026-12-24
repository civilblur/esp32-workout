# Firmware domain and the session (plan 3b) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The board keeps a training log that never loses a logged set (the journal on the LittleFS `journal`
partition), knows the owner's exercises and Routines A and B from the first start, and shows the HOME screen (heat
map, this week, last session, the next-routine card, the heads-up) and the session screen (exercise list and form,
carried weight, the split LOG SET button with undo, the rest timer, the how-to layer with the exercise picture, the
dumbbell layer), all computed on the device from its own journal.

**Architecture:** Bottom-up in slices (`docs/foundations/architecture.md`): `journal` (records, the append-only month
files, the worker task that writes them) → pure models in `exercises`, `routines`, `session`, `history`, `suggestion`,
`reminder` → `history::TrainingStore` (the journal replayed into typed state; every write goes through the journal
and is applied only after it is on flash) → ui_kit widgets → screens built from plain views (`HomeView`,
`SessionView`) by controllers in `app`, as setup's views are today. Sync is plan 4: records carry ids, writer and
sequence numbers, nothing talks to the server.

**Tech Stack:** ESP-IDF 5.5.1, C++23, LVGL 9.2.2, `joltwallet/littlefs`, cJSON, doctest host tests, SDL2 sim, Node
(build-time picture generator only).

**Spec:** `docs/superpowers/specs/2026-12-24-workout-app-design.md` ("Sync" → journal, "Variants", "Carried weight",
"Rest timer", "Home screen: heat map", "Suggestion", "Reminder", "Dumbbell view", "Settled after the builder check"),
`docs/REQUIREMENTS.md` (P1, E1–E16, R1–R7, S1–S9, N1–N6, T1–T6, Y3), `docs/OWNER-ROUTINE.md` (seed data),
`docs/DESIGN-LANGUAGE.md` (layers, split button, heat map, muscle icons and colours, exercise pictures, a running
session), the device mockups `docs/mockups/project/{Home,HomeRunning,SessionSet,SessionMenu,SessionHowTo,RestTimer,
Dumbbell,MuscleIcon,MuscleIcons,ExercisePicture,ExercisePictures}.dc.html` and their `Light*` variants (read the
markup and the script's values; never open a browser). Where DESIGN-LANGUAGE and a mockup disagree, the mockup wins.
The sync contract: `protocol/README.md` (envelope, kinds, data fields, conflict rule R9, seed data R17/R18),
`protocol/seed.json`, `protocol/fixtures/` (plan 2's; on `main` once plan 2 is merged).
Paths are relative to `firmware/` unless they start with `docs/`, `protocol/` or `server/` (repo root). `tools/` is
always `firmware/tools/` (there is no repo-root `tools/`); run every tool from the repo root as `firmware/tools/…`.

**Plan series:** 1 base (done) → 3a look (`2026-12-24-firmware-look.md`) → **3b domain + session (this)** → 3c the
other screens (`2026-12-24-firmware-screens.md`: ROUTINES and editors, STATS, MUSIC, SETTINGS) → 2 server → 4 sync +
pairing → 5 web app → 6 Home Assistant.
Ruling: plan 3 is split in two (3b: domain + HOME + session; 3c: the remaining tabs) — why: one plan would be ~22
tasks; this split ends 3b with the screens the owner trains with on the board — cost if wrong: none, 3c starts from
3b's interfaces either way.

## Global Constraints

- Every plan 1 and plan 3a Global Constraint stands (read both plans' sections): S and M read only; only port
  `/dev/cu.usbserial-16`; no eFuse; nothing logs a network name or password; every word on a screen from the copy
  table (`COPY(id, sv, zh_hk, en)`, English in all three columns, the app passes `Language::en`); pure `model/`; host
  tests compile only `src/{model,service}` and `src/ui/*_copy.cpp`; one main loop; never open a browser; palette,
  type scale, metrics and icons as 3a fixed them.
- Work on branch `firmware-domain`, made from `main` after plan 3a **and plan 2** are merged (Task 1 tests against
  `protocol/fixtures/`, Task 3 builds the seeds from `protocol/seed.json`, which then holds the default handle and the
  two weight chips too). If `protocol/seed.json` is not on `main`, do not start: report it; never copy files from the
  server worktree. When done and reviewed: merge to `main` and push (owner's
  working mode).
- Commands: `firmware/tools/test-host.sh`, `firmware/tools/sim.sh shots`, `SIM_LIGHT=1 firmware/tools/sim.sh shots`
  (each "0 failed"), `firmware/tools/device.sh build`. The board only in Task 12.
- **No test may reach a real serial port or the real `esptool.py`.** A test of a device script runs on a fake
  `WORKOUT_ESP_DIR` install and a `PATH` with no real tool in it, with `ESPPORT` unset, and stops before any port
  action if `command -v esptool.py` resolves outside its temp folder (Task 2, `device_sh_test.sh`).
- **Component REQUIRES:** a task that adds an include of another component updates that component's `REQUIRES` in the
  same task and runs `firmware/tools/device.sh build` before its commit (the host tests and the sim glob every source
  and would hide a missing one).
- **Never lose a logged set (P1, Y3):** nothing deletes or rewrites a journal line except cutting a torn tail (bytes
  after the last complete line of a file, never shown as saved) and cutting back the bytes of an append that returned
  an error (Task 1); a screen shows a set as logged only after the journal's append returned ok (written and
  `fsync`ed); the `journal` partition is formatted only when its first two 4 KB blocks are all `0xFF`; never
  `littlefs_create_partition_image`, `FLASH_IN_PROJECT` or a change to the `journal` row of `partitions.csv`;
  `erase-user-data` never touches the journal.
- **Records are the protocol's envelope exactly** (`protocol/README.md` "The record envelope", GLOSSARY "Record"):
  `id` (32 lower-case hex), `kind`, `changed_at_ms` (Unix milliseconds), `approx` (bool), `writer` (32 hex), `seq` (this
  writer's journal sequence number, from 1; absent/0 for seed and, in plan 4, pulled records), `hidden` (bool: a
  delete), `data` (the kind's JSON object). Kinds: `exercise`, `routine`, `rotation`, `settings`, `weight_chip`,
  `handle`, `session`, `set` (the protocol's names; never `chip`). The conflict rule is R9: later `changed_at_ms`
  wins; on a tie `approx: false` beats `true`; then the larger `writer` (lower-case hex compare); all equal → the kept
  version stays. Every new version a writer makes of a record gets `changed_at_ms = max(now, kept version's + 1)` (R9's
  bump), so a quick second edit (undo right after a log) always wins. A record's `id` never changes between versions.
- **Times:** records and the domain structs hold Unix milliseconds (`*_ms`, as the protocol); rule functions take
  `now_ms`; seconds appear only in durations (`rest_s`) and on screens. The wall-clock port has whole seconds
  (`shared::Clock::get_unix_s() * 1000`); the bump above keeps versions in one second apart.
- Days are Stockholm local days (`local_time::to_stockholm(unix_ms / 1000)`), weeks start on Monday; a session's day is
  its record's `day` (`YYYY-MM-DD`, written when it starts, R19). Weights are integer grams in code and records
  (`weight_g`); screens show kg (`exercises::to_kg_text`).
- **ui_kit names on main (plan 3a):** button styles are `ButtonStyle::filled` (this plan's "primary"), `plain`,
  `destructive`; text colours are tones: "`accent_text`" = `Tone::accent`, "dim" = `Tone::quiet` (on a body/item/title
  line) or `Role::label`'s own colour, "`warn`" = `Tone::warn`; drawn colours are the `kColor*` names of `tokens.h`
  (`kColorAccent`, `kColorAccentFill`, `kColorSeparator`, `kColorOff`, `kColorWarn`, `kColorLabel`, …). Headers:
  `make_nav_bar` (the "Pairing header" with a title, the "Keyboard header" `‹ BACK` without), pages `make_page`; a
  bar item pinned to a bar's middle or end: `place_in_bar(obj, BarPlace::…)`. Read `widgets.h` and `roles.h` before
  each UI task; a name used here that is not there is created by the task that lists it.
- **View headers are pure:** a `*/ui/*_view.h` header and every `*_copy.cpp` include no LVGL (the host tests build
  `*_copy.cpp` without LVGL). Widget specs a view carries (`HeatMapSpec`, `MarkTone`, `DumbbellSpec`, …) live in the
  pure `ui_kit/widget_specs.h` (Task 7); functions that take an `lv_obj_t*` (`fill_home`, `open_session_screen`, …) are
  declared in a separate `*/ui/*_screen.h`.
- **New glyphs** are Material Symbols icons: add a line to `ui_kit/icons.h` (`"\uXXXX";  // <name>: …`, the code point
  from `firmware/build/fonts/MaterialSymbolsRounded.codepoints`; `tools/icon_chars.py` checks the name), then run
  `tools/make_fonts.sh` in the same task (it regenerates the icon fonts; commit the `.c` files). Text never uses a
  character the text fonts lack (`tools/check_glyphs.py`: no ↑ ↓ ✓ in copy rows).
- Component dependencies go one way: `journal` ← `exercises` ← `routines` ← `session` ← `history` ←
  `suggestion`, `reminder`, `settings` ← `app` (`shared`, `calendar`, `local_time`, `copy`, `ui_kit` below all); no
  REQUIRES cycle. A view builder that needs `TrainingState` together with a slice above it lives in
  `components/app/src/ui/<name>_view_copy.cpp` with its header in `components/app/include/app/ui/` (the host tests'
  `*_copy.cpp` glob compiles it; no LVGL in it).
- Screens: views are plain structs and callbacks; slice `ui/` code never reads the store; controllers in
  `components/app/src/ui/` build views. `tools/check_roles.py` holds for every screen: no font, pixel size, padding
  or hand placement outside `components/ui_kit/src/ui` — every new size is a `ui_kit::Size` entry and every drawn
  part (heat map, vector drawing, progress marks, cut-corner frame, dumbbell drawing) a ui_kit widget.
- Every new screen and state has a sim scenario that passes in dark and light (`SIM_LIGHT=1`); look at each shot
  (Read tool) next to its mockup before the commit.
- New terms go into `docs/GLOSSARY.md` in the task that first uses them.

## Review Focus

1. **Power loss mid-write or a damaged partition:** a month file cut at any byte inside its last line opens with
   every earlier record, the torn tail is cut, the next append reads back; a partition that holds data but won't
   mount is never formatted (the app runs with the journal unavailable and says so); an append that fails half-way
   is cut back before the next one, so a later confirmed set is never glued to its bytes. (Pinned: Task 1
   `journal.torn_tail_at_every_offset`, `journal.failed_write_cuts_its_bytes`; Task 2 `mount_rule_test`; Task 9 sim
   `home.journal_unavailable`.)
2. **A full journal:** an append that would leave less than the reserve is refused with `storage_full`, nothing is
   deleted, HOME shows the warn line, the LOG button reports the refusal and keeps the form's values; once space is
   back, logging works. (Pinned: Task 1 `journal.full_refuses_and_deletes_nothing`; Task 9 sim `home.journal_full`;
   Task 10 sim `session.full`.)
3. **The clock not set:** records get an approximate time no earlier than the newest record already in the journal,
   flagged `approx: true`, that runs on steadily with uptime (the floor is fixed once per run, so set times keep their
   real spacing and the 2 h rule and the rest timer still work); HOME opens at once and takes "today" from that time.
   (Pinned: Task 4 `record_time_test`, `record_time_is_steady_within_a_run`, `training_store.log_without_clock`; Task 9
   sim `home.no_clock`.)
4. **A set logged twice by a double tap:** a second LOG tap while the first append is in flight writes nothing, and
   the button stays inert for `kLogHoldOffMs` (1 s) after a set is saved, so a finger's double tap (taps ~200 ms apart)
   logs one set; set numbers stay 1, 2, 3; an undo right after a log wins (R9 bump). (Pinned: Task 4
   `training_store.second_log_while_writing_is_refused`, `training_store.undo_in_the_same_ms_wins`; Task 10 sim
   `session.double_tap`.)
5. **The 2 h session end and midnight:** a set 1 h 59 min 59 s after the last one joins the session, one at 2 h 0 min
   0 s starts a new session; a session that runs past midnight counts for the day it started (its record's `day`); the
   HOME card and the
   status bar pill go back to NEXT when the 2 h pass, without a tap. (Pinned: Task 4 `session_rules_test`; Task 5
   `training_days_test.past_midnight`; Task 9 sim `home.running` with `advance_sim_app`.)

---

### Task 1: Journal records, month files and the never-lose rules (pure)

**Files:**
- Create: `components/journal/include/journal/model/record.h`, `…/model/record_line.h`,
  `…/port/journal_files.h`, `…/port/journal_writer.h`, `…/service/journal.h`, `…/service/inline_journal_writer.h`;
  `components/journal/src/model/{record,record_line}.cpp`, `src/service/{journal,inline_journal_writer}.cpp`;
  `components/journal/CMakeLists.txt` (as `app`'s: glob `src/*`, `REQUIRES shared json`), replace
  `components/journal/README.md`
- Create: `components/demo/include/demo/memory_journal_files.h`, `components/demo/src/service/memory_journal_files.cpp`;
  `components/demo/CMakeLists.txt` (`REQUIRES … journal`)
- Modify: `components/shared/include/shared/model/error.h` + `src/model/error.cpp` (new errors `storage_full`, `busy`),
  `docs/GLOSSARY.md`, `tests/host/CMakeLists.txt` (`target_compile_definitions(host_tests PRIVATE
  PROTOCOL_DIR="${repo_root}/../protocol")`, so tests read `protocol/` files)
- Test: `tests/host/journal/{record_line_test,journal_test}.cpp`

**Interfaces:**
- Produces (`namespace journal`):
  - `struct RecordId { std::array<uint8_t, 16> bytes{}; auto operator<=>(const RecordId&) const = default;
    std::string to_hex() const; static std::optional<RecordId> parse_hex(std::string_view); };`
    `using WriterId = RecordId;`
  - `enum class RecordKind { exercise, routine, rotation, settings, weight_chip, handle, session, set, other };`
    `std::string_view to_kind_name(RecordKind)`, `RecordKind parse_kind_name(std::string_view)` (a name it doesn't
    know → `other`).
  - `struct Record { RecordId id; RecordKind kind; std::string kind_name; int64_t changed_at_ms = 0; bool
    is_approx = false; WriterId writer; uint64_t seq = 0; bool is_hidden = false; std::string data = "{}"; };`
    (`kind_name` is the kind as written; for `other` it is kept so the line re-encodes unchanged.)
    `bool is_newer(const Record& a, const Record& b)` (R9, Global Constraints).
  - `std::string encode_record_line(const Record&)`: one JSON object, the protocol envelope with keys `id kind
    changed_at_ms approx writer seq hidden data` (in that order; `seq` left out when 0), a space, the CRC-32 (IEEE,
    `zlib.crc32`) of the JSON bytes as 8 lower-case hex, `\n`. `shared::Result<Record> decode_record_line(
    std::string_view line)` (without the `\n`): `protocol_invalid` on a bad CRC, bad JSON, a bad id or writer, or a
    missing key. `shared::Result<Record> decode_record_json(std::string_view)` decodes one envelope without the CRC
    (seed records, fixtures; plan 4's pulled records). A line of a kind this firmware doesn't know (plan 6's
    `trigger`, a newer firmware's) decodes as `other`: it is not damage, it is kept and the store ignores it.
  - `enum class AppendKind { set, edit };` `inline constexpr int64_t kSetReserveBytes = 16 * 1024,
    kEditReserveBytes = 64 * 1024; inline constexpr int32_t kWarnUsedPercent = 80;`
    `enum class JournalState { ok, read_only, unavailable };`
    `struct JournalStatus { JournalState state = JournalState::unavailable; int64_t used_bytes = 0; int64_t
    total_bytes = 0; };`
  - Port `class JournalFiles` (one folder; names without a path): `Result<std::vector<std::string>> list_files()
    const`, `Result<std::string> read_file(std::string_view) const`, `Result<void> append_and_sync(std::string_view
    name, std::string_view bytes)` (creates the file; ok means on flash), `Result<void> truncate_file(std::string_view,
    size_t size)`, `Result<void> replace_file(std::string_view name, std::string_view bytes)` (temporary file, sync,
    rename), `Result<int64_t> get_free_bytes() const`, `Result<int64_t> get_total_bytes() const`.
  - `class Journal { public: Journal(JournalFiles&, bool is_read_only);
    Result<void> open(const std::function<WriterId()>& make_writer_id, const std::function<void(const Record&)>&
    on_record); Result<std::vector<Record>> append(std::vector<Record> records, AppendKind);
    RecordId make_record_id(); JournalStatus get_status() const; WriterId get_writer() const; uint64_t
    get_last_seq() const; uint64_t get_acked_seq() const; int32_t get_skipped_line_count() const; int64_t
    get_newest_change_ms() const; };` (the newest replayed or appended `changed_at_ms`, in
    milliseconds; 0 when empty)
    - Files: `meta.json` = `{"v":1,"writer":"<hex>","ack":0}`, written with `replace_file`; month files
      `YYYY-MM.jl` (UTC month of the append's first record's `changed_at_ms`), read in name order; any other name
      (`meta.json.tmp`, a stray file) is not a month file and is left alone.
    - `open`: no files at all → a new journal: `make_writer_id()`, write `meta.json` (not when read-only: then state
      `read_only` with an empty journal). `meta.json` missing but month files present → the writer of the newest
      record, ack 0 (re-sent later, harmless). `list_files` or a `read_file` failing → state `unavailable`, the error
      returned, nothing more replayed (the app runs on the seeds and writes nothing). A line that fails
      `decode_record_line` in the middle of a file is
      skipped and counted; bytes after a file's last `\n` are a torn tail: cut with `truncate_file` (not when
      read-only). `on_record` gets every valid record in file order. A newer `meta.json` `v` → state `read_only`.
    - `append`: `unsupported` unless state `ok`; `storage_full` when free bytes − the encoded size < the kind's
      reserve; else fills `writer` and the next `seq` into each record, encodes all into one string and calls
      `append_and_sync` once; returns the records as written. The journal keeps each month file's length (from
      `open` and every ok append). A failed write returns `storage_failed`, does not move `seq`, and cuts the file
      back to its length before the append (`truncate_file`), so the next append never lands after half a line (that
      would glue a confirmed set to garbage and lose it at the next start); when that cut fails too, the state turns
      `read_only` for this run (nothing more is written; the next start cuts the torn tail as usual).
    - `make_record_id()`: the writer id's first 8 bytes, then a 64-bit big-endian counter: one more than the largest
      counter among replayed ids with this writer's prefix. Main loop only; `append` runs on the worker (Task 2); the
      two share no state.
  - Port `class JournalWriter { virtual void append(std::vector<Record>, AppendKind, std::function<void(
    shared::Result<std::vector<Record>>)> on_done) = 0; virtual RecordId make_record_id() = 0; virtual JournalStatus
    get_status() const = 0; virtual bool is_busy() const = 0; };` — `on_done` always runs later, as a main-loop job.
  - `class InlineJournalWriter final : public JournalWriter { InlineJournalWriter(Journal&, shared::Scheduler&); }`:
    runs `Journal::append` at once, posts `on_done` with `post_job`; `is_busy()` true from `append` until that job ran.
  - `demo::MemoryJournalFiles` (files in a map): `set_capacity(int64_t bytes)`, `set_failing(bool)` (every write
    `storage_failed`), `set_failing_after(size_t bytes)` (the next append keeps only its first `bytes`, then fails),
    `set_truncate_failing(bool)`, `set_unreadable(bool)` (`list_files` and `read_file` fail), `cut_file(
    std::string_view name, size_t size)` (a power cut: keeps the first `size` bytes).
- `shared::Error` gains `storage_full` (the journal has no room) and `busy` (a write is in flight); `to_error_name`.
- GLOSSARY: "Writer id" (the random id a journal gets when it is created; the first 8 bytes of every record id it
  makes), "Sequence number", "Torn tail" (bytes after a file's last complete line, left by a power cut; never shown
  as saved, cut at the next start), the "Record" row's id wording (the device's ids are the writer prefix plus a
  counter, not random per record), "Seed record" (a record of `protocol/seed.json`, with a fixed id, writer 32 zeros and `changed_at_ms` 0, never written
  to the journal; any real version beats it).

Ruling: the on-flash line is the protocol's record envelope (JSON) plus a CRC-32, one line per version — why:
append-only lines survive a power cut except for the last, the CRC tells a torn or damaged line from a good one, and
plan 4 pushes the JSON as it is — cost if wrong: a binary format later, behind `record_line.h` only.
Ruling: record ids are the writer prefix plus a counter, not random per record — why: unique without trusting the RNG
before Wi-Fi starts; the writer id itself is random (Task 2) — cost if wrong: a 2^-64 clash with a web-made UUID;
switch `make_record_id` to 128 random bits.
Ruling: an append that returned an error is cut back at once (the one rewrite besides the torn tail) — why: LittleFS
keeps what `fwrite` put in the file even when `fsync` then fails, and the next ok append would follow those bytes on
the same line, so a set the screen confirmed would fail its CRC at the next start — cost if wrong: none; the bytes cut
were never confirmed.
Ruling: the journal drops nothing in 3b; "drop the oldest acknowledged month when nearly full" comes with plan 4,
where an acknowledged number first exists — why: until sync every record is unacknowledged, so the rule can never
fire — cost if wrong: none for ~10 years of logging (4 MB, ~200 B a set).

Ruling (preflight F4): `components/demo` REQUIRES `journal` from this task, and the task ends with a device build —
why: demo gets a journal header here and every component with a CMakeLists builds, so Task 2's build would fail —
cost if wrong: none.
Ruling (preflight F6): the journal offers `get_newest_change_ms()`, not seconds — why: the floor of Task 4 and every
record time are milliseconds — cost if wrong: approximate times land before existing records.
Ruling (preflight F20): the GLOSSARY "Record" row stops saying an id is random 128-bit — why: the ids made here are a
prefix plus a counter — cost if wrong: none.

- [ ] **Step 1: Write the failing tests.** `record_line_test.cpp`: `round_trip` (every kind, hidden, approximate, seq
  0 and 2^40, data with `"` and `é`) decodes equal; `unknown_kind_is_other_and_round_trips` (`trigger`);
  `crc_detects_a_changed_byte`; `cut_line_fails` for every prefix length; `crc32("123456789") == 0xcbf43926`;
  `conflicts_fixture` (every case of `PROTOCOL_DIR "/fixtures/conflicts.json"`: `is_newer(incoming, stored) ==
  incoming_wins`); `protocol_fixtures_decode` (each `PROTOCOL_DIR "/fixtures/records/*.json"` decodes with
  `decode_record_json`). `journal_test.cpp`: `new_journal_writes_meta`; `append_assigns_seq_and_writer`;
  `reopen_replays_in_order`;
  `torn_tail_at_every_offset` (append 3 records, `cut_file` at every offset inside the third line, reopen: exactly the
  first two, file cut to their length, a new append then reads back as the third); `damaged_middle_line_is_skipped`
  (counted, later lines kept); `full_refuses_and_deletes_nothing` (capacity so the reserve is hit: `storage_full`,
  file bytes and record count unchanged; `set` still fits where `edit` is refused);
  `failed_write_keeps_seq`; `failed_write_cuts_its_bytes` (`set_failing_after(20)`: `storage_failed`; the file is
  back to its old length; the next append is ok; reopen: every ok record, nothing skipped);
  `failed_cut_turns_read_only` (`set_failing_after` + `set_truncate_failing`: state `read_only`, the next append
  `unsupported`; reopen cuts the torn tail and keeps every ok record); `other_files_are_ignored` (a `meta.json.tmp`);
  `read_only_never_writes` (no `meta.json` created, no torn tail cut, append
  `unsupported`); `missing_meta_takes_newest_writer`; `record_ids_continue_after_reopen`;
  `inline_writer_is_busy_until_its_job_runs` (with `FakeScheduler`).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL (missing headers).
- [ ] **Step 3: Implement** as in Interfaces; GLOSSARY rows.
- [ ] **Step 4: Run** `firmware/tools/test-host.sh` → pass; `firmware/tools/device.sh build` → ok.
- [ ] **Step 5: Commit** `feat: the journal's records and month files`.

### Task 2: The journal on the device

**Files:**
- Create: `components/journal/include/journal/model/mount_rule.h`, `src/model/mount_rule.cpp`,
  `components/journal/include/journal/adapter/{journal_partition,littlefs_journal_files,worker_journal_writer}.h`,
  `src/adapter/{journal_partition,littlefs_journal_files,worker_journal_writer}.cpp`,
  `components/journal/idf_component.yml`, `tests/host/journal/mount_rule_test.cpp`
- Modify: `components/journal/CMakeLists.txt` (adapter sources, `REQUIRES … esp_partition esp_hw_support freertos`,
  `joltwallet__littlefs`; like `logbook`'s file it returns early when not `ESP_PLATFORM`: the host tests and the sim
  glob `src/model` and `src/service` themselves and never compile `src/adapter`), `main/app_main.cpp`,
  `main/CMakeLists.txt`, `dependencies.lock`, `tools/device.sh`
  (`restore`, new `journal-init`), `tools/tests/device_sh_test.sh` (rewritten set-up, the rule below), `docs/DEVELOPMENT.md`

**Interfaces:**
- Consumes: Task 1's `Journal`, `JournalFiles`, `JournalWriter`.
- Produces:
  - `enum class MountAction { use, format_blank, leave_untouched };
    MountAction decide_mount(bool did_mount, bool are_first_blocks_blank)` (pure): mounted → `use`; not mounted and
    blocks 0 and 1 all `0xFF` → `format_blank`; otherwise `leave_untouched`.
  - `journal::JournalMount mount_journal(bool may_format)` (`struct JournalMount { JournalState state; std::string reason; }`):
    `esp_vfs_littlefs_register` at `/journal`, partition label `journal`, `format_if_mount_failed = false`; on a
    failed mount reads the first 8 KB with `esp_partition_read`, follows `decide_mount` (`esp_littlefs_format`, then
    mount again); `leave_untouched` → `unavailable`, logged once with the reason. With `may_format` false (a safe start)
    `format_blank` is treated as `leave_untouched`: nothing is written.
  - `class LittlefsJournalFiles final : public JournalFiles` over `/journal` with POSIX calls: `append_and_sync` =
    `fopen("ab")`, `fwrite`, `fflush`, `fsync`, `fclose`, each checked; `replace_file` = write `<name>.tmp`, fsync,
    `rename` (LittleFS renames atomically); free/total from `esp_littlefs_info`.
  - `class WorkerJournalWriter final : public JournalWriter { WorkerJournalWriter(Journal&, shared::Scheduler&
    main_loop); }`: one FreeRTOS task ("journal", 8 KB stack in internal RAM, priority 1 below the main loop) and a
    queue of 8; `append` posts the job, the task runs `Journal::append`, `on_done` is posted to the main loop; the
    status is cached on the main loop from each result. `void refresh_status()` reads `Journal::get_status()` into the
    cache; it is called after the journal is opened, while no job is queued (the writer is built before the open, so
    its first cache says `unavailable`).
  - The writer id of a new journal: 16 bytes from `esp_fill_random` between `bootloader_random_enable()` and
    `bootloader_random_disable()` (`bootloader_random.h`; `main/CMakeLists.txt` REQUIRES `bootloader_support`), drawn
    in `app_main` before `new Device` (the Wi-Fi radio) and kept; `make_writer_id` only returns those bytes, whenever
    the journal asks.
  - `app_main`: after NVS and before `new Device`: `mount_journal(!is_safe_start)`, `Journal` (read-only in a safe start), `open`
    once (counting records), log one line `journal: <state>, <n> records, <skipped> skipped, writer <first 8 hex>,
    <ms> ms`, keep the `Journal` and a `WorkerJournalWriter` in `Device` (Task 6 hands them to the app), and call
    `refresh_status()` once the journal is open. Task 6
    replaces this `open` with `history::load_training` (which opens the journal and fills the store in one pass):
    the journal is opened exactly once per start.
  - `tools/device.sh restore <file>`: writes the backup with the `journal` partition's range left out (two
    `write_flash` pieces; offsets read from `firmware/partitions.csv`); `restore --include-journal <file>` writes the
    whole file. `device.sh journal-init`: reads the journal's first 8 KB; if it holds the LittleFS magic `littlefs`
    in block 0 or 1, refuses ("the journal partition holds a journal"); else `erase_region` on the journal range only.
- `docs/DEVELOPMENT.md`: the journal partition, `journal-init` (once per board; erases only a region without a
  journal), the restore guard.

Ruling: the firmware formats only a blank (all `0xFF`) partition; foreign data (this board's old commute art lay at
0xb00000) is cleared by `device.sh journal-init`, a deliberate tool step — why: no mount error can ever make the
firmware format a real journal — cost if wrong: one `journal-init` run per new board.
Ruling: the journal opens and replays in `app_main` under the boot screen, before `start_app` — why: the app then
starts from the whole log and no screen waits on storage — cost if wrong: a longer boot once the journal is years
long; the logged `ms` shows when a snapshot is needed.
Ruling: pin `joltwallet/littlefs` exactly, as `components/board/idf_component.yml` pins its components: add it as
`"^1"`, build once, then write the resolved version as `==<x.y.z>` from `dependencies.lock` and commit both (the
registry was unreachable while planning; it answers now) — cost if wrong: none, the lock pins it.

**Rule (Global-Constraint level): `device_sh_test.sh` must be unable to reach a real serial port or the real
`esptool.py`.** Its set-up, before any `device.sh` call (the existing ones too):
- a fake install in its temp folder: `WORKOUT_ESP_DIR=$tmp/esp`, with `$tmp/esp/esp-idf/export.sh` that only does
  `export PATH="$tmp/bin:$PATH"`, and `$tmp/esp/esp-idf/tools/cmake/version.cmake` with the three
  `set(IDF_VERSION_MAJOR|MINOR|PATCH n)` lines of the pinned release (read from `tools/deps.txt`);
- a fake `$tmp/bin/esptool.py` (executable), and `export PATH="$tmp/bin:/usr/bin:/bin"`;
- `unset ESPPORT IDF_PATH IDF_TOOLS_PATH IDF_PYTHON_ENV_PATH`; `WORKOUT_DEV_DIR` and `DEVICE_LOCK_DIR` stay in `$tmp`;
- the guard: `found="$(bash -c '. "$1" >/dev/null; command -v esptool.py' _ "$tmp/esp/esp-idf/export.sh")"`; unless
  `$found` is `$tmp/bin/esptool.py`, the test exits 1 before running `device.sh`.
Do not run any `restore <file>` or `journal-init` case until this set-up and guard are in place, Step 2 included.

Ruling (preflight F1): the test runs on the fake install above — why: `export.sh` puts the real `esptool.py` in front
of any fake on `PATH`, and `read_serial_port` still returns `/dev/cu.usbserial-16` under `WORKOUT_DEV_DIR`, so the old
set-up would have written the test file over the board's whole flash — cost if wrong: the board's flash and journal are
overwritten.
Ruling (preflight F5): the worker writer's cached status is refreshed after the journal opens — why: cached at
construction it says `unavailable`, HOME disables the action and no append ever corrects it — cost if wrong: logging is
dead on the board.
Ruling (preflight F7): the writer id's bytes are drawn before `new Device` and handed out later — why: the bootloader
RNG must be off before the radio starts, and Task 6 opens the journal after `Device` exists — cost if wrong: the RNG
switched on with the radio up on a new board.
Ruling (preflight F20): a safe start never formats — why: a safe start keeps every store read-only — cost if wrong: a
blank partition is formatted one start later.

- [ ] **Step 1: Write the failing tests:** `mount_rule_test.cpp` (the three cases of `decide_mount`);
  `device_sh_test.sh` (set up as the rule below says; the fake `esptool.py` records its arguments, and each case
  checks that the record file was written or, for a refusal, that it holds no write or erase); `restore <file>` (a file of
  16 MB) calls `write_flash` twice and no range overlaps `0xb00000`–`0xefffff`; `restore --include-journal <file>`
  writes from 0; `journal-init` with a fake `read_flash` result holding `littlefs` at byte 8 refuses (exit 1, no
  `erase_region`), with all `0xFF` calls `erase_region 0xb00000 0x400000`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` and `bash firmware/tools/tests/device_sh_test.sh` → FAIL.
- [ ] **Step 3: Implement**; `firmware/tools/device.sh build` (pin littlefs as in the ruling, commit the lock).
- [ ] **Step 4: Run** host tests, `device_sh_test.sh`, `sim.sh shots` → pass; `device.sh build` → ok, report the app
  partition's free %.
- [ ] **Step 5: Commit** `feat: the journal on the LittleFS partition, the restore guard`.

### Task 3: Exercises, routines, equipment and settings records, seeded from protocol/seed.json

**Files:**
- Create in `components/exercises/`: `include/exercises/model/{muscle_group,exercise,exercise_record,seed_exercises,
  weight_text}.h`, `src/model/*.cpp`, `CMakeLists.txt`; in `components/routines/`: `include/routines/model/{routine,
  routine_record,seed_routines}.h`, `src/model/*.cpp`, `CMakeLists.txt`; in `components/session/`:
  `include/session/model/{session,equipment,session_record}.h`, `src/model/*.cpp`, `CMakeLists.txt`; in
  `components/history/`: `include/history/model/training_settings.h`, `src/model/training_settings.cpp`,
  `CMakeLists.txt`; `tools/make_seed_records.py`, `components/journal/include/journal/model/seed_records.inc`
  (generated), `components/journal/include/journal/model/seed_records.h`, `src/model/seed_records.cpp`,
  `protocol/fixtures/records/{weight_chip,handle}.json`
- Each new `CMakeLists.txt` `REQUIRES` the components its sources include (`shared json journal`, and the slices below
  it; `session` also `calendar local_time`)
- Modify: the four slices' `README.md`, `docs/GLOSSARY.md`, `protocol/README.md` (only if plan 2 left them out: the
  `weight_chip` and `handle` data fields, the settings fields this plan adds, the device's extra exercise field
  `handle_id`; never a change to a field plan 2 defined)
- Test: `tests/host/exercises/{exercise_record_test,weight_text_test,muscle_group_test}.cpp`,
  `tests/host/routines/routine_test.cpp`, `tests/host/session/session_record_test.cpp`,
  `tests/host/history/training_settings_test.cpp`, `tests/host/journal/seed_records_test.cpp`

**Interfaces:**
- Consumes: `journal::Record`, `RecordId`, `decode_record_json`; `protocol/README.md` ("Kinds and data fields", "Seed
  data"), `protocol/seed.json`, `protocol/fixtures/records/*.json`.
- Produces:
  - `exercises`: `enum class MuscleGroup : uint8_t { chest, back, shoulders, biceps, triceps, forearms, core, quads,
    hamstrings, glutes, calves, traps };` (the protocol's 12 keys, in its order) `kMuscleGroupCount = 12`;
    `std::string_view to_group_key(MuscleGroup)` (`"chest" … "core" … "traps"`), `std::optional<MuscleGroup>
    parse_group_key(std::string_view)`; `bool is_synergistic(MuscleGroup, MuscleGroup)` (chest+triceps, back+biceps),
    `bool is_antagonistic(…)` (chest+back, biceps+triceps); `bool is_front_view(MuscleGroup)` (chest, core, biceps,
    quads, shoulders, forearms).
    `enum class Equipment : uint8_t { dumbbell, barbell, bodyweight, machine };`
    `struct Exercise { journal::RecordId id; std::string name; std::string short_name; MuscleGroup primary =
    MuscleGroup::chest; std::vector<MuscleGroup> secondary; Equipment equipment = Equipment::dumbbell; int32_t
    weight_g = 0; int32_t sets = 3; int32_t reps = 10; int32_t rest_s = 90; std::string note; std::optional<
    journal::RecordId> handle_id; int32_t dumbbell_count = 2; std::string picture; bool is_hidden = false;
    std::string other_keys = "{}"; };` (`picture`: a built-in picture key, Task 8; empty: none. `other_keys`: below.)
    `int32_t get_default_dumbbell_count(Equipment)` (R45: 2 for dumbbell, else 1).
    `std::string make_short_name(std::string_view name)` (E13: the first word, cut to 5 letters, upper case).
    `std::string encode_exercise_data(const Exercise&)`, `shared::Result<Exercise> decode_exercise(const
    journal::Record&)`. `std::vector<Exercise> make_seed_exercises()`. `std::string to_kg_text(int32_t grams)`:
    `8000 → "8"`, `8250 → "8.25"`, `52500 → "52.5"`, `0 → "0"`, `-500 → "-0.5"`.
  - `routines`: `struct RoutineEntry { journal::RecordId exercise_id; int32_t sets; int32_t reps; int32_t rest_s; };`
    `struct Routine { journal::RecordId id; std::string name; std::string short_name; std::string type; std::string
    note; std::vector<RoutineEntry> entries; int32_t variant_position = -1; std::vector<std::vector<RoutineEntry>>
    variants; bool is_hidden = false; std::string other_keys = "{}"; };` (`type`: the stored key, `full_body` …, or any
    text; `entries`: the protocol's `items` without the `{"variant_block":true}` item; `variant_position`: that
    item's index in `items` (= the index in `entries` the block sits before; `entries.size()` = at the end); −1 = no
    block.) Decode: a block item without variants → dropped (−1); variants without a block item → the block at the
    end; a second block item → ignored. `std::string get_variant_tag(const Routine&, int32_t variant_index)` (short
    name + `index + 1`: `"B1"`; empty for −1). `std::vector<SessionItem> get_session_items(const Routine&, int32_t
    variant_index)` with `struct SessionItem { RoutineEntry entry; bool is_variant; };` in list order, the variant's
    entries at `variant_position`. `struct Rotation { std::vector<journal::RecordId> routine_ids; std::string
    other_keys = "{}"; };` codecs `encode_routine_data`, `decode_routine`, `encode_rotation_data`, `decode_rotation`;
    `make_seed_routines()`, `make_seed_rotation()`.
  - `session`: `struct Session { journal::RecordId id; std::optional<journal::RecordId> routine_id; int32_t
    variant_index = -1; int64_t started_at_ms = 0; calendar::Date day; bool is_approximate = false; bool is_hidden =
    false; int64_t changed_at_ms = 0; std::string other_keys = "{}"; };` (`variant_index` 0-based; the record's
    `variant` is 1-based or null. `changed_at_ms`: the record's, for R22.)
    `struct LoggedSet { journal::RecordId id; journal::RecordId session_id; journal::RecordId exercise_id; int32_t
    set_number = 1; int32_t weight_g = 0; int32_t reps = 0; int64_t logged_at_ms = 0; bool is_approximate = false; bool
    is_hidden = false; int64_t changed_at_ms = 0; uint64_t seq = 0; std::string other_keys = "{}"; };`
    `struct WeightChip { journal::RecordId id; int32_t weight_g; int32_t count; bool is_hidden = false; std::string
    other_keys = "{}"; };` `struct Handle { journal::RecordId id; std::string name; int32_t weight_g; int32_t count;
    bool is_default = false; bool is_hidden = false; std::string other_keys = "{}"; };` codecs for all four;
    `make_seed_chips()`, `make_seed_handles()`.
  - `history`: `struct TrainingSettings { int32_t weekly_target = 2; int32_t remind_after_days = 3; int32_t
    heads_up_days = 1; int32_t session_gap_min = 120; std::string other_keys = "{}"; };` codecs; `make_seed_settings()`
    (the seed record's `weekly_target`, the other fields at these defaults).
  - **Data keys are the protocol's** (`protocol/README.md` "Kinds and data fields"; where this list and the README
    differ, the README wins): exercise `name short primary secondary[] equipment dumbbells weight_g sets reps rest_s
    note picture` plus the device's `handle_id` (null or an id); `short` and `picture` may be null (→ empty; written
    as null when empty); `dumbbells` is written always, read when a positive integer, else
    `get_default_dumbbell_count`. Routine `name short type note items[] variants[[…]]`, an item
    `{exercise_id sets reps rest_s}` or `{"variant_block":true}`. Rotation `routine_ids[]`. Settings `weekly_target`
    plus `remind_after_days heads_up_days session_gap_min`. Weight chip `weight_g count`; handle `name weight_g count
    is_default`. Session `routine_id` (or null) `variant` (1-based or null) `started_at_ms day` (`YYYY-MM-DD`). Set
    `session_id exercise_id set_no weight_g reps logged_at_ms`. Group and equipment values are the keys
    (`"core"`, `"dumbbell"`). A field in bold in the README missing or of the wrong type → `protocol_invalid` (a set
    without `session_id`, `exercise_id`, `weight_g`, `reps` or `logged_at_ms`; a session without `day`; an exercise
    without `name`, `primary` or `equipment`); other missing fields take the defaults above.
  - **Unknown keys survive a device edit:** each decode keeps the data object's keys it doesn't know in `other_keys`
    (a JSON object) and each encode writes them back after its own keys, so a field the web app or a newer firmware
    added is never dropped when the device writes a new version of that record.
  - **Seeds come from `protocol/seed.json`, verbatim:** `tools/make_seed_records.py` (stdlib only; run from the repo
    root as `python3 -I firmware/tools/make_seed_records.py`) reads `protocol/seed.json` and writes
    `seed_records.inc`: one `SEED_RECORD("<the record's JSON, C-escaped>")` per record of `seed.json`, in its order,
    nothing added or changed. `journal::get_seed_records()` (`seed_records.h`) decodes them with
    `decode_record_json` (`seq` 0, writer 32 zeros, `changed_at_ms` 0 — as R17 has them); each slice's
    `make_seed_*()` decodes the seeds of its kind with its codec. Nothing in this plan restates seed content: names,
    groups (`core`, not `abs`), equipment (front squats, bench press, deadlifts `barbell`; sit-ups, Russian twists
    `bodyweight`), `weight_g` 0, `short` null, routine `type` `full_body`, the notes and the variant block positions
    are seed.json's. The 15 picture keys (= the exercise slugs): `front-squats bench-press bent-over-rows calf-raises
    biceps-curls lateral-raises sit-ups shrugs decline-fly russian-twists deadlifts shoulder-press decline-press
    reverse-raises skull-crushers`. The script fails when seed.json lacks one of them or holds a record whose id is not
    `seed_id(kind, slug)`.
  - **The equipment seeds are seed.json's too:** plan 2 adds the default handle and the two weight chips to
    `seed.json` (kind/slug `handle/default`, `weight_chip/2.5`, `weight_chip/0.5`; ids `fa55a31e…`, `4b6aae04…`,
    `42854161…` as the server computed them). `seed.json` holds 22 records; the device seeds exactly those 22 and
    appends nothing of its own (an extra built-in would duplicate a record). The script takes them like every other record; it fails (and the task stops and reports) when `seed.json` holds no
    `handle` record or fewer than two weight chip records — never invent them on the device. The values expected
    (the Dumbbell mockup's): "Dumbbell handle" 1250 g × 2, default; chips 2500 g × 4 and 500 g × 8; where seed.json
    differs, seed.json wins and the tests below take its values.
  - **Struct fields vs data keys** (the JSON keys are the Contract's, never the C++ names): `short_name` ↔ `short`,
    `dumbbell_count` ↔ `dumbbells`, `entries` + `variant_position` ↔ `items` (with the block item), `variant_index`
    (0-based, −1) ↔ `variant` (1-based, null), `started_at_ms` ↔ `started_at_ms`, `set_number` ↔ `set_no`,
    `logged_at_ms` ↔ `logged_at_ms`, `is_hidden` ↔ the envelope's `hidden`, `is_approximate` ↔ the envelope's
    `approx`.
  - `protocol/fixtures/records/weight_chip.json` and `handle.json`: one valid record each, writer `d1…d1` like the
    other fixtures, only if plan 2 has not added them (the server's fixture test names its kinds, so new files
    don't touch it).
- GLOSSARY: "Variant block" (the place in a routine's list where the chosen variant's exercises go; the device
  shows it as one row "Variant"), "Training settings" (weekly target, remind after, heads-up, session gap: records,
  so the web app edits them too).

Ruling: seeds are built-in records with `changed_at_ms` 0 and no `seq`, applied before the journal and never written
to it, generated from `protocol/seed.json` verbatim (R17: the single source) — why: a device set up before the server
can't overwrite an edit made on the web with a newer copy of the seed, any real version wins, and the two sides
can't drift — cost if wrong: none for the device.
Ruling (controller, after plan 2's final review): the record format is the server Contract's exactly
(`protocol/README.md` is the source of truth: `changed_at_ms` and every other time in ms, `approx`, the Contract's
kind names, its data keys, `day` on every session) and the default handle and chips come from `protocol/seed.json`
(plan 2 adds `handle/default`, `weight_chip/2.5`, `weight_chip/0.5` and re-applies the seed on every start) — why: one format and
one seed on both sides, or seed records duplicate and stats drop sessions — cost if wrong: a re-encode of the journal
before plan 4; none while 3b only reads seed.json.
Ruling: the domain structs keep 0-based `variant_index` and `entries` + `variant_position`; only the codecs speak the
protocol's 1-based `variant` and `items` with a block item — why: the rules and screens index lists — cost if wrong:
none outside the codecs.
Ruling: decodes keep unknown data keys (`other_keys`) and write them back — why: the seed routines already carry a
`note` and the web app (plan 5) may add fields; a device edit must not erase them — cost if wrong: a field lost on
the first device edit.
Ruling: the session list follows the routine's order with the variant block at its place (design "Variants"); the
SessionSet mockup lists B1 at the end — cost if wrong: one function, `get_session_items`.
Ruling: calf raises use dumbbells and Russian twists are bodyweight, as seed.json has them (open owner question) —
cost if wrong: one seed field, editable.

Ruling (preflight F9): the unknown-key tests inject `x_extra` — why: no fixture has a key its codec doesn't know, so
the old check passed with `other_keys` dropped — cost if wrong: none.
Ruling (preflight F18): seed ids are compared as literals — why: the host tests have no SHA-256, and
`make_seed_records.py` already checks every id against `seed_id` — cost if wrong: none.

- [ ] **Step 1: Write the failing tests:** `seed_records_test` (every seed.json record decodes — 15 exercises, 2
  routines, a rotation, settings, a handle, two weight chips; ids unique; the ids of
  `exercise/front-squats` == `3dc2b587efdd71d81810a42c910d4fd0`, `routine/routine-a`, `routine/routine-b`,
  `rotation/main` and `settings/main` compared as literals copied from `seed.json`; writer 32 zeros, time 0,
  `seq` 0); each codec round-trips every seed of its
  kind and every `protocol/fixtures/records/*.json` of its kind (decode → encode → decode equal; each codec test also adds
  `"x_extra":1` to the data before decoding and checks the re-encoded data still holds it); `decode_set` without `session_id` → `protocol_invalid`; a session's
  `variant` 1 ↔ `variant_index` 0, null ↔ −1; Routine A's block at the end (`variant_position == 4`), Routine B's at
  2; `to_kg_text` cases above; `make_short_name("Shoulder press") == "SHOUL"`; pairs (`is_synergistic(chest,
  triceps)`, not `(chest, back)`; `is_antagonistic(biceps, triceps)`); `parse_group_key("core")`, `"abs"` → nullopt;
  seeds: 15 exercises; Routine B's `get_session_items(b, 0)` names in order Deadlifts, Shoulder press, Skull
  crushers, Biceps curls, Russian twists, Dumbbell reverse raises, Standing calf raises with the middle three
  `is_variant`; `get_variant_tag(b, 1) == "B2"`; Routine A with `variant_index` −1 gives its four main entries only.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL.
- [ ] **Step 3: Implement**; run `python3 -I firmware/tools/make_seed_records.py` (repo root) to write the `.inc`.
- [ ] **Step 4: Run** host tests → pass; `firmware/tools/device.sh build` → ok.
- [ ] **Step 5: Commit** `feat: exercise, routine, session and equipment records, seeded from protocol/seed.json`.

### Task 4: The training store, record times and the session rules

**Files:**
- Create: `components/journal/include/journal/model/record_time.h`, `src/model/record_time.cpp`;
  `components/history/include/history/model/training_state.h`, `src/model/training_state.cpp`,
  `include/history/service/training_store.h`, `src/service/training_store.cpp`;
  `components/session/include/session/model/{session_rules,rest_timer}.h`, `src/model/{session_rules,rest_timer}.cpp`
- Test: `tests/host/journal/record_time_test.cpp`, `tests/host/history/training_store_test.cpp`,
  `tests/host/session/{session_rules_test,rest_timer_test}.cpp`

**Interfaces:**
- Consumes: Tasks 1 and 3.
- Produces:
  - `struct RecordTime { int64_t unix_ms; bool is_approximate; };` `inline constexpr int64_t kBuildFloorUnixMs =
    1798066800000;` (2026-12-24 00:00 Stockholm) `RecordTime make_record_time(bool is_clock_known, int64_t
    wall_unix_ms, int64_t uptime_ms, int64_t floor_unix_ms)`: known → `{wall, false}`; else `{max(floor,
    kBuildFloorUnixMs) + uptime_ms, true}`. **The floor is fixed once per run:** the app computes it when the journal
    has been opened (the max of the journal's newest `changed_at_ms` and the clock service's last date at 00:00
    Stockholm) and passes the same value on every call; it never re-reads the journal's newest time after an append
    (that would add the uptime again for every record and stretch the gaps between sets past the 2 h rule).
  - `struct TrainingState { std::vector<exercises::Exercise> exercises; std::vector<routines::Routine> routines;
    routines::Rotation rotation; TrainingSettings settings; std::vector<session::WeightChip> chips;
    std::vector<session::Handle> handles; std::vector<session::Session> sessions; std::vector<session::LoggedSet>
    sets; };` (sets sorted by `logged_at_ms`, then `seq`), lookups `find_exercise`, `find_routine`, `find_session`
    (return `const T*` or nullptr; hidden ones included). `bool is_set_counted(const TrainingState&, const
    session::LoggedSet&)` and `bool is_session_counted(const TrainingState&, const session::Session&)` (below).
  - `class TrainingStore { public: TrainingStore(journal::JournalWriter&);
    void apply(const journal::Record&);  // replay and seeds: kept only when is_newer than the kept version; kind
                                         // `other` and records that fail their codec are ignored (counted)
    void finish_load();                  // sorts; call once after replay
    const TrainingState& get_state() const; journal::JournalStatus get_status() const; bool is_writing() const;
    void log_set(const session::LogSetRequest&, journal::RecordTime now, std::function<void(shared::Result<
      session::LoggedSet>)> on_done);
    void hide_set(const journal::RecordId& set_id, journal::RecordTime now, std::function<void(shared::Result<void>)>);
    void set_session_variant(const journal::RecordId& session_id, int32_t variant_index, journal::RecordTime now,
      std::function<void(shared::Result<void>)>);
    void save(std::vector<journal::Record> records, std::function<void(shared::Result<void>)> on_done);  // edits (3c)
    std::function<void()> on_changed; };`
    A constructor helper `void load_seeds(TrainingStore&)` applies every seed (`journal::get_seed_records()`). Every
    write: `busy` at once when `is_writing()`; else builds the records and **stamps each** with `changed_at_ms =
    max(now.unix_ms, kept version's changed_at_ms + 1)` and `approx = now.is_approximate` (R9's bump; `save` stamps
    the records it is given the same way), calls the writer, and only on ok applies the written records, calls
    `on_changed`, then `on_done`. A failure leaves the state as it was.
  - `session_rules.h`: `struct LogSetRequest { std::optional<journal::RecordId> routine_id; int32_t variant_index =
    -1; journal::RecordId exercise_id; int32_t weight_g = 0; int32_t reps = 0; };`
    **What counts** (R22, design "Deletes"): a session counts when it is not hidden, or when it is hidden and one of its
    non-hidden sets has a `changed_at_ms` later than the session's; a set counts when it is not hidden and its session
    exists and counts. `bool is_session_counted(const Session&, std::span<const LoggedSet> sets)`, `bool
    is_set_counted(const LoggedSet&, std::span<const Session>, std::span<const LoggedSet>)` — every day, count, rule
    and stat in 3b and 3c uses these, never `is_hidden` alone.
    `std::optional<journal::RecordId> find_running_session(std::span<const Session>, std::span<const LoggedSet>,
    int64_t now_ms, int64_t gap_ms)`: the newest counted session that has a counted set, whose newest counted set is
    less than `gap_ms` before `now_ms`. A session whose sets are all hidden is not running (ruling below).
    `struct LogSetPlan { std::optional<Session> new_session; LoggedSet set; };`
    `LogSetPlan plan_log_set(std::span<const Session>, std::span<const LoggedSet>, const LogSetRequest&,
    journal::RecordTime now, int64_t gap_ms, const std::function<journal::RecordId()>& make_id)`: joins the running
    session when its routine is the request's, else a new session (started now, `day` = the Stockholm date of now —
    every session record carries `day`: the server's stats drop a session without it; sessions never overlap, so the
    old one has ended); `set_number` = this session's counted sets of the exercise + 1.
    `int32_t count_sets_done(std::span<const LoggedSet>, const journal::RecordId& session_id, const
    journal::RecordId& exercise_id)`.
    `struct SetPrefill { int32_t weight_g; int32_t reps; };` `SetPrefill get_prefill(std::span<const Session>,
    std::span<const LoggedSet>, const exercises::Exercise&, const routines::RoutineEntry* entry, std::optional<
    journal::RecordId> current_session, int32_t set_number)` (S4, S4a): the newest earlier session (not the current
    one) with counted sets of this exercise, any routine: its set `set_number`, or its last set when it had fewer;
    else this session's previous set of the exercise; else the exercise's `weight_g` and the entry's reps (the
    exercise's when no entry).
    `calendar::Date get_session_day(const Session&)` (the record's `day`).
  - `rest_timer.h`: `struct RestView { bool is_shown; bool is_over; int32_t seconds; int32_t permille; };`
    `RestView get_rest(int64_t last_set_ms, int32_t rest_s, int32_t extra_s, int64_t now_ms)`: shown from the set
    until `rest + 599 s` past it; `seconds` left (over: seconds past the end), `permille` elapsed (1000 when over);
    `inline constexpr int32_t kRestStepS = 60;`.

Ruling: undo writes a hidden version of the set; a session whose sets are all hidden stays as a record but counts for
nothing (no training day, not running), so the next set after undoing a session's only set starts a new session —
why: deletes are hidden flags (design "Deletes"), nothing is removed, and one rule is simpler than a running session
with no sets — cost if wrong: one empty session record per such undo; one filter in `find_running_session`.
Ruling: a set logged in another routine while a session runs starts a new session — why: sessions never overlap, so
the heat map, suggestion and rotation each see one routine per session — cost if wrong: one branch in
`plan_log_set`.
Ruling: switching the variant after the session started writes a new version of the session record; logged sets
stay where they are — cost if wrong: the rotation continues from the variant switched to.
Ruling: the rest countdown counts from the last set's record time, so it survives a reboot; `+1 MIN` is kept in NVS
(`app/rest_extra` = `<set id> <seconds>`) by the session controller — cost if wrong: a reboot during rest loses the
added minute.
Ruling: the approximate-time floor is fixed once per run — why: re-reading the newest record each time adds the
uptime again per record (sets 2 min apart would land 30, 62, 96 … min apart), which splits sessions and breaks the
rest timer while the clock is unset — cost if wrong: none; times stay monotonic within a run and the R9 bump orders
versions across runs.

- [ ] **Step 1: Write the failing tests.** `record_time_test`: known clock → exact; unknown → `floor + uptime`,
  approximate; a floor below `kBuildFloorUnixMs` is raised to it. `session_rules_test`: `same_session_until_the_gap`
  (sets at t and t + 7 199 000 ms → one session; t + 7 200 000 → `new_session` set);
  `another_routine_starts_a_new_session`; `set_numbers_count_visible_sets` (a hidden set frees its number);
  `undone_only_set_is_not_running`; `hidden_session_counts_again_after_a_later_set` (R22: session hidden at T, a set
  changed at T + 1 → counted; a set changed at T − 1 → not); `prefill_per_set_number` (last time 15, 14 kg → sets 1,
  2 start at 15, 14; set 3 at 14); `prefill_before_the_first_session` (exercise weight, entry reps);
  `session_day_past_midnight` (started 23:30, a set at 00:40 → the first date, from `day`). `rest_timer_test`: 90 s
  rest, 38 s after → 52 left, permille 422; 98 s after → over, 8; +60 extra moves the end; hidden after `rest + 599`.
  `training_store_test` (Inline writer, `FakeScheduler`, `MemoryJournalFiles`): `later_version_wins_on_replay`
  (seed then an edit with time 5 → the edit; an older approximate tie loses); `log_set_writes_session_and_set_once`
  (one append with two records, `on_done` after the job runs, state updated before `on_done`; the session record's
  data has `day` and a 1-based `variant`, the set's `set_no` and `logged_at_ms`);
  `second_log_while_writing_is_refused` (two `log_set` calls before the scheduler runs → the second gets `busy`; one
  set in the journal, set number 1; after the job the next log is number 2);
  `undo_in_the_same_ms_wins` (log, then `hide_set` with the same `RecordTime`: the hidden version has
  `changed_at_ms` + 1, wins live and after a reopen and replay); `failed_write_leaves_state` (`set_failing(true)`:
  `storage_failed`, no set in the state); `full_journal_refuses_the_set` (`storage_full`); `log_without_clock`
  (approximate `RecordTime` → the records carry `approx: true` and a time ≥ the newest record);
  `record_time_is_steady_within_a_run` (floor fixed, sets at uptime 30, 32, 34 min → record times 2 min apart, one
  session); `hide_set_hides_and_frees_the_number`; `unknown_kind_is_ignored`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests → pass.
- [ ] **Step 5: Commit** `feat: the training store and the session rules`.

### Task 5: Training days, the heat map, the suggestion and the reminder (pure)

**Files:**
- Create: `components/history/include/history/model/{training_days,heat_map,home_summary}.h`, `src/model/*.cpp`;
  `components/suggestion/{CMakeLists.txt,include/suggestion/model/suggestion.h,src/model/suggestion.cpp}`;
  `components/reminder/{CMakeLists.txt,include/reminder/model/reminder.h,src/model/reminder.cpp}`; their READMEs
- Test: `tests/host/history/{training_days_test,heat_map_test,home_summary_test}.cpp`,
  `tests/host/suggestion/suggestion_test.cpp`, `tests/host/reminder/reminder_test.cpp`

**Interfaces:**
- Consumes: `TrainingState`, `get_session_day`, `find_running_session`, `routines::get_session_items`.
- Produces:
  - `std::vector<int32_t> get_training_days(const TrainingState&)`: sorted unique `calendar::to_day_number` of
    `get_session_day` for every counted session with at least one counted set (`is_session_counted`, `is_set_counted`).
  - `enum class DayMark : uint8_t { empty, trained, trained_this_week, future };`
    `struct HeatWeek { calendar::Date monday; std::array<DayMark, 7> days; bool is_fulfilled; };`
    `struct HeatMonth { int32_t month; std::vector<HeatWeek> weeks; };`
    `std::vector<HeatMonth> make_heat_map(std::span<const int32_t> training_days, calendar::Date today, int32_t
    weekly_target, int32_t week_count = 16)`: the last `week_count` weeks ending with this one, grouped by the month
    each Monday falls in; days after today `future`; `is_fulfilled` = trained days ≥ target (the current week too,
    once reached).
  - `struct RunningSummary { journal::RecordId session_id; std::optional<journal::RecordId> routine_id; int32_t
    variant_index; int32_t set_count; int32_t minutes_since_last_set; int64_t ends_at_ms; };`
    `struct HomeSummary { calendar::Date today; int32_t this_week_count; int32_t weekly_target; std::optional<int32_t>
    days_since_last; std::vector<HeatMonth> heat_map; std::optional<RunningSummary> running; };`
    `HomeSummary make_home_summary(const TrainingState&, journal::RecordTime now)`.
  - `suggestion`: `enum class Reason { next_in_rotation, next_in_rotation_add_core, rested, not_done_yet, core_due };`
    `struct Suggestion { journal::RecordId routine_id; int32_t variant_index; Reason reason; std::vector<
    exercises::MuscleGroup> rested_groups; int32_t rested_days = 0; };`
    `std::optional<Suggestion> suggest_next(const TrainingState&, int64_t now_ms)` (design "Suggestion"):
    1. Rotation with visible routines → the routine after the last session's in the rotation (the first when none);
       variant = (that routine's last session's variant + 1) % variant count, 0 when never done, −1 without
       variants; reason `next_in_rotation`, or `next_in_rotation_add_core` when core is due and the pick's items
       train no `core` as primary.
    2. Else each visible routine (main + next variant): count its primary groups trained ≥ 48 h ago or never; most
       wins; ties → the routine done longest ago (never first). Reason `not_done_yet` when the routine has no counted
       session, `core_due` when it was picked for core (3), else `rested` with the two groups rested longest and the
       smaller of their whole days (a group never trained has no days and is not named; only one dated group → that
       one alone).
    3. Core is due when fewer than 2 sessions this week had a counted `core`-primary set; without a rotation, a tie in
       (2) goes to a routine with core.
    None when no routine is visible.
  - `reminder`: `enum class Notice { none, heads_up, reminder };` `struct ReminderView { Notice notice; int32_t
    days_since; int32_t days_left; };` `ReminderView get_reminder(std::optional<calendar::Date> last_training_day,
    calendar::Date today, const TrainingSettings&)`: `days = today − last`; reminder when `days ≥ remind_after_days`;
    heads-up when `days == remind_after_days − heads_up_days`, `remind_after_days − heads_up_days ≥ 1` and `days ≥ 1`;
    `days_left = remind_after_days − days`. No last day → none.

Ruling: the heat map's fulfilled weeks get a 2 px accent line under their column (REQUIREMENTS T6 asks for a mark; the
Home mockup draws none) — cost if wrong: one flag ignored by the widget.
Ruling: "this week" and every day sum use the sessions' `day` and the record time's date for today, so an unset clock shows the approximate day — cost
if wrong: wrong dots until the clock syncs; nothing is written wrong.

Ruling (preflight F8): `not_done_yet` is about the routine (no counted session), and never-trained groups are left
out of a `rested` reason — why: the old test expected `rested` for groups never trained, and those have no day count —
cost if wrong: one reason line on the card.

- [ ] **Step 1: Write the failing tests.** `training_days_test`: two sessions one day → one day; a session with only
  hidden sets → none; a hidden session with no later set → none (R22); `past_midnight` (started 23:30 Sunday, sets to 00:40 Monday → Sunday). `heat_map_test`: today
  Thursday 2026-12-24 → 16 weeks, last week's Friday–Sunday `future`, today `trained_this_week` when trained, a week
  with 2 days and target 2 fulfilled, months grouped by Monday (the week of Monday 30 Nov is November).
  `home_summary_test`: `this_week_count`, `days_since_last` 0/2/none, `running` set while within the gap and gone at
  the gap. `suggestion_test`: seeds + no history → Routine A, variant 0, `next_in_rotation`; after A1 → B1; after A1,
  B1 → A2; rotation emptied, A trained 5 days ago and B yesterday → A (`rested`,
  `rested_days` 5); core due → `next_in_rotation_add_core`
  when the pick has no core exercise; no visible routine → none. `reminder_test`: X 3, lead 1: days 2 → heads-up (left 1), 3 →
  reminder, 0 → none; X 1 → never a heads-up; no history → none.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat: training days, heat map, suggestion and reminder`.

### Task 6: The training store in the app; the sim's demo journal; safe start read-only

**Files:**
- Create: `components/shared/include/shared/service/read_only_kv_store.h`, `src/service/read_only_kv_store.cpp`;
  `components/history/include/history/service/load_training.h`, `src/service/load_training.cpp`;
  `components/demo/include/demo/demo_training.h`, `components/demo/src/service/demo_training.cpp`
- Modify: `components/app/include/app/app.h` (`AppPorts`), `components/app/src/ui/app_controller.{h,cpp}`,
  `components/app/CMakeLists.txt`, `main/app_main.cpp`, `main/CMakeLists.txt`, `sim/sim_app.{h,cpp}`,
  `sim/scenarios/sim_scenarios_app_states.cpp`, `components/demo/CMakeLists.txt`
- Test: `tests/host/shared/read_only_kv_store_test.cpp`, `tests/host/history/load_training_test.cpp`,
  `tests/host/demo/demo_training_test.cpp`

**Interfaces:**
- Consumes: Tasks 1–5.
- Produces:
  - `shared::ReadOnlyKvStore final : public KvStore` (wraps one; reads pass, every write and erase `unsupported`).
  - `shared::Result<void> history::load_training(journal::Journal&, TrainingStore&, const std::function<
    journal::WriterId()>& make_writer_id)`: `load_seeds`, `Journal::open` applying each record, `finish_load`. `make_writer_id` in
    `app_main` returns the bytes drawn before `new Device` (Task 2); after it `app_main` calls the writer's
    `refresh_status()`, before the app starts. It
    replaces Task 2's `open` in `app_main` (the journal is opened once; the boot log line stays, now after
    `load_training`).
  - `AppPorts` gains `history::TrainingStore& training;` and `std::function<journal::RecordTime()> record_time;`
    (main builds it from `clock.is_known()`, `wall_clock.get_unix_s() * 1000`, `get_uptime_ms()` and the floor, which
    it computes at its first call, after `clock.start()` has loaded the last date, and keeps for the run, Task 4). `AppController` keeps
    them for the HOME and session controllers (Tasks 9, 10).
  - Safe start (`make_start_plan` → `is_stores_read_only`): `app_main` wraps every NVS store in `ReadOnlyKvStore` and
    opens the `Journal` read-only. The 30 min retry stays as is.
  - `demo::fill_demo_history(journal::Journal&, history::TrainingStore&, int64_t now_ms)`: sessions on the Home
    mockup's 16-week pattern (`['0,3','1,4','0,3','3','1,5','0,3','1,4','0,2,4','2,5','','1,4','0,3','1,5','0,3',
    '1,4','0']`, Monday 0, the last entry this week), rotating A1, B1, A2, B2, each set at 18:00 with the routine's
    sets × reps; weights start at 6 kg (dumbbell), 40 kg (barbell), 0 (bodyweight) and rise 0.5 kg every second
    session of that exercise (the seeds' `weight_g` is 0, so the demo sets its own). `demo::start_demo_session(…, int32_t
    minutes_ago, int32_t set_count)`: a running Routine B · B1 session.
  - `sim::AppStart` gains `enum class History { none, demo } history = History::demo;`, `std::optional<int32_t>
    running_minutes_ago` (a running session with 4 sets), `bool is_journal_full`, `bool is_journal_unavailable`,
    `bool is_journal_failing` (`MemoryJournalFiles` capacity, `set_unreadable` before `open`, `set_failing`),
    `std::optional<int32_t> last_session_days_ago` (the newest demo session moved to that many days before today;
    without it the history ends Monday 21 Dec, 3 days ago, so `home` shows the reminder).
    `start_sim_app` builds `MemoryJournalFiles`, `Journal`, `InlineJournalWriter`, `TrainingStore` and fills them. In a
    safe start it wraps its stores in `ReadOnlyKvStore` as `app_main` does.
- GLOSSARY: "Training store" (the device's in-memory view of the journal: the newest version of every record, by
  kind; every change goes through the journal first).

Ruling (preflight F3): the sim can set how long ago the last demo session was — why: `home.reminder` needs 2 days
and the demo history ends 3 days back — cost if wrong: scenario-only code.
Ruling (preflight F6): the floor is computed at `record_time`'s first call — why: `ClockService` loads the last date in
`clock.start()`, which runs inside `start_app`, after `load_training` — cost if wrong: approximate times land on the
build floor although a later date was known.
Ruling (preflight F10): the sim wraps its stores in a safe start and the scenario checks a refused write — why: the
wrapping is in `app_main`, which the sim doesn't run, and an empty `restart` writes nothing either way — cost if wrong:
`app_main`'s own wrapping is still checked by review only.

- [ ] **Step 1: Write the failing tests:** `read_only_kv_store_test` (reads pass, writes `unsupported`, inner store
  unchanged); `load_training_test` (seeds + journal records → state; a read-only journal still loads);
  `demo_training_test` (16 weeks → 29 training days, the rotation order A1, B1, A2, B2, nothing hidden). Sim
  (`app_states`): in the safe start, `get_sim_radio()` saw no scan and no join, a write through the store handed to
  `AppPorts` returns `unsupported`, and after a tap on `safe_start_retry` the memory stores are unchanged.
- [ ] **Step 2: Run** host tests and `firmware/tools/sim.sh shot app_states` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, `sim.sh shots` (both modes) → pass; `device.sh build` → ok.
- [ ] **Step 5: Commit** `feat: the training store in the app; safe start keeps every store read-only`.

### Task 7: ui_kit parts for the new screens

**Files:**
- Create: `components/ui_kit/include/ui_kit/widget_specs.h` (pure: no LVGL, no `roles.h`),
  `components/ui_kit/src/ui/{layer,cut_frame,stepper,split_button,heat_map,progress_marks}.cpp`
- Modify: `components/ui_kit/include/ui_kit/widgets.h`, `ui_kit/include/ui_kit/roles.h` + `src/ui/roles.cpp`
  (`Size` entries), `components/ui_kit/src/ui/{nav_bar,button}.cpp`, `components/ui_kit/include/ui_kit/icons.h` +
  the icon fonts (`tools/make_fonts.sh`: `expand_less`, `expand_more`, `remove`), `sim/scenarios/sim_scenarios_ui_kit.cpp`,
  `components/copy/include/copy/copy_table.inc`, `docs/GLOSSARY.md`

**Interfaces:**
- Produces (`namespace ui_kit`, all from tokens, light and dark):
  - `Size` gains `control` 44 (−/+, ↑↓, the how-to and close glyph targets), `stepper_value` 64,
    `stepper_value_wide` 76, `session_list` 184, `session_bar` 48, `layer_header` 56, `split_chevron` 56,
    `log_button` 56, `figure_card` 38 (HOME's muscle icon), `figure_row` 24 (a session row's), `picture` 232 (the how-to
    picture). A `control` button is drawn 44 × 44 (DESIGN-LANGUAGE's 44 px grid) and takes touches over 48 × 48
    (`lv_obj_set_ext_click_area` 2); `widgets.h`'s kMinTouchPx sentence names this exception.
  - `make_nav_bar` gains a last parameter `Size bar_size = Size::bar` (the session screen's 48 px bar passes
    `Size::session_bar`; everything else unchanged).
  - `make_segmented` gains a last parameter `bool is_content_width = false`: the control is as wide as its segments'
    words (for the session bar's variant tags).
  - **The filled button's pressed look** (3a left pressed = normal fill): pressed `filled` = `kColorAccent` fill with
    `kColorBackground` words and icon; `plain` and `destructive` stay `accent_fill` when pressed.
  - `lv_obj_t* make_cut_frame(lv_obj_t* parent)`: a box with a 1 px `separator` outline whose top-right corner is cut
    at 45° over 16 px (outline drawn in `LV_EVENT_DRAW_POST`, the corner filled with `background`); children inside a
    padding of 12 / 16.
  - `struct Layer { lv_obj_t* root; lv_obj_t* body; };`
    `Layer open_layer(lv_obj_t* screen, std::string_view title, std::function<void()> on_close)`: DESIGN-LANGUAGE
    "Look or quick choice": a full-screen backdrop (`background` at 78 % opacity) that eats taps, a cut frame 12 px
    from every edge, a 56 px header (title `Role::button` at x 16 of the frame, × glyph in a 56 × 56 target at the
    right, line under it), `body` a scroll column under it. `void close_layer(Layer&)`.
  - `void open_confirm(lv_obj_t* screen, std::string_view text, std::string_view action, ButtonStyle action_style,
    std::function<void()> on_action, std::function<void()> on_cancel = {})`: a small cut frame centred, `text`
    (`Role::body`), `CANCEL` (copy `cancel`) and `action` buttons side by side; no ×.
  - `struct StepperSpec { std::string value; std::string unit; bool can_less = true; bool can_more = true;
    std::function<void()> on_less; std::function<void()> on_more; bool is_wide = false; Role value_role =
    Role::title; };` `lv_obj_t* make_stepper(lv_obj_t* parent, const StepperSpec&)` (−, value + unit, +; 44 px
    outlined buttons, value column `stepper_value` / `stepper_value_wide`, gap 8 (4 when wide); a long press repeats
    every 150 ms), `void update_stepper(lv_obj_t*, std::string_view value, bool can_less, bool can_more)`.
  - `lv_obj_t* make_split_button(lv_obj_t* parent, std::string_view text, std::function<void()> on_main,
    std::function<void()> on_menu)`: 56 px, `ButtonStyle::filled`, a 1 px accent divider at 50 % 10 px from top and bottom,
    the chevron part 56 wide (`expand_less` icon; `expand_more` while open). `void update_split_button(lv_obj_t*, std::string_view
    text, bool is_enabled, bool is_menu_open)`.
    `struct MenuItem { std::string text; std::string detail; const char* icon = nullptr; bool is_enabled = true;
    std::function<void()> on_tap; };` `void open_menu(lv_obj_t* anchor, std::span<const MenuItem>,
    std::function<void()> on_closed)`: a box as wide as the anchor, 8 px above it, 56 px rows, `separator` outline;
    a tap outside it or on the anchor closes it.
  - `widget_specs.h` (pure; views include it, Global Constraints): `enum class HeatCell : uint8_t { empty, past,
    current, future };` `struct HeatColumn { std::array<HeatCell, 7> cells; bool is_fulfilled; };` `struct HeatGroup {
    std::string label; std::vector<HeatColumn> columns; };` `struct HeatMapSpec { std::vector<HeatGroup> groups;
    std::array<std::string, 7> row_labels; };` `enum class MarkTone { done, next, open };` (Task 11 adds the dumbbell
    spec here.) In `widgets.h`: `lv_obj_t* make_heat_map(lv_obj_t* parent, const HeatMapSpec&)` (DESIGN-LANGUAGE "Heat map":
    10 px squares, 4 px gaps, 24 px between groups, row labels in a 24 px column, group labels above; `past` =
    text colour 50 % on dark / 78 % on light, `current` = `accent`, `empty` = text 12 % / 8 %, `future` none; a
    fulfilled column gets a 2 px `accent` line 4 px under its last square; one object drawn in `LV_EVENT_DRAW_MAIN`,
    labels as children).
  - `lv_obj_t* make_progress_marks(lv_obj_t* parent, std::span<const MarkTone>, bool is_large)` (small: 14 × 3, gap 3; large: 20 × 4, gap 4; done = text colour, next = `accent`,
    open = `off`), `update_progress_marks`. `lv_obj_t* make_progress_line(lv_obj_t* parent)` (3 px, `off` track,
    `accent` fill), `void set_progress_line(lv_obj_t*, int32_t permille)`.
- Copy: `COPY(cancel, "Cancel", "Cancel", "Cancel")`, `COPY(close, "Close", "Close", "Close")`.
- GLOSSARY: "Layer" (DESIGN-LANGUAGE's three kinds: look or quick choice with ×, edit page, confirm box), "Split
  button" (the main action and a chevron that opens a menu of rarer actions for the same thing).

Ruling: the layer's backdrop is real 78 % opacity (the Dumbbell mockup's scrim), blended by LVGL — DESIGN-LANGUAGE's
"no alpha" is about the palette's tokens — cost if wrong: an opaque `background` backdrop.
Ruling (3a carry-over, decided here because LOG SET is the first filled button pressed many times in a row): pressed
`filled` inverts to an `accent` fill with `background` words — why: with pressed = normal fill a tap shows nothing, and
the palette has no other stronger step — cost if wrong: one style in `button.cpp`.
Ruling: `control` buttons are 44 px drawn, 48 px to touch — why: the mockups' grid is 44, the touch rule is 48; the
extended click area gives both, and neighbours are ≥ 8 px apart so the areas don't overlap — cost if wrong: a 4 px
wider grid.

Ruling (preflight F15): `make_segmented` gets a content-width option — why: it is `LV_PCT(100)` wide, and the session
bar pins it at the right end — cost if wrong: cosmetics.
Ruling (preflight F16): the muscle figure and picture sizes are `ui_kit::Size` entries — why: Global Constraints, every
new size is one — cost if wrong: none.

- [ ] **Step 1: Failing sim checks** in `sim_scenarios_ui_kit.cpp`, new scenarios `ui_kit.layer` (a layer with 8
  rows over a list), `ui_kit.confirm`, `ui_kit.session_parts` (two steppers, a split button with its menu open,
  progress marks and line, a 16-week heat map): the layer frame's `x1 == 12`, `x2 == 467`, `y1 == 12`, `y2 == 467`;
  the × target is 56 × 56 at the frame's right edge; a tap at (4, 240) leaves the layer open; a tap on × closes it;
  stepper buttons are 44 × 44 and line up in a column across two steppers; the split button is 56 tall and its
  chevron 56 wide; the menu's `y2` is 8 above the split button's `y1`; a tap outside the menu closes it; heat map
  squares 10 × 10 with 4 px gaps and 24 px between groups; a fulfilled column's line is `kColorAccent`; a pressed split
  button's main part is `kColorAccent` (the finger held down).
- [ ] **Step 2: Run** `firmware/tools/sim.sh shot ui_kit.layer ui_kit.confirm ui_kit.session_parts` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, `sim.sh shots` and `SIM_LIGHT=1 … shots` → 0 failed; look at the three shots next
  to `Dumbbell.dc.html` (frame, header) and `SessionSet.dc.html` (steppers, split button, menu).
- [ ] **Step 5: Commit** `feat: layers, confirm box, steppers, split button and heat map`.

### Task 8: Muscle icons and exercise pictures

**Files:**
- Create: `tools/make_pictures.mjs` (`firmware/tools/`; Node, no packages), `components/ui_kit/include/ui_kit/
  vector_drawing.h` (pure: the data types only), `components/ui_kit/src/ui/vector_drawing.cpp`,
  `components/exercises/include/exercises/model/{muscle_map,exercise_picture}.h`,
  `components/exercises/src/model/{muscle_map,exercise_picture}.cpp`,
  `components/exercises/src/model/{muscle_map,exercise_pictures}.inc` (generated),
  `components/exercises/include/exercises/model/muscle_colours.h`, `src/model/muscle_colours.cpp`,
  `components/exercises/include/exercises/ui/muscle_icon.h`, `src/ui/{muscle_icon,exercise_picture_view}.cpp`
- Modify: `components/ui_kit/include/ui_kit/widgets.h` (`make_vector_drawing`), `sim/scenarios/` new
  `sim_scenarios_exercises.cpp` (registered in
  `sim/sim_scenarios.cpp`), `components/exercises/CMakeLists.txt` (`REQUIRES … ui_kit lvgl`), `docs/DEVELOPMENT.md` (the generator)
- Test: `tests/host/exercises/{muscle_map_test,exercise_picture_test,muscle_colours_test}.cpp`

**Interfaces:**
- Produces:
  - `vector_drawing.h`: `enum class Ink : uint8_t { none, background, text, ghost /* text 55 % */, line, accent,
    accent_fill, grid /* accent 10 % */, rgb };` `struct VectorPoint { int16_t x10; int16_t y10; };` (tenths of a
    unit) `struct VectorShape { uint16_t first_point; uint16_t point_count; uint16_t first_triangle; uint16_t
    triangle_count; bool is_closed; Ink fill; Ink stroke; uint32_t fill_rgb; uint32_t stroke_rgb; uint8_t width10;
    uint8_t dash_on10; uint8_t dash_off10; bool is_round_cap; };` `struct VectorDrawing { int16_t view_units;
    std::span<const VectorPoint> points; std::span<const std::array<uint16_t, 3>> triangles; std::span<const
    VectorShape> shapes; };` — shapes drawn in order: their triangles filled, then the outline stroked.
    In `widgets.h` (not in the pure header, which `exercises/model` includes):
    `lv_obj_t* make_vector_drawing(lv_obj_t* parent, const VectorDrawing&, int32_t size_px)` (`lv_draw_triangle`,
    `lv_draw_line` with width and dash, scaled `size_px / view_units`; inks from the palette, blends precomputed
    with `lv_color_mix`). The drawing's spans must outlive the object.
  - `tools/make_pictures.mjs`: reads `docs/mockups/project/MuscleIcon.dc.html` and `ExercisePicture.dc.html`,
    evaluates each `<script type="text/x-dc">` with a stub `class DCLogic { constructor(props) { this.props = props;
    } }`, runs `renderVals()` per exercise key (dark) and for the muscle map, maps each layer's colour to an `Ink` by
    the script's own dark `c` values, flattens SVG paths (`M L H V Q A a Z`; quadratics 8 segments, arcs every 15°),
    triangulates closed filled shapes by ear clipping, and writes the two `.inc` files; it fails on a colour it
    can't map or a path command it doesn't know. Output is committed; the tool runs only when a mockup changes.
  - `exercises/model/exercise_picture.h`: `std::optional<ui_kit::VectorDrawing> get_exercise_picture(std::string_view
    key)` (the 15 picture keys listed in Task 3), view 120.
  - `exercises/model/muscle_map.h`: `enum class BodyView { front, back, both, automatic };`
    `struct MuscleDrawing { std::vector<ui_kit::VectorPoint> points; std::vector<std::array<uint16_t, 3>> triangles;
    std::vector<ui_kit::VectorShape> shapes; ui_kit::VectorDrawing get() const; };`
    `MuscleDrawing make_muscle_drawing(std::span<const MuscleGroup> primary, std::span<const MuscleGroup> secondary,
    BodyView view, bool is_light)` (MuscleIcon's rules: primary = group colour solid; secondary = group colour mixed
    50 % with the background, solid outline; others outline in text 45 %; `automatic` = the view of the first
    primary; view 36 per figure, `both` side by side with a gap of size / 12).
  - `muscle_colours.h`: `uint32_t get_group_rgb(MuscleGroup, bool is_light)` (DESIGN-LANGUAGE table: step 1 hues for
    the front groups, step 2 = the hue mixed 30 % toward `#F2F5F7` dark / `#0A0A0A` light for the back groups).
  - `lv_obj_t* exercises::make_muscle_icon(lv_obj_t* parent, std::span<const MuscleGroup> primary, std::span<const
    MuscleGroup> secondary, BodyView, int32_t figure_px)` (owns its `MuscleDrawing`, freed with the object);
    `lv_obj_t* exercises::make_exercise_picture(lv_obj_t* parent, const Exercise&, int32_t size_px)`: the built-in
    picture, or the muscle icon (front and back) centred when it has none (E16).

Ruling: pictures and icons are vector data generated from the mockups' own drawing code and drawn by LVGL, not
bitmaps — why: one table serves dark and light and any size, ~10 KB instead of ~3 MB of images — cost if wrong:
pre-rendered A8 masks per picture, generated by the same tool.

Ruling (preflight F11): the expected back colour is `0xFB9760` — why: `#FF6F1F` mixed 30 % toward `#F2F5F7` by
DESIGN-LANGUAGE's rule and the mockup's `mix` — cost if wrong: none.

- [ ] **Step 1: Failing tests:** `muscle_colours_test` (chest dark `0xFF6F1F`, back dark = 30 % toward `#F2F5F7`
  = `0xFB9760` — compute in the test with the same rounding as the mockup's `mix`; light shoulders `0x0066E6`);
  `muscle_map_test` (front shows chest, core (the mockup's abs), biceps, quads, shoulders, forearms, traps strip, head, hips, calves;
  every triangle's indices in range; `automatic` with primary `back` is the back view); `exercise_picture_test`
  (all 15 keys present, `"unknown"` → nullopt, every point inside 0..1200, every shape's spans in range).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL.
- [ ] **Step 3: Implement**; run `node firmware/tools/make_pictures.mjs` (repo root); add scenarios `exercises.icons` (the
  MuscleIcons sheet's figures: each group alone, front and back, at 24 and 38 px) and `exercises.pictures` (all 15 at
  120 px, 3 × 5).
- [ ] **Step 4: Run** host tests, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; `firmware/tools/device.sh build` → ok; look at both shots next to
  `MuscleIcons.dc.html` and `ExercisePictures.dc.html` (markup values): same poses, dashed start, accent end pose,
  weight target, group colours.
- [ ] **Step 5: Commit** `feat: muscle icons and exercise pictures drawn from the mockups`.

### Task 9: HOME

**Files:**
- Create: `components/history/include/history/ui/home_view.h` (pure), `components/history/include/history/ui/
  home_screen.h`, `components/history/src/ui/home_screen.cpp`, `components/app/include/app/ui/home_view_copy.h`,
  `components/app/src/ui/home_view_copy.cpp`, `components/app/src/ui/home_controller.{h,cpp}`,
  `sim/scenarios/sim_scenarios_home.cpp`
- Modify: `components/app_shell/include/app_shell/frame.h`, `app_shell/src/ui/frame.cpp`,
  `components/ui_kit/include/ui_kit/widgets.h` + `src/ui/nav_bar.cpp` (`set_status_pill`),
  `components/app/src/ui/app_controller.{h,cpp}`, `components/copy/include/copy/copy_table.inc`,
  `tests/host/copy/copy_test.cpp`, `docs/GLOSSARY.md`, `sim/sim_scenarios.cpp` (registers the new scenarios),
  `components/history/CMakeLists.txt` (`REQUIRES … exercises ui_kit lvgl`), `components/app/CMakeLists.txt`
  (`REQUIRES … history suggestion reminder exercises journal`)
- Test: `tests/host/app/home_view_copy_test.cpp`

**Interfaces:**
- Consumes: `HomeSummary`, `Suggestion`, `ReminderView`, `JournalStatus`, `make_heat_map` (ui_kit),
  `make_muscle_icon`, `make_cut_frame`, `open_layer`.
- Produces:
  - `struct HomeNotice { std::string label; std::string text; };` `struct HomeCard { std::string label;
    std::string routine_name; std::string variant_tag; std::string detail; std::vector<exercises::MuscleGroup>
    primary; std::vector<exercises::MuscleGroup> secondary; std::string action; bool has_other; bool is_action_enabled
    = true; };` `struct HomeView { std::string week_value; std::string week_unit; std::string last_value; std::string
    last_unit; bool has_last; std::optional<HomeNotice> notice; ui_kit::HeatMapSpec heat_map; std::optional<HomeCard>
    card; std::function<void()> on_action; std::function<void()> on_other; };`
  - `HomeView make_home_view(const HomeSummary&, const std::optional<suggestion::Suggestion>&, const
    reminder::ReminderView&, const journal::JournalStatus&, const history::TrainingState&)` (`app::ui`, no LVGL):
    week `"1"` / `"/ 2"`; last `"2"` / `days ago` (`"1"` / `day ago`; 0 → `"TODAY"` with no unit (the `today` copy row upper-cased by the builder: `Role::readout` is not upper-cased
    and `font_readout` has no lower case); none →
    `has_last` false); notice by priority: journal unavailable > read-only (`storage_read_only`) > full (free below
    the set reserve) > ≥ 80 % used > reminder > heads-up; card: running → `in_progress`, detail `running_detail`, action `back_to_session`, no other;
    else `next`, the reason, action `open_variant` with the tag (no variant: `open`), `has_other` true; no
    suggestion → `no_routines`; journal unavailable or read-only → action disabled. Card groups: the routine's session items'
    primaries, secondaries minus primaries.
  - `void fill_home(lv_obj_t* content, const HomeView&)` (declared in `home_screen.h`; `home_screen.cpp`, Home.dc.html: padding 12/20/8; THIS
    WEEK and LAST SESSION readouts 32 apart, the notice beside them in `warn`; the heat map 8 under; the cut-frame card
    12 under, title `Role::title` with the variant tag in `accent_text`, muscle icon `both` 38 px at the right,
    buttons right-aligned: OTHER ROUTINE (plain) then the action (`filled`)). The routine name is the user's own text
    shown in `title` as the mockup has it (upper case; 3a's ruling: an accented capital may clip ≤ 3 px); a name too
    long for the card is cut (`kSlTextFlag`), never wrapped.
  - `void ui_kit::set_status_pill(lv_obj_t* status_line, std::string_view text, std::function<void()> on_tap)`: the
    status bar's child 2, made on the first call: `place_in_bar(…, BarPlace::middle)` (the first use of `place_in_bar`,
    a 3a carry-over), an 8 px `kColorAccent` square and the text in `Role::label` `Tone::accent`, a 44 px tall target
    (extended click area over the 32 px bar); empty text hides it. `widgets.h`'s "always these two children" sentence
    becomes "the clock and the status word are children 0 and 1; the pill, when made, child 2". The square and the
    placement live in ui_kit (`tools/check_roles.py` forbids them in `app_shell`).
  - `app_shell::FrameView` gains `std::string running_text;` and `std::function<void()> on_running;`: `make_frame`
    and `update_frame` call `set_status_pill` (in place; `get_frame_key` unchanged).
  - `HomeController` (app): builds the view from the store, `record_time()`, `suggest_next`, `get_reminder`;
    rebuilds on `TrainingStore::on_changed` and at the next of: the minute tick, the running session's end
    (`ends_at_ms`), local midnight. `on_action` opens the session screen (Task 10) for the card's routine and variant
    (or the running session); `on_other` opens a layer `other_routine` listing every visible routine (name, `item`;
    its next variant's tag `label`) — a tap opens that routine's session screen. Every frame (every tab) gets the pill
    while a session runs: `"<ROUTINE NAME> · <tag>"`, a tap opens the session screen.
- Copy (all three columns the same): `this_week` "This week", `last_session` "Last session", `unit_days_ago` "days
  ago", `unit_day_ago` "day ago", `today` "Today", `none_yet` "None yet", `heads_up` "Heads-up", `heads_up_tomorrow`
  "Train by tomorrow", `heads_up_days` "Train within {0} days", `reminder` "Reminder", `reminder_days` "{0} days
  without training", `storage` "Storage", `storage_used` "The training log is {0} % full", `storage_full`
  "The training log is full. New sets can't be saved", `storage_unreadable` "Can't read the training log. Nothing
  was erased", `storage_read_only` "This training log is from a newer version. Nothing is saved", `next` "Next", `in_progress` "In progress", `other_routine` "Other routine", `open_variant` "Open {0}",
  `open` "Open", `back_to_session` "Back to session", `running_detail` "{0} sets logged · {1} min ago",
  `running_detail_one` "1 set logged · {0} min ago", `reason_rotation` "Next in rotation", `reason_rotation_core`
  "Next in rotation, add core", `reason_rested` "{0} rested {1} days", `reason_rested_two` "{0} and {1} rested {2}
  days", `reason_new` "Not done yet", `reason_core` "Core due", `no_routines` "No routines yet", `day_mon` "M",
  `day_wed` "W", `day_fri` "F", `month_1` … `month_12` "Jan" … "Dec", `group_chest` "Chest", `group_back` "Back",
  `group_shoulders` "Shoulders", `group_biceps` "Biceps", `group_triceps` "Triceps", `group_forearms` "Forearms",
  `group_core` "Abs / core", `group_quads` "Quads", `group_hamstrings` "Hamstrings", `group_glutes` "Glutes",
  `group_calves` "Calves", `group_traps` "Traps". In `reason_rested_two` the second group is lower-cased.
- **3a carry-over:** delete the 12 copy rows referenced nowhere — `line`, `commute`, `departs_in`, `departs_now`,
  `appearance`, `birthday`, `ok`, `minutes_unit`, `commutes`, `lines`, `from`, `to` (grep each `CopyId::<id>` in
  `components/`, `sim/`, `tests/` first; keep any that is used). `never` stays: 3c's ROUTINES uses it.
- GLOSSARY: "Running session" (a session whose last set is less than the session gap ago), "Session pill" (the
  status bar's `● ROUTINE B · B1` that returns to the running session).

Ruling: the heads-up text says when to train ("Train by tomorrow"), not the weekly target (the mockup's "to keep 2 this
week" mixes the reminder with the target) — cost if wrong: one copy row.
Ruling: storage warnings take the heads-up's place (one warn slot, priority as above) — cost if wrong: a second line.

Ruling (preflight F2): the builder upper-cases `today` — why: the readout font has only `A`–`Z`, and
`check_glyphs.py` doesn't catch a copy row shown in it — cost if wrong: missing-glyph boxes on HOME.
Ruling (preflight F4): the history and app REQUIRES and a device build belong to this task — why: see Global
Constraints — cost if wrong: the breakage shows only at Task 12.
Ruling (preflight F12): the deleted copy rows are checked by the build and a grep, not by `copy_test` — why: a deleted
enum value can't be named in a test — cost if wrong: none.
Ruling (preflight F19): notice scenarios check the tab layout; if a long storage warning pushes the card under the tab
bar, shorten that copy row — why: about 16 px are spare — cost if wrong: a copy edit.

- [ ] **Step 1: Failing tests:** `home_view_copy_test` (week `"1"`/`"/ 2"`; last 0 → `TODAY`; notice priority with
  a full journal and a due reminder → the storage notice; running card texts `4 sets logged · 12 min ago`, action
  `Back to session`, no other; `Open B1`; no routines). Sim scenarios (`sim_scenarios_home.cpp`, each in both
  modes; every scenario with a notice also runs `check_tab_layout`): `home` (demo history: the readouts' labels' `x1 == 20`, the heat map has 16 columns and its first square's
  `x1` ≥ 44, the card's right edge `x2 == 459`, OPEN B1 and OTHER ROUTINE visible, nothing under the tab bar);
  `home.running` (`running_minutes_ago` 12: the pill shows `ROUTINE B · B1` centred in the status bar, the card says
  IN PROGRESS; `advance_sim_app` to 2 h after the last set → the pill is gone and the card says NEXT, no tap);
  `home.reminder` (`last_session_days_ago` 2: HEADS-UP in `warn`); `home.empty` (`History::none`: `None yet`, the
  heat map all empty, card Routine A · A1 `Next in rotation`); `home.no_clock` (`is_clock_set = false`, no link: HOME
  shows at once, this week counted from the approximate day); `home.journal_full`, `home.journal_unavailable` (the
  warn line, the action disabled for unavailable); `home.other_routine` (tap OTHER ROUTINE: a layer with Routine A,
  Routine B; × closes); tapping the pill on the STATS tab opens the session screen once Task 10 exists (add the check
  there).
- [ ] **Step 2: Run** host tests and `firmware/tools/sim.sh shot home home.running` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; `firmware/tools/device.sh build`
  → ok; grep for the 12 deleted copy ids → none; look at `home*.png` next to
  `Home.dc.html`, `HomeRunning.dc.html`, `LightHome.dc.html`.
- [ ] **Step 5: Commit** `feat: HOME with the heat map, the next routine and the running session`.

### Task 10: The session screen

**Files:**
- Create: `components/session/include/session/ui/{session_view,session_screen}.h` (the view header pure),
  `components/session/src/ui/{session_screen,session_view_copy}.cpp`, `components/app/src/ui/session_controller.{h,cpp}`,
  `sim/scenarios/sim_scenarios_session.cpp`
- Modify: `components/session/CMakeLists.txt` (`REQUIRES … exercises routines ui_kit copy lvgl`), `components/app/CMakeLists.txt`
  (`REQUIRES … session`), `sim/sim_scenarios.cpp` (registers the new scenarios), `components/app/src/ui/{app_controller,home_controller}.cpp`,
  `components/copy/include/copy/copy_table.inc`, `components/copy/include/copy/time_text.h` +
  `src/model/time_text.cpp` (`to_duration_text`; the 3a carry-over: remove the unused lunar and pause-date helpers
  `to_lunar_date_text`, `to_lunar_month_text`, `to_lunar_day_text`, `to_pause_date_text` and their tests),
  `tools/make_fonts.sh` (`+` in `font_readout`'s range), `components/ui_kit/include/ui_kit/icons.h` (`fitness_center`
  for WEIGHT's dumbbell glyph, `description` for the how-to button, `undo` for the menu's item), the regenerated fonts (`font_readout.c` and the three
  icon fonts), `docs/GLOSSARY.md`
- Test: `tests/host/session/session_view_copy_test.cpp`, `tests/host/copy/time_text_test.cpp`

**Interfaces:**
- Consumes: `TrainingStore` (`log_set`, `hide_set`, `set_session_variant`, `is_writing`), `get_session_items`,
  `get_prefill`, `count_sets_done`, `get_rest`, Task 7 widgets, `make_muscle_icon`.
- Produces:
  - `std::string copy::to_duration_text(int32_t seconds)`: `52 → "0:52"`, `90 → "1:30"`, `600 → "10:00"`.
  - `struct SessionRow { std::string name; std::string tag; std::vector<exercises::MuscleGroup> primary, secondary;
    std::vector<ui_kit::MarkTone> marks; bool is_selected; bool is_complete; };`
    `struct SessionForm { std::string title; std::string set_label; std::vector<ui_kit::MarkTone> marks; std::string
    weight; std::string reps; bool can_less_weight, can_less_reps; bool has_dumbbell; std::string log_label; bool
    is_log_enabled; std::string undo_label; std::string undo_detail; bool can_undo; std::optional<std::string> error;
    };` `struct SessionRest { bool is_shown; bool is_over; std::string time; int32_t permille; };`
    `struct SessionView { std::vector<SessionRow> rows; SessionForm form; SessionRest rest; std::vector<std::string>
    variant_tags; int32_t variant_index; std::function<void(int32_t)> on_row, on_variant; std::function<void()>
    on_home, on_less_weight, on_more_weight, on_less_reps, on_more_reps, on_log, on_menu, on_undo, on_add_minute,
    on_how_to, on_dumbbell; };`
  - `SessionView make_session_view(const SessionModelInput&)` (`session_view_copy.cpp`, no LVGL; the input: rows'
    exercises and their done counts, the selected item, form values, the rest view, the error, whether a write or the
    hold-off is on).
  - `lv_obj_t* open_session_screen(const SessionView&)` and `void update_session_screen(lv_obj_t* screen, const
    SessionView&)` (both in `session_screen.h`) (texts, marks, enabled states, the rest block, the error line in place; the structure — rows,
    variant tags — rebuilds only when it changes). Layout (SessionSet.dc.html): a 48 px bar + 1 px line
    (`make_nav_bar(…, {}, on_home, copy tab_home, Size::session_bar)`: ‹ HOME; the variant tags as `make_segmented` at
    content width pinned with `place_in_bar(…, BarPlace::end)`, only with variants); the list `Size::session_list` wide with a 1 px line at its right (rows: 2 px accent mark and
    `accent_fill` when selected, muscle icon 24 px, name `Role::body` — text colour when selected or complete, else
    dim —, the tag `Role::label` dim and small marks under it; row height `clamp(375 / n, 48, 56)` when `n × 48 ≤ 375`,
    else 56 and the list scrolls the selected row into view); the form (padding 16/20: title `Role::title`, at most
    two lines (the exercise name is the user's text: a longer one is cut with `…`, `kSlTextFlag`); the set label `Role::label` `accent_text`, large marks, the how-to button `Size::control` at the
    right; WEIGHT and REPS rows on one grid `1fr 44 64 44` gap 8 — WEIGHT's label is a button with a dumbbell glyph
    when `has_dumbbell`; the value `Role::title` with `kg` `Role::body` dim; the rest block (readout time, `+1 MIN`
    plain button 44 tall, the progress line 8 under), at least 8 above the split button; the error line (`Role::body`,
    `warn`) above the split button while set); the bottom 56 px media bar with its top line, empty until 3c.
  - `SessionController` (app): opened with a routine, a variant and an optional running session; selects the first
    item not complete; prefills from `get_prefill` and keeps the form's own weight/reps per item until logged; LOG →
    `log_set` (button inert while `is_writing()` and for `kLogHoldOffMs` = 1000 after an ok `on_done`, so a double
    tap logs one set; ok → the next set's prefill, the rest starts; `storage_full` →
    error `log_full`; other failures → `log_failed`; the form keeps its values); the menu → `open_menu` with one item
    (icon `undo`) `UNDO SET n` + `8 kg × 10` (disabled when the shown exercise has no set in this session) → `hide_set`; the
    variant switch → `set_session_variant` when a session runs, else only the view; −/+ weight step
    `kWeightStepG` = 250 (0 to 500 kg), reps step 1 (0 to 100), a long press repeats; ‹ HOME → the HOME tab (the
    session keeps running); the 1 s tick only while the rest block shows; `+1 MIN` adds 60 s and writes
    `app/rest_extra`.
- Copy (‹ HOME reuses `tab_home`): `set_of` "Set {0} of {1}", `weight` "Weight", `reps` "Reps", `unit_kg` "kg", `log_set`
  "Log set {0}", `undo_set` "Undo set {0}", `set_detail` "{0} kg × {1}", `add_minute` "+1 min", `log_failed` "Not
  saved. Try again", `log_full` "Not saved: the training log is full".
- GLOSSARY: "Session screen" (the exercise list with one shared form beside it, S9).

Ruling: the session screen's top bar is 48 px (the mockup), not the 56 px header — the one screen with this bar —
cost if wrong: 8 px of the form's budget.
Ruling: the form title wraps to at most two lines and the gap above the rest block shrinks to 8 to keep the split
button above the media bar (`DUMBBELL SHRUGS` needs two lines at 255 px) — cost if wrong: a cut title.
Ruling: extra sets are allowed: after 3 of 3 the button reads `LOG SET 4` and the marks grow to the sets done — cost if
wrong: the button disabled at the target.
Ruling: the menu undoes the shown exercise's last set in this session — cost if wrong: "the session's last set" is one
lookup.
Ruling: the media bar stays an empty 56 px slot until 3c's media task fills it (Home Assistant is plan 6) — cost if
wrong: none.
Ruling: after a set is saved the LOG button stays inert for 1 s (`kLogHoldOffMs`) besides the in-flight guard — why:
the in-flight guard lasts one frame in the sim and tens of ms on the board, but a finger's double tap is 150–300 ms
apart and would log set 2; nobody logs two real sets within a second — cost if wrong: a 1 s wait.
Ruling: the weight steps by 250 g — why: the mockups show 8.25 and 52.5 kg, and 250 g is the smallest chip load the
dumbbell layer makes — cost if wrong: more taps for a big change (the long press repeats); one constant.

Ruling (preflight F4): the session and app REQUIRES and a device build belong to this task — why: see Global
Constraints — cost if wrong: the breakage shows only at Task 12.
Ruling (preflight F14): the how-to glyph is `description` and the undo item has `undo` — why: the SessionSet mockup
draws a note sheet and an undo arrow, and the mockup wins — cost if wrong: two glyphs.

- [ ] **Step 1: Failing tests:** `time_text_test` (`to_duration_text` cases); `session_view_copy_test` (Routine B ·
  B1 with 3 deadlift sets and 1 shoulder press set: rows in Task 3's order, deadlifts complete, shoulder press
  selected with marks done/next/open, `SET 2 OF 3`, `LOG SET 2`, undo `UNDO SET 1` / `8 kg × 10`; after 3 of 3 →
  `LOG SET 4`). Sim scenarios: `session` (from HOME's OPEN B1: no status bar, the list is 184 wide, 7 rows fit, the
  form's grid lines the −/+ buttons up in one column, the split button's `y2 ≤ 423`); `session.rest` (log one set:
  the rest block shows `1:29`…, the split button reads `LOG SET 2`, the progress line grows after `advance_sim_app`
  30 000); `session.rest_over` (advance past the rest: `+0:08` in `accent_text`, no `+1 MIN`); `session.menu`
  (chevron → the menu with `UNDO SET 1`; tap it → the set count drops, the rest block hides); `session.double_tap`
  (with the finger: two taps on LOG within one frame → one set in the store, `SET 2 OF 3`; then two taps 200 ms apart
  (`advance_sim_app(200)` between) → one more set only, `SET 3 OF 3`; a tap 1 s after that logs); `session.full`
  (`is_journal_full`: tap LOG → the `log_full` line in `warn`, the weight still shows, no set); `session.long_name`
  (select Dumbbell shrugs on A2 during rest: the title is two lines, nothing overlaps, split button `y2 ≤ 423`);
  `home.running` gains: the pill on the STATS tab opens this screen; ‹ HOME → HOME with the pill.
- [ ] **Step 2: Run** host tests and `firmware/tools/sim.sh shot session session.rest` → FAIL.
- [ ] **Step 3: Implement**; add `+` to `font_readout` in `make_fonts.sh`, the three icons to `icons.h`, and run it
  (`font_readout.c` and the icon fonts change; no other font).
- [ ] **Step 4: Run** host tests, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; `firmware/tools/device.sh build` → ok; look at every `session*.png`
  next to `SessionSet.dc.html`, `RestTimer.dc.html`, `SessionMenu.dc.html`, `LightSessionSet.dc.html`,
  `LightRestTimer.dc.html`.
- [ ] **Step 5: Commit** `feat: the session screen: list, form, split log button, rest timer`.

### Task 11: The dumbbell layer and the how-to layer

**Files:**
- Create: `components/session/include/session/model/dumbbell_load.h`, `src/model/dumbbell_load.cpp`,
  `components/ui_kit/src/ui/dumbbell_drawing.cpp`, `components/session/src/ui/{dumbbell_layer,how_to_layer,
  dumbbell_view_copy}.cpp`, `components/session/include/session/ui/dumbbell_view.h` (pure)
- Modify: `components/ui_kit/include/ui_kit/{widgets,widget_specs}.h`, `components/session/include/session/ui/
  session_screen.h` (`open_dumbbell_layer`, `open_how_to_layer`), `components/app/src/ui/session_controller.cpp`,
  `components/copy/include/copy/copy_table.inc`, `sim/scenarios/sim_scenarios_session.cpp`,
  `sim/sim_app.{h,cpp}` (`AppStart` gains `std::vector<journal::Record> extra_records`, saved into the store after
  the demo history; newer versions of seed records), `components/session/CMakeLists.txt` (only if a new include needs it)
- Test: `tests/host/session/{dumbbell_load_test,dumbbell_view_copy_test}.cpp`

**Interfaces:**
- Consumes: `WeightChip`, `Handle`, `Exercise`, `open_layer`, `make_exercise_picture`.
- Produces:
  - `struct DumbbellLoad { int32_t loaded_g; std::vector<int32_t> side_chips_g; };` (heaviest first = nearest the
    grip) `struct ChipShortage { int32_t chip_g; int32_t needed; int32_t owned; };`
    `struct DumbbellPlan { int32_t entered_g; int32_t handle_g; DumbbellLoad ideal; std::vector<ChipShortage>
    shortages; std::optional<DumbbellLoad> other; bool is_other_lighter; };`
    `std::optional<DumbbellPlan> plan_dumbbell(int32_t entered_g, const Handle&, std::span<const WeightChip>, int32_t
    dumbbells)` (design "Dumbbell view", E9–E11a): per side `(load − handle) / 2`, built from chip types with the
    fewest chips (a tie: heavier chips), weights in 250 g steps; `ideal` = the makeable load nearest the entered
    weight with unlimited chips (a tie: the lighter); `shortages` = chip types where `2 × dumbbells × per side >
    owned`; without shortages `other` = the nearest owned load on the other side of the entered weight; with
    shortages `other` = the nearest load the owned chips make (a tie: lighter). Entered below the handle → the handle
    alone. nullopt when the handle's count < `dumbbells`.
  - In `widget_specs.h`: `ui_kit::DumbbellSpec { int32_t handle_g; std::vector<DumbbellChip> side; }` with `struct
    DumbbellChip { int32_t weight_g; std::string label; bool is_missing; };`; in `widgets.h`: `lv_obj_t* make_dumbbell_drawing(lv_obj_t* parent, const
    DumbbellSpec&)` (Dumbbell.dc.html's side view, 440 × 124 scaled 0.92: grip, collars, sleeves; chips as boxes,
    width 26/22/18 by weight ≥ 2.5 / ≥ 1.25 / less, height `32 + kg × 28`; filled `accent_fill` with an `accent`
    outline; missing chips dashed `warn`; mirrored right side; labels `Role::label` under each chip and the handle).
  - `struct DumbbellView { std::string entered; std::string loaded; bool is_exact; std::string each_side;
    ui_kit::DumbbellSpec drawing; std::string handle; std::string dumbbells; std::optional<std::string> shortage;
    std::string other_label; std::string other_detail; std::string use_label; bool is_use_primary; };`
    `DumbbellView make_dumbbell_view(const DumbbellPlan&, const Handle&, int32_t dumbbells)`;
    `void open_dumbbell_layer(lv_obj_t* screen, const DumbbellView&, std::function<void()> on_use)` (layer title
    `dumbbell_load`: ENTERED → LOADED readouts (loaded in `accent_text` when ok), EACH SIDE line, the drawing, HANDLE
    and DUMBBELLS, the shortage box (`warn` outline and text) when short, the other load and its USE button (plain;
    `filled` when short)). USE sets the form's weight to that load and closes the layer.
  - `void open_how_to_layer(lv_obj_t* screen, const Exercise&)`: layer title `how_to`; the picture 232 px in a 1 px
    `separator` box at the left, the note (`Role::item`, wraps) 16 to its right; no note → `no_note` dim.
  - No handle at all, or not enough handles → the layer shows `no_handle` instead of the drawing.
- Copy: `how_to` "How to", `no_note` "No note yet", `dumbbell_load` "Dumbbell load", `entered` "Entered", `loaded`
  "Loaded", `each_side` "Each side {0} kg: {1}", `handle` "Handle", `dumbbells` "Dumbbells", `lighter` "Lighter",
  `heavier` "Heavier", `nearest_you_can_load` "Nearest you can load", `use_weight` "Use {0} kg", `short_of_chips`
  "Short of {0} kg chips: need {1}, you own {2}", `handle_detail` "{0}, {1} kg", `other_detail` "{0} kg · {1} each
  side", `no_handle` "Add your handles and weight chips in Settings".

Ruling: the logged weight stays what the form shows; the layer's USE button is the one way to log the loaded weight
(open owner question 1, "log entered 8 kg or loaded 8.25 kg") — cost if wrong: USE becomes automatic.
Ruling: the how-to note uses `item` (20/26): the mockup's 18/26 is not on the device type scale and a new font costs
~20 KB — cost if wrong: one font.

Ruling (preflight F3): the two special states come from `AppStart.extra_records` — why: no task provided a short chip
set or an exercise without a picture — cost if wrong: scenario-only code.
Ruling (preflight F4): this task ends with a device build too — why: see Global Constraints — cost if wrong: the
breakage shows only at Task 12.
Ruling (preflight F13): the scenario steps down to 8 kg — why: the demo history's prefill is 9 kg — cost if wrong:
none.

- [ ] **Step 1: Failing tests:** `dumbbell_load_test` with the seeds (handle 1.25 kg × 2, chips 2.5 × 4, 0.5 × 8),
  2 dumbbells: entered 8 kg (side target 3.375) → ideal 8.25, side `{2500, 500, 500}`, no shortage, other 7.25
  lighter `{2500, 500}`; chips 0.5 × 6 → shortage `{500, 8, 6}`, other 7.25 (the nearest the owned chips make);
  entered 7.75 → a tie between 7.25 and 8.25 goes to 7.25; entered 1 kg → the handle alone, side empty; one handle
  owned → nullopt. `dumbbell_view_copy_test`: `Each side 3.5 kg: 2.5 + 0.5 + 0.5`, `Use 7.25 kg`, the shortage
  text. Sim:
  `session.dumbbell` (select Shoulder press, set the form's weight to 8 kg with − (the demo history puts Shoulder press at
  9 kg; step from the shown value), tap WEIGHT: the layer, the drawing is 6 chips mirrored, USE 7.25 KG → the
  form shows 7.25); `session.dumbbell_short` (`extra_records`: the 0.5 kg chip with `count` 6: the warn box, NEAREST YOU CAN LOAD
  `filled`); `session.howto` (tap the how-to button: the 232 px picture at the frame's left, the note beside it, ×
  closes); `session.howto_no_picture` (`extra_records`: Shoulder press with `picture` null: the muscle icon in its place).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; `firmware/tools/device.sh build` → ok; look at the shots next to
  `Dumbbell.dc.html`, `LightDumbbell.dc.html`, `SessionHowTo.dc.html`.
- [ ] **Step 5: Commit** `feat: the dumbbell layer and the how-to layer`.

### Task 12: On the board, and the docs

**Files:**
- Create: `docs/features/journal.md`, `docs/features/session.md`, `docs/features/home.md`
- Modify: `ARCHITECTURE.md` (the slices built), `docs/DEVELOPMENT.md` (new scenarios, the demo journal),
  `docs/RESUME.md`, each touched slice's `README.md`

- [ ] **Step 1: Run** `firmware/tools/test-host.sh`, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed;
  `firmware/tools/device.sh build` → ok, report the app partition's free %.
- [ ] **Step 2:** Commit first (clean tree). Then on the board (direct, owner allowed), only `/dev/cu.usbserial-16`
  (gone → stop and report): `ESPPORT=/dev/cu.usbserial-16 firmware/tools/device.sh journal-init` (expect: erased,
  the region held the old art; if it refuses, a journal is already there: go on), `… device.sh flash`, `… device.sh
  monitor 60` → the boot heading, `journal: ok, 0 records, … ms`, joins the network, `app: home`, no crash, no
  network name. No serial taps and no logged set: every set on the board is the owner's.
- [ ] **Step 3:** Docs: the three feature docs (what each does, its files, its rules, its sim scenarios);
  ARCHITECTURE's component table; RESUME ("owner look: HOME and the session screen on the board vs the mockups; log a
  real set and reboot: it is still there; the rest timer; the dumbbell layer's loads vs your real chips").
- [ ] **Step 4: Commit** `docs: firmware domain and the session on the board`.
