# Architecture

Where things live in this repo. `CLAUDE.md` points here; when a doc, folder or component is added, list it here.
The general rules the firmware follows (feature slices, layers, purity, one main loop) are in
[docs/foundations/architecture.md](docs/foundations/architecture.md).

## Top level

| Folder | What |
| --- | --- |
| `firmware/` | The ESP-IDF project for the device (`firmware/README.md`) |
| `server/` | The sync server and its web app, one Docker container (`server/README.md`) |
| `protocol/` | The sync API contract and JSON fixtures shared by both sides (`protocol/README.md`) |
| `docs/` | Everything below |

## Docs

| Doc | What it holds |
| --- | --- |
| `docs/REQUIREMENTS.md` | What the product must do, numbered, with the owner's source for each row; open questions Q1–Q10 |
| `docs/GLOSSARY.md` | Every term; new terms go here first |
| `docs/DESIGN-LANGUAGE.md` | The Psycho-Pass-inspired look: colours for dark and light mode, shapes, type, motion, home sketch |
| `docs/superpowers/specs/2026-12-24-workout-app-design.md` | The design: sync, server, firmware slices, light follow, suggestion, reminder |
| `docs/superpowers/specs/2026-12-25-home-assistant-design.md` | Plan 6's design: Home Assistant on the device and (for the web app) on the server, the screen rules, real-time sync, server time |
| `docs/superpowers/plans/` | Task plans that build the specs: `2026-12-24-firmware-base.md` (plan 1 of 6, with its copy map) |
| `docs/features/` | One doc per feature once built |
| `docs/OWNER-ROUTINE.md` | The owner's own training notes: muscle group pairs, Routine A/B with variants, the weekly schedule |
| `docs/OWNER-NOTES.md` | What the owner said that every agent should know |
| `docs/HANDOFF.md` | What was taken from esp32-music-display and esp32-commute-simple |
| `docs/HARDWARE.md` | Board facts (copied from esp32-commute-simple) |
| `docs/references/` | Datasheets: ESP32-S3, ST7701S, the board's specification, pins and dimensions |
| `docs/foundations/` | The general rules for any ESP32-S3 touchscreen project (copied) |

## Server modules

`server/src/` (crate `workoutd`; `main.rs`: the command line (`--restore`, `--list-backups`, `--remove-copy`,
`--downgrade-to`, else serve), the server lock, config, open, the slices, seed, daily backup and change log prune,
serve until SIGTERM or Ctrl-C). Split into feature slices (GLOSSARY "Server slice"; design:
`docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md`): each slice owns its tables and is their only
writer, through its entry points; the HTTP handlers only parse, call one entry point and map its answer.

| Module | What |
| --- | --- |
| `clock`, `day`, `ids`, `protocol` | Kernel: the time source, calendar days, random ids and hashes, the wire types and limits. No SQL, no feature rule, names no slice |
| `config` | The environment variables and the paths under the data dir (adapter side: it names Home Assistant's login types) |
| `api/` | The HTTP adapter: the router, `extract` (rejections in the API's error shape), `auth` (the session cookie, the bearer header, the `WebSession`, `DeviceAuth` and `AnyAuth` extractors), `error` (`ApiError`, with a `field` for the content rules), one file per route group (`accounts`, `pairing`, `sync`, `records`, `pictures`, `stream`, `stats`, `sounds`, `ha`, `mcp_tokens`, `health`, `web`); mounts `/mcp` |
| `mcp/` | The MCP adapter (`docs/features/mcp.md`): `/mcp` with its own state (`McpState`: `mcp_access`, `training`, `stats` only), the checks in order (Origin, bearer, JSON, size, parse, era), `rpc` (hand-rolled JSON-RPC 2.0, the header sentinel), `era` (modern 2026-07-28 per-request `_meta` and headers; legacy `initialize` 2025-11-25 and 2025-06-18), `tools` (the twelve tools, their schemas, refusals as `isError` results) |
| `slices/mod.rs` | `Slices`: builds every slice once and holds their handles (`AppState.slices`) |
| `rules/` | Pure domain rules several slices share (kernel code: names no slice). `counted`: GLOSSARY "Counted" (`is_readable_exercise`, `set_fields`, `session_day`, `is_session_shown`, the muscle groups and equipment), used by `stats`, `training` and `live_session` |

Slices (`server/src/slices/<slice>/`: `mod.rs` the public face, `model.rs` pure rules, `store.rs` the only file with
SQL, `seams.rs` helpers for the integration tests only):

| Slice | Owns | Entry points (writes **bold**) |
| --- | --- | --- |
| `db` | `meta`, `change_log_state`, the schema and migrations (version 4: the change log's state; each with a down file), the database file, the daily backups (`backup`: a copy only when something changed, the first copy of a day kept, 7 kept, oldest first; the private directories), **the change log** (`change_log`: `<data>/changes/<log id>/<day>.jsonl` and its `GENERATION`, written before each commit, pruned with the backups), **the server lock** (`lock`: `<data>/workoutd.lock`), the restore's files (`files`) | `Store::open`, `open_for_server` (a `workout-pre-v<N>-<day>.db` copy before a migration; the change log's start check), `open_for_restore`, `downgrade` (`--downgrade-to`, takes the lock, several versions in one transaction), `ServerLock::take`, `open_in_memory`, `db_id`, `server_writer`, `log_id`, `backup_once`, `backup_if_changed`, `prune`, `change_log::{prune, LogReader, place_of_copy}`; for slices only: `lock`, `Reader`, the sealed `Credential`, `Locked::{write, commit_replayed, bookkeeping}` (the only writable paths: `query_only` elsewhere), `Change`, `files::{resolve_copy, check_copy, live_place, safety_copy, build_beside, swap_in, discard, remove_copy}` |
| `restore` | nothing (writes only through the owners' `replay`) | `run` (`--restore`: the safety copy, the build beside the live database, the replay, the swap), `list_backups` (`--list-backups`), `remove_copy` (`--remove-copy`), `lock`; `model::plan` (what each mode replays) |
| `records` | `records`, the changes channel | **`push`**, **`write_web`**, **`edit`**, **`apply_seed`**; `changes`, `get`, `all_of_kinds`, `max_change_no`, `count`, `subscribe_changes`. The conflict rule (`wins`, `Version`), the shape checks, the content rules (`model::check_content`: no control characters, the editors' limits; web and MCP writes only, never a board push), the seed |
| `training` | nothing (writes through `records.edit`) | Views for the MCP tools: `exercises`, `routines`, `sessions`, `session`, `settings`; commands: **`log_set`**, **`correct_set`**, **`set_hidden`**, **`save_exercise`**, **`save_routine`**, **`save_rotation`**; the retry-safe created ids (`model::created_id`, `RETRY_WINDOW_MS`), the running session, `DAY_SLACK` (Q5) |
| `mcp_access` | `mcp_tokens` | **`create`** (a web session, under the lock; ≤ 20 live, no name twice), `list`, **`revoke`**, `authenticate` → `McpAuth` (the exact token: its id and hash; its account's password stamp, so a password change or a removed account ends it) |
| `stats` | nothing | `training_days`, `muscle_groups`, `exercise_list`, `exercise_series` (four kinds through one `records.all_of_kinds`, computed after the lock) |
| `live_session` | nothing (memory: an incremental index over `records.changes`) | `subscribe` (the decided live session state, rules L1–L7, GLOSSARY "Live session state"; published on every change number, at a session's end, never before the first load), `refresh`, `start`; a projection: reads only `records`' entry points, writes nothing |
| `accounts` | `accounts`, `web_sessions`, the login limiter, the setup token | `needs_setup`, **`setup`**, **`login`**, **`logout`**, `authenticate` → `WebSession`, `list`, **`create`**, **`change_password`**, **`remove`**; argon2 off the lock |
| `devices` | `devices`, the pairing code (memory) | **`issue_code`**, **`pair`**, `authenticate` → `DeviceAuth`, `name`, `list`, **`revoke`** |
| `pictures` | `pictures` | **`upload`**, `read` |
| `home_assistant` | `ha_options`, `<data>/home-assistant.json` | The web Home Assistant login (status, **login**, **code**, **logout**, retry), the connection task (`client`, `ws`, `rest`, `entities`), the picker lists (`options`), the allowlisted actions (`actions`), the changes channel's Home Assistant frames (`live`); **`put_device_options`**, `device_options` |
| `sounds` | nothing | `prepare`, `sound`: the rest alarm WAVs |
| `streams` | nothing (memory) | `open` (only for a live credential), `close_session`, `close_device`, `open_streams` |

Who may use whom (arrows point down; checked by `server/tests/slice_boundaries.rs`):

```
adapters:  api ──► every slice              mcp ──► mcp_access, training, stats
slices:    restore ──► db, records, pictures, accounts, devices, mcp_access, home_assistant, streams
slices:    stats ──► records, db            home_assistant ──► records, accounts, sounds, db
           live_session ──► records, db
           training ──► records, stats, db  mcp_access ──► accounts, db
           devices ──► accounts, streams, db accounts ──► streams, db
           records ──► db   pictures ──► db   streams ──► db   sounds ──► (none)   db ──► (none)
kernel:    names no slice and no adapter
```

A write checks its shape before the lock; then, under one lock (and one transaction), the credential again
(`Credential::is_live`: the web session or device still there, a session not expired), what is stored, the conflict
rule, the save, and (records) the changes channel. Every committed change goes through `Locked::write` (the change log line, then the commit); a restore
replays it through each owner's `replay` (which commits through `Locked::commit_replayed`, refused outside a restore's
build) (`records`, `accounts`, `devices`, `mcp_access`, `pictures`,
`home_assistant`; called only from `restore`, boundary rule 12), with `accounts::end_all_logins` and
`mcp_access::revoke_all`. Board `POST /sync` and `PUT /ha-options` keep no re-check. An MCP
write is a few records in one `records.edit` under the token's `McpAuth`, written under the server's writer id.

Lock order (also at the top of `slices/db/mod.rs`): Home Assistant's `pending` login slot → the store → one of {the
stream hub, the pairing code, Home Assistant's session-file lock}. No lock across an `.await`; a poisoned lock is
recovered; one thread taking the store twice panics ("store lock taken twice on one thread") instead of deadlocking.

A new table needs an owner in `server/tests/boundaries/mod.rs` (`OWNERS`, read by `slice_boundaries.rs`), and its
bookkeeping columns in the backup's `BOOKKEEPING_COLUMNS`.

`protocol/`: `README.md` (the contract), `seed.json` (the seed data for both sides), `fixtures/` (example requests,
replies and records, `conflicts.json`), read by the server's tests and the firmware's host tests.

## Web app

`server/web/src/` (`docs/features/web-app.md`; the design system's own index: `server/web/docs/README.md`).

| Folder | What |
| --- | --- |
| `ds/` | The design system, prefix `Sb`: `foundation/`, `tokens/`, `locales/`, `components/SbX/`, the development `showcase/`; `index.ts` is the only entry the app imports |
| `api/` | The typed HTTP client |
| `model/` | Records, the replica and its cache, the web outbox, the server clock and the rules (session with the live state decision `liveStateOf`, suggestion, dumbbell plan, summary, days, kg); the shown live state (`shownLive.ts`, `useShownLiveState` in `ReplicaProvider.tsx`) |
| `app/` | Copy, router, login, the frame, pages (the session page: `pages/session/`, `docs/features/web-session.md`; Settings' MCP TOKENS card: `pages/settings/McpTokensSection.tsx`, `McpTokenLayer.tsx`), app graphics and picture conversion |
| `pwa/` | The service worker and its registration |

Beside it in `server/web/`: `scripts/` (token generator, layer, style and build checks), `test/` (setup, fakes and the
server harness), `e2e/` (the end-to-end walk in Playwright), `public/` (manifest and icon), `placeholder/` (the page
served without a build).

## Firmware components

Each `firmware/components/<slice>/README.md` says what the slice is; the table with sources is in the design spec,
"Firmware slices".

Built so far (firmware base, look, domain, screens and sync; features: `docs/features/`):

| Component | What |
| --- | --- |
| `shared` | `Result<T>`, main loop, NVS store, HTTP client, WebSocket client, the outgoing allowlist, backoff |
| `ui_kit` | Widgets, fonts, colours, the dark/light themes, the boot heading, the CJK fallback for the media metadata (`cjk_font.h`; its glyph table in the `fonts` partition) |
| `copy` | The copy table (`COPY(id, sv, zh_hk, en)`, `copy::get_copy`) |
| `calendar` | `Date` and day helpers (`calendar/date.h`) that `local_time` needs |
| `local_time` | SNTP, time zone |
| `logbook` | The event log (diagnostics) |
| `network` | Wi-Fi, saved networks |
| `journal` | The logged sets on LittleFS: records, month files, the writer task (device only) |
| `exercises` | Exercises, muscle groups and pairs, the `exercise` record, kg text, muscle icons and exercise pictures, the exercise editor |
| `routines` | Routines, variants, rotation and their records, the routine draft, the ROUTINES tab and the routine editor |
| `session` | Sessions, logged sets, rest changes, handles and weight plates and their records, the live state decision (`model/live_state.h`, L1–L7), the rest timer, dumbbell loads, the session screen and its layers |
| `media` | The media port (the player; on the device `home_assistant::HaMediaSource`), the MUSIC tab with its TRIGGERS row and the session's media bar with its WORKOUT MUSIC button (`docs/features/music.md`) |
| `history` | Training settings (the `settings` record), training days, the heat map, the home summary, the HOME screen, the stats model and the STATS tab |
| `settings` | The SETTINGS tab, About, weight plates, handles, the Wi-Fi page and the theme |
| `suggestion` | The next routine and its reason |
| `reminder` | Reminder and heads-up; the reminder takeover's rule, dismissal and look (`model/takeover.h`, `ui/takeover_screen.h`; the app's `ReminderTakeover` runs it); the sending of the stats sensors (`HaStatsSender`; the bodies are `history/model/ha_stats.h`). No Home Assistant notification for the reminder since 2026-12-28 |
| `display` | The screen's rules (`ScreenService`): brightness, screen timeout, auto-dim, sleep schedule, presence and relative brightness from Home Assistant, kept on, alert wakes, fades; the SCREEN pages (Brightness, Light follow, Auto-dim, Sleep, Presence sensor). Ports: `HaConnection`, `KvStore` (NVS `display`), `Clock`, `Scheduler`; the app's `ScreenSettingsController` runs the pages (`docs/features/display.md`) |
| `board` | Panel, touch, backlight (11-bit LEDC through the backlight curve), crash count in RTC memory, serial reader (device only) |
| `app_shell` | The status bar, content area and five-tab bar (home, routines, stats, music, settings) |
| `setup` | First-run Wi-Fi setup screens |
| `app` | Start plan (crash count, safe start), the boot sequence (the boot screen, the Wi-Fi join on it, the training coefficient), page stack, serial commands, record times, the setup, session and tab controllers (HOME, ROUTINES and its editors, STATS, MUSIC, SETTINGS and its pages), the media slot's hold, Home Assistant's start (`app/service/ha_start.h`), the Home Assistant settings and trigger records behind the pages (`app/service/ha_settings_controller.h`), the stats sensors (`app/service/ha_stats_watch.h`), the reminder takeover (`app/service/reminder_takeover.h`), the shown live state (`app/service/shown_live_state.h`, GLOSSARY "Shown live state") and the session screen's follow rule (`app/model/session_follow.h`), the trigger buttons' and rest alarm pages' controllers; the ports that forward Home Assistant's status and the media player (`AppPorts::on_ha_status`, `set_media_player`) and hand in `triggers`, `ha_notifier` and `rest_alarm`; `app::start_app` |
| `sync` | The server address, the wire codec (the `live` message too), the sync rules, the sync state and its words, pairing and the sync cycle, the Server, pairing and address pages (`docs/features/sync.md`) |
| `home_assistant` | Home Assistant on the device: the login flow and its session, token refresh, the WebSocket, entity watches, actions and REST fetches (`HaService`), the outgoing allowlist's use, mDNS FIND, the Home Assistant page and the entity picker, the media player as the media source (`HaMediaSource`), the `ha_settings` record's codec, the rest alarm on Home Assistant (`RestAlarmSender`, its page); device adapters `ha_http` and mDNS (`docs/features/home_assistant.md`) |
| `trigger` | The `trigger` record and the list of trigger buttons it gives; the service call, the auto workout music; the trigger buttons page and a button's page, and the words of a trigger tap (`ui/`) (`docs/features/triggers.md`) |
| `demo` | Fakes for the simulator and tests: radio, time, stores, journal files, the demo history, the media player, the sync server (`DemoSyncServer`), Home Assistant (`DemoHomeAssistant`) |

Any other folder under `firmware/components/` is a placeholder for a later plan.
