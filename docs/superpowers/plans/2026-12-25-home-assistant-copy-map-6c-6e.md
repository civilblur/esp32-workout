# Copy map for plans 6c and 6e, from esp32-music-display

Written 2026-12-26 by reading both repos; nothing built or run. Plan: `2026-12-25-home-assistant.md`.

- Source: `/Users/caw/git/esp32-music-display` (read only) at `63816ace`
  (`63816aceb119fa8b77a4d461d22ba35d0f6367d8`). Its `home_assistant`, `media_source` and `trigger` code and their tests
  are unchanged since `a4cb6b61`, the hash 6a's headers name.
- Every copied file starts `// Copied from esp32-music-display <path> at 63816ace; changed: <what>`.
- Paths: `NERV:` is relative to the source repo; others to this repo. `fw/` = `firmware/components/`.
- State read: `main` at `9a91c40`; branches `plan-6b` (`cbe13ee`) and `plan-5b`, both unmerged and still moving.
  Start 6c after 6b merges and re-check the rows that name it.

## 1. Task by task

### 6c

| Task | Copy from NERV | Change to fit | Write new |
| --- | --- | --- | --- |
| 6c-1 records | nothing | | `RecordKind`s, `HaSettings` and `TriggerButton` codecs, seed record, fixtures, `TrainingState`. NERV keeps these choices in NVS (`trigger_settings.h`, `player` keys); none of those keys carry over |
| 6c-2 `HaMediaSource` | `NERV:components/home_assistant/{include/home_assistant/service/ha_media_source.h,src/service/ha_media_source.cpp}`; `get_position_s`, `get_progress_permille`, `get_play_times` from `NERV:components/player/src/model/now_playing.cpp`; source cases from `NERV:tests/host/home_assistant/ha_media_source_test.cpp` (from "watches the stored media player"); position cases from `NERV:tests/host/player/now_playing_test.cpp` | Implement `media::MediaSource`. Drop `start/stop` scope, volume-only source, both volume entities, covers, player check, `player` NVS settings (`set_player` replaces them), `PlayerService` callbacks. Keep play-before-next. Position ticks on `shared::Scheduler` from `Clock::get_unix_s()`. Use the already copied `media_player_mapping` | Real-change-only `on_changed`, `on_position`, `set_status` (see 3) |
| 6c-3 `TriggerService` | `NERV:components/trigger/{include/trigger/model/trigger_call.h,src/model/trigger_call.cpp,CMakeLists.txt}`; `NERV:tests/host/trigger/trigger_call_test.cpp`; from `trigger_service_test.cpp` only the setup | `trigger_call` as is, including `is_trigger_state_shown` (the picker needs it). `service/trigger_service.*` is a rewrite that keeps only `send_trigger`'s shape: many records instead of one NVS entity, no icon, no `last_triggered` watch. `CMakeLists`: drop `trigger_icon.cpp`, add `journal`, `history` | `run`, `run_auto_workout_music`, `find_workout_music`, the `auto_session` key |
| 6c-4 mockups | rules only: `NERV:docs/features/trigger.md` ("Setting it up", "Running it") | Our look; no icon picker | All three pages |
| 6c-5 settings, MUSIC, session | No screens (NERV's are in `main/app_start.cpp` with its menu kit). Wiring reference: its `ha_.on_status_changed` and `trigger_.on_trigger_done` blocks | Pickers: the already copied `entity_picker*`, `entity_filter` (ALL / ACTIVE / AVAILABLE), `kMediaPlayerDomains`, `kActionDomains`, `entity_label` (trigger label) | `ha_settings_controller`, `trigger` pages and views, copy rows, sim scenarios |
| 6c-6 notify, stats | **no counterpart** (NERV calls no `notify.*` and posts no states) | Use the already added `parse_notify_options`, `kNotifyDomain`, `HaConnection::post_resource`, `send_service_call` | `HaNotifier`, `ha_stats`, the notify request (see 3) |
| 6c-7 checkpoint | `NERV:docs/features/trigger.md`, `home_assistant.md` ("Actions", "The media player as a source") as doc starting points | | |

### 6e (Rust; NERV C++ is the reference for logic only)

| Task | NERV reference | Logic that carries over | New, no counterpart |
| --- | --- | --- | --- |
| 6e-1 URL, session | `model/ha_url.*`, `model/ha_session.*`, their tests; this repo's `ha_url.cpp` | URL rules (bare host → `http://` + `:8123`, http/https only, trailing `/` off); session fields and expiry margin | `Secret`, the 0600 file, backup exclusion |
| 6e-2 login | `model/login_flow.*` + test; `HaService` login paths; `NERV:components/demo/src/adapter/demo_home_assistant.cpp` (login and token replies, for `fake_ha.rs`) | Request bodies, step parsing, two-factor, error kinds, code → token form body, login then tokens written and read back, reply of an older login dropped, revoke | The `/api/v1/ha` endpoints, one login at a time, 5 min expiry |
| 6e-3 connection | `service/ha_service.cpp`, `model/ws_protocol.*`, `model/entity_table.*`; `ha_service_connection_test.cpp` (and ours) as the test list; the demo fake's WebSocket (`auth_required`, `auth_ok`, `subscribe_entities`) | Auth handshake; refresh 60 s early and on 401; logout only on `invalid_grant` / `access_denied` at 400/401/403; backoff 1,2,4,8,16,30 s; `auth_invalid` → one refresh then backoff; a rejected token never reused; re-subscribe all after reconnect; `subscribe_entities`' compressed add/change/remove events (port `apply_entities_event` exactly); report only real changes; pending calls fail on drop; message size cap | tokio task, `HaHandle`, store-change re-watch, broadcast |
| 6e-4 options, actions | `trigger_call.cpp`; `media_player_mapping.cpp`; `model/entity_options.*` (ours has `parse_notify_options`, not in NERV), `entity_domains.*` | Domain → service table; `media_player` service names, `volume_level` = pct/100; title, artist fallback to album artist, `media_position_updated_at` parsing; domain lists; sort by name | The allowlist type, presence class filter (also ours: `presence.cpp`), 60 s cache, channel messages |
| 6e-5 mockups | `features/home_assistant.md` → "Copy" for wording | | All |
| 6e-6 web settings | none (NERV has no web app) | Copy words; a custom trigger label rule (`make_custom_label`) | All |
| 6e-7 media bar | `now_playing.cpp` position extrapolation | Position moves on from `position_updated_at` only while playing; play-before-next if wanted on the web | All TypeScript |
| 6e-8 checkpoint | none | | |

Not carried to Rust: PSRAM and heap-block checks, task stacks, mDNS, pattern lock, the outgoing gate class (keep its
rule: the token goes only to the session's URL), covers, templates, time zone.

## 2. Already copied: do not copy again

| By | What |
| --- | --- |
| 6a, `fw/home_assistant/` | All `model/` except `option_list`; including `media_player_mapping` (make_now_playing, playback, volume-set, play and update calls), `entity_picker`/`filter`/`options`/`label`/`domains`; ports `ha_connection`, `ha_discovery`, `http_client`; `HaService`; HTTP and mDNS adapters |
| 6a, `fw/shared/` | `ws_client` port, `esp_ws_client`, `websocket_task_memory`, `frame_assembler`, outgoing allowlist and gate, `heap_room`, `psram_memory` |
| 6a, tests | The model tests, both `ha_service` tests, `fake_ha_connection`, `fake_ws_client`, `fake_ha_http_client`, `fake_ha_discovery`; the mapping cases of `ha_media_source_test.cpp` (now `media_player_mapping_test.cpp`) |
| 6b on `main` | `screen_schedule` backlight half → `fw/display/` |
| 6b on `plan-6b` (unmerged) | `relative_brightness`, presence filter, light follow and presence in `ScreenService`, their tests |

## 3. Where the plan differs from NERV (or from what is now built)

| Difference | Recommendation | Reason |
| --- | --- | --- |
| Plan's `MediaSource` (ours, small) vs NERV `media_source::MediaSource` (source switch, abilities, volume control, covers) | Adapt the copied code | Our screens are built on the small port and there is one source |
| `MediaState` has no `can_previous`; NERV hides previous when unsupported | Change the plan: add `can_previous` (`can_previous_track` is copied) | Otherwise the button does nothing without saying so |
| NERV sends play first for next on an idle or off player (`is_play_before_next`); plan's `next()` calls next only | Keep NERV's, change the plan | Owner rule there, already copied, few lines |
| NERV splits VOLUME CONTROL and VOLUME LEVEL entities | Adapt (drop) | Spec has one media player choice |
| NERV `send_*` take `on_done` (failure toast); our `MediaSource` commands return nothing | Keep the plan's shape; a failed command calls `on_changed` only if state changed. Decide in 6c-2 whether MUSIC needs a failure line | The port is built; the spec asks for a failure line only for triggers |
| NERV `TriggerService` = one NVS button, `send_trigger`, `on_trigger_done`; plan = many records, `run(button, on_done)` | Adapt (rewrite service, keep `trigger_call`) | Web and device both edit the buttons (A12) |
| Plan's `make_trigger_call` returns `optional`; NERV's returns `Result` (`unsupported`) | Keep NERV's, change the plan and its test | Copy unchanged; the error reaches `on_done` |
| `HaConnection::on_status_changed` is one slot, taken by `AppController` (cleared on stop); plan's `HaMediaSource`, `HaNotifier` each need status | Keep the built shape: `apply_ha_status` forwards `set_status` / `on_connected()`, as NERV's `main` does | Taking the slot in a service would silently replace the app's handler |
| Plan 6c-5: `ScreenService::set_watched` fed from `ha_settings`. On `plan-6b` it takes `display::HaChoices`, stored in NVS `display` (`presence_entity`, `presence_name`, `rel_light`, `rel_light_name`, `rel_strongest`) until 6c | Change the plan: add a one-time move of those keys into `ha_settings`, and point 6b's pages at the record | The owner's sensor and light picks would be lost at the 6c update |
| `ServiceCall` (NERV's, copied) always targets an `entity_id` and carries at most one number; a notify call needs a text `message` and no target | Keep NERV's shape; send the reminder with `post_resource` to `/api/services/notify/<name>`, body `{"message":…}`, and say so in 6c-6 | No change to the copied protocol code |
| NERV reports covers and track changes; plan's `on_position` | Adapt (new) | NERV ticks position in `PlayerService`, not in the source |
| Plan 6e-7 heading puts the media bar on the session page (WS22); its file list and tests name `dashboard/MusicPanel`; spec says Dashboard until 5b | Change the plan: after 5b merges, use `pages/session/` | 5b adds the session page; one place only |

## 4. In NERV or the spec, not covered by the plan

| Item | Where | Suggestion |
| --- | --- | --- |
| Trigger picker hides the state of scenes and buttons (`is_trigger_state_shown`); spec 6a: "no state for action entities" | `trigger_call.cpp` | Use it in 6c-5 |
| Quiet window after a (re)connect for triggers, script run from outside (`apply_ha_connected`, `on_outside_trigger`) | `trigger_service.cpp` | Skip: the spec shows no outside runs |
| "Success / couldn't reach Home Assistant" shown after a tap | `docs/features/trigger.md` | 6c-5 should name both copy rows; the plan names only the failure |
| Position extrapolation between reports, and a clock behind the report counts as 0 s | `player/model/now_playing.cpp` | In 6c-2 and 6e-7 (spec 6c: ticked from `media_position` + `_updated_at`) |
| A group or player lacking `VOLUME_SET` (only step) | `make_volume_state` (`can_set`) | Decide in 6c-2: our volume bar sends a level, so hide or disable it when `can_set` is false |
| Demo mode: a trigger or media tap sends nothing and shows done | `trigger.md` | Check 6c wiring against this repo's demo mode |
| Always-on rules found by audit | `NERV:docs/research/always-on-audit.md`, advice file "Traps we hit" | Read before 6e-3 |

Nothing in NERV covers: notifications, stats sensors (T5, T7), workout music and auto workout music (A10, A11), the
`ha_settings` and `trigger` records, any server or web part.
