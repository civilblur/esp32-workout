# Home Assistant and real-time sync: design (plan 6)

Status: written 2026-12-25 for plan 6, from the owner's decisions below. Calls marked *(my call)* are proposals the
owner can overrule. Requirements: `docs/REQUIREMENTS.md` A1–A14, T4, T5, T7, Y11–Y14. Terms: `docs/GLOSSARY.md`
("Screen and Home Assistant", "Data and sync"). It replaces the Home Assistant parts of
`2026-12-24-workout-app-design.md` where they differ ("Picking Home Assistant things": the server now has its own
login for the web app; "Time": the server's time comes first).

## Intent

The board is a calm Home Assistant panel as well as a training log: music controls, trigger buttons, a screen that
sleeps, dims and follows the room's light, and reminders on the phone. All of that was built and debugged once in
esp32-music-display ("NERV OS") on the same board, so the device copies its code. The web app, which must do what
the device does (Y11), gets music and trigger buttons through the server. And while both sides are touched, the
server learns to tell its clients at once when something changed, so a set logged on the phone shows on the board
within seconds and both show the same rest countdown.

## Owner decisions (2026-12-25)

| # | Decision | Source |
| --- | --- | --- |
| D1 | Home Assistant runs **direct on the device**, reusing esp32-music-display's code; not through the workout server. A1 stays as written (log in on the device, login flow, tokens, WebSocket, mDNS). | Owner, relayed from the esp32-music-display session ("go with recommended"); REQUIREMENTS A13 |
| D2 | The server is for **workout data, real-time sync and time**: its time in every reply, SNTP the fallback, Home Assistant's `Date` header another source. | Same; Y13 |
| D3 | **The device stays fully usable with the server down**: logging, rest timer, routines, the history on the device and every Home Assistant feature work; only sync waits. Nothing on the device blocks on the server. | Owner: "note that if the server is down you should still be able to use the device"; Y12 |
| D4 | The web app reaches Home Assistant through **the server's own, separate login** (server-side, web only): media controls, trigger buttons, entity pickers. The device never depends on it. Its own sub-plan, so it can be dropped. | Owner's answer "Server's own login (Recommended)"; A14 |
| D5 | **Real-time sync** as esp32-music-display advised: one server→client channel that says "changes since N exist", instant push of a logged set, `+1 MIN` and a rest's start, the rest synced as an end time counted against server time; channel down → the scheduled cycle carries on. | Owner asked whether it is possible; Y14 |

Earlier the same day the owner approved a server-hosted connection for both sides ("do that then"); D1–D4 replace it.
It is recorded under "Approaches considered".

## The picture

```
            Home Assistant (owner's, LAN)
             ▲  WebSocket + REST            ▲  WebSocket + REST
             │  (device's own login)        │  (server's own login, web only: plan 6e)
   ┌─────────┴──────────┐            ┌──────┴────────────────────────┐
   │ board (ESP32-S3)   │  HTTP sync │ workoutd (Docker on the Mac)  │  HTTP + changes channel  ┌─────────┐
   │ HA, screen rules,  │◀──────────▶│ records, stats, time,         │◀────────────────────────▶│ web app │
   │ music, triggers    │  changes   │ changes channel, web HA       │                          └─────────┘
   │ journal, sync      │◀── channel─┤                               │
   └────────────────────┘            └───────────────────────────────┘
```

Two independent Home Assistant connections, one per side. The board's never passes through the server (D1, D3);
the server's serves only the web app (D4). What the two share is the settings, as records (below).

## Sub-plans

| Plan | What | Needs |
| --- | --- | --- |
| 6a | Device Home Assistant core: copied models, ports, `HaService`, adapters, login page, entity picker | main |
| 6b | Device screen rules: brightness, timeout, auto-dim, sleep schedule, presence, light follow (slice `display`) | 6a |
| 6c | Device music, trigger buttons, settings records, notifications and stats sensors | 6a, 6b |
| 6d | Real-time sync: server time, the changes channel (server, device, web), the synced rest end | 6a Tasks 2 and 5 (the WebSocket port and adapter) |
| 6e | Web Home Assistant through the server's own login (separable) | 6c Task 1 (record kinds), 6d (the channel) |

## 6a. Device Home Assistant core

Copied from esp32-music-display (read only; paths there under `components/home_assistant/`), with the advice file's
traps as rules. The slice is `firmware/components/home_assistant/` (namespace `home_assistant`).

**Copied as-is** (pure, with their host tests from `tests/host/home_assistant/`): `ha_url`, `login_flow`,
`ha_session`, `ws_protocol`, `frame_assembler`, `entity_table`, `entity_options`, `entity_filter`, `entity_picker`,
`value_placeholder`, `entity_label`, `entity_domains`, `http_date`, `media_player_mapping`. Not copied: `option_list`
(stored picker lists: the picker loads live, *(my call)*, YAGNI until a slow picker shows), covers, templates, time
zone and home location (this firmware has `local_time`; night comes from `sun.sun`, 6b).

**Ports.** `shared/port/ws_client.h` (moved to `shared` so the changes channel can use it too, and given a bearer
token and the close code); `home_assistant/port/http_client.h` (Home Assistant's own HTTP port, with form bodies and
streamed replies, unlike `shared::HttpClient`); `home_assistant/port/ha_connection.h` slimmed to what this firmware
uses: `start_entity_watch`, `stop_entity_watch`, `send_service_call`, `fetch_resource`, `post_resource` (T7),
`get_status`, `on_status_changed`; `home_assistant/port/ha_discovery.h`.

**`HaService`** (copied, then adapted: client id `http://sibyl-system-os.local/`, NVS namespace `home_assistant`, no
pattern lock, no covers or templates). Its rules stay word for word, each one a bug NERV OS had:

- Login: `/auth/login_flow`, the two-factor step only when asked, `/auth/token` code exchange; the password lives only
  until it is sent; a reply to an older login is dropped.
- Session: key `login` (`{"ha_url","username"}`) and key `tokens` (`{"access_token","refresh_token","expires_at_s"}`),
  written login first, each read back. Tokens are plain in NVS: NVS encryption needs an eFuse key, and no eFuse is
  ever burnt (CLAUDE.md).
- Refresh 60 s before expiry and on a 401, one refresh at a time (callers wait on it). Only `/auth/token` answering
  400/401/403 with `invalid_grant` or `access_denied` logs out (`is_session_revoked`); any other refusal keeps the
  session and backs off.
- One WebSocket, reconnect 1, 2, 4, 8, 16, then 30 s; Wi-Fi back → a waiting try after 1 s, waits start over.
  `auth_invalid` → one refresh, then reconnect; refused again → back off (never a tight loop: IP ban). A token Home
  Assistant rejected is never presented again: it is stale in memory, so the next socket waits for a refresh.
- `subscribe_entities` for the whole watched set after every (re)connect; the state that comes back is "sent again",
  not a change from outside (the watchers' quiet window, ~3 s).
- Actions only while connected; waiting ones fail with `network_unreachable` on a drop.
- A message over 256 KB, or with no free block of it + 64 KB (one trial allocation, never a heap walk), is dropped and
  logged. Entity table and watches in PSRAM (`std::pmr`).
- Requests: 10 s connect/write/read; a non-streamed request has a 20 s whole-request deadline, each step within what
  is left of it (R22b); 60 s streamed body. Caps: 16 KB login, 64 KB a `post_resource` reply, 2 MB `/api/states` and
  `/api/services` (its notify domain parsed only up to 64 KB, beyond → too large; R34). The entity picker keeps at most
  2000 options (beyond → too large, TRY AGAIN) and shows 60 rows of the current filter, then `Search to see more`; the
  search covers every option held (R33). The token goes only to Home Assistant's own URL; every request passes the
  outgoing allowlist (Home Assistant's URL, a login being made, the server address); a failed or cancelled login's
  URL leaves it.

**Adapters** (copied whole): `EspWsClient` (now `shared/adapter/esp_ws_client.cpp` + `websocket_task_memory.h`;
10 s network timeout, ping 30 s, pong timeout 10 s, 4 KB chunks, no auto-reconnect of its own, task stack 8 KB in
PSRAM, priority 5, core 1), the Home Assistant HTTP worker `ha_http` (12 KB stack in PSRAM, priority 3; its own worker
so a slow server never holds a Home Assistant request and the reverse, D3), `MdnsHaDiscovery` (`_home-assistant._tcp`,
3 s, freed after each search, used only to fill the URL field). Managed components `espressif/esp_websocket_client`
and `espressif/mdns`, pinned as NERV OS pins them. TLS buffers in PSRAM (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC`), for an
`https://` Home Assistant.

**Memory budget.** Today (V4.2.x, 30 s after boot): internal free 132 KB, lowest 124 KB. With Home Assistant connected
and the changes channel up the plan's floor is internal free ≥ 100 KB and lowest ≥ 90 KB at 30 s; PSRAM use is not a
concern (8 MB). Measured at each sub-plan's checkpoint (`device.sh monitor`, the memory line).

**Pages** (new; our look, not NERV's screens): Settings → CONNECTIONS → `Home Assistant` (row value: the host, or
`Not logged in`) opens the Home Assistant page: logged out, the login form (URL with FIND, user name, password, LOG
IN; then TWO-FACTOR CODE when asked); logged in, URL, user, status, LOG OUT (asks). The entity picker is a layer
(DESIGN-LANGUAGE "Close or back"): search, domain segments when more than one domain has entities, rows of name,
entity id and state (no state for action entities: it says nothing there), a pinned first row for `None` where the
choice can be empty. Rules copied from NERV OS's `features/home_assistant.md` → "The entity picker".
Mockups first (6a Task 6).

## 6b. Device screen rules (slice `display`)

Copied from NERV OS's `screen_schedule` (only the backlight half: no clock, time zone, rotation or screen colour) into
`firmware/components/display/` (namespace `display`): models `display_brightness`, `presence`, `display_schedule`,
`screen_timeout`, `relative_brightness` (kept under its name, with this project's words in the copy), and
`ScreenService`, the backlight part of `ScheduleService`.

**The rule, first that applies** (NERV OS's order, our terms; rule 0 the owner's, 2026-12-26):

0. A vacant room (the sensor's real `off`), outside the wake window: off once Screen off after (30 s with Never) has
   run from the later of going vacant and the last touch, also while the session keeps the screen on. Presence has
   priority: with no one there the screen need not stay on.
1. Sleep hours, outside the wake window: off (not with STAY ON WHILE SOMEONE IS THERE and someone there).
2. The reference light is off at **night** with *Screen off when the light is off* on, outside the wake window: off.
3. The screen timeout has run out (counted per presence: occupied doesn't run; vacant from the later of going vacant
   and the last touch; unknown from the last touch, or from when presence became unknown while lit): off.
4. An alert wake (rest end, reminder banner) until a touch, at most 30 s: the brightness.
5. Auto-dim: `to_dimmed_pct(followed level)`, faded over 60 s.
6. The followed level (light follow), or the brightness with no reference light or none reported yet.

**Light follow** (REQUIREMENTS A5–A8; NERV OS's RELATIVE BRIGHTNESS, the same rule):
`screen = floor + min(light / reference max, 1) × (brightness − floor)`, to the nearest 5 %, the floor never above the
brightness. The screen ceiling *is* the brightness (one setting shown twice, as the owner ruled on NERV OS). A light on
without a level counts as 100 %. A group reports the mean of its lamps that are on (turning off its dimmest lamp makes
the screen brighter: Home Assistant's behaviour, not fixed). Changes fade over 1 s; going dark doesn't fade.
Light off → on counts as an arrival. Auto-dim compares against the followed level, not the stored brightness, or every
light change would start the 60 s dim fade.

**Night** (only at night: pick 1, provisional, controller's pick 2026-12-25, owner to confirm; `sun.sun` *(my call)*): the light-off rule counts only while Home Assistant's `sun.sun` is `below_horizon` (NERV OS
counts sunset to sunrise from a stored location; watching `sun.sun` needs no location code). Unknown → day → a light
that is off gives the brightness. Off at night with the toggle off → the floor.

**Presence** (A4; owner 2026-12-26): binary sensors with device class `occupancy`, `presence` or `motion`; `on`
occupied, `off` vacant; any other state (`unavailable`, `unknown`) and Home Assistant not connected (connecting,
unreachable, logged out) are **unknown**: never vacant and no last state kept, so the other rules apply (the timeout
from the last touch, or from when presence became unknown while lit: never dark at once; sleep hours; auto-dim; the
session hold; Never stays on). A screen that is dark when a vacant room's presence becomes unknown stays dark, until
a touch or an arrival (the reference light turned on). Connected again, presence stays unknown until the sensor's
state comes or the quiet window (3 s) ends, then the sensor's state counts again (Home Assistant sends again only
states that changed, so an old `on` never lights a room emptied meanwhile): a vacancy counts from then on a lit screen
(a dark one stays dark), and an occupied state sent again is no arrival. The
choices are kept while logged out. Only a real `off` turns the screen off. Unknown or off → on is an arrival: the screen wakes at the auto-dim level where auto-dim applies, else the
brightness; the timeout counts from then; not in the sleep hours unless STAY ON WHILE SOMEONE IS THERE.

**This project's additions:**

- **The session keeps the screen on** (design spec "Rest timer": it never sleeps during a session, unless the room is
  vacant, owner 2026-12-26):
  `ScreenService::set_kept_on(true)` while the session screen shows skips rules 1–3 and 5; light follow still sets the
  level. The session hold yields to a vacant room (rule 0, owner 2026-12-26).
- **An alert in a vacant room** lights the screen for the alert wake (the brightness until a touch, at most 30 s), as
  NERV OS does.
- **Rest end** and a **reminder or heads-up banner** (T4, outside the sleep hours only) call `start_alert_wake()`.
- **Wake overlay:** while the backlight is off, a full-screen layer catches the first touch so nothing unseen is
  pressed; a touch on a dimmed screen undims and still acts.
- **Backlight fades** need finer steps than whole percents at the dark end: `board::set_backlight_level(float pct)`
  (LEDC duty at its full resolution); `set_backlight_pct` stays for the boot.

**Settings** (device only, NVS namespace `display`, keys as NERV OS's): `brightness_pct` 100, `timeout_s` 0 (always
on), `auto_dim_s` 0, `auto_dim_by_pct` 0 (LOWEST), `dim_sleep_only` false, `enabled` false, `off_minute` 1380,
`on_minute` 420, `on_if_occupied` false, `rel_least` 10 (screen floor), `rel_light_off` true (*Screen off when the
light is off*). The entity choices and the reference max are in the Home Assistant settings record (below);
until 6c builds it they are in NVS `display` (`presence_entity`, `presence_name`, `rel_light`, `rel_light_name`,
`rel_strongest`).

**Pages** (Settings mockup's SCREEN section, plus what A3 needs that it lacks; mockups first, 6b Task 4): `Brightness`
(value `75 %` or `Follows light`; always opens the brightness page, whose `Light follow` row (value `Off` or the
light's name, shown once Home Assistant is logged in) opens the light follow page: otherwise a person without a
reference light could never reach it (UX review 2026-12-25)),
`Auto-dim` (page: DIM AFTER, DIM BY, SLEEP HOURS ONLY; the mockup's `Dim after` stepper can't hold A3's level;
pick 3, provisional, controller's pick 2026-12-25, owner to confirm), `Screen off after` (stepper over 30 s … 120 min, then Never for always on: "Always on" did not fit the stepper, sim 2026-12-25), `Sleep` (page: the `Sleep schedule`
switch, OFF FROM, TO in whole minutes (the sibling projects' time wheels, owner 2026-12-13; was 5 min steps), STAY ON
WHILE SOMEONE IS THERE when a sensor is set), `Presence sensor` (page: the sensor via the picker,
which pins `None` and says each sensor's state as Someone there / No one there; the row's own value may read `Off`;
renamed from `Wake on presence`, UX review 2026-12-26: the sensor also turns the screen off, and that comes first). The light follow page as `LightFollow.dc.html`: REFERENCE LIGHT, REFERENCE MAX, SCREEN FLOOR, SCREEN
CEILING, *Screen off when the light is off*, the chart and the live `LIGHT 35 % → SCREEN 60 %` readout.

## 6c. Device music, trigger buttons, settings records, notifications

**Where every Home Assistant choice lives (A12):**

| What | Where | Edited on |
| --- | --- | --- |
| Media player, presence sensor, reference light (each `{"entity_id","name"}` or null), reference max (`reference_max_pct` 70), notify action (`"notify.mobile_app_phone"` or null), auto workout music (false) | record `ha_settings`, seed id `main` (`protocol/seed.json`, added as a new seed record) | device, web (6e) |
| Each trigger button: `label`, `entity_id`, `order`, `workout_music` | record `trigger` (the reserved kind), one per button; a delete is the hidden flag | device, web (6e) |
| Brightness, timeout, auto-dim, sleep schedule, screen floor, light-off toggle | device NVS `display` | device |
| The device's login and tokens | device NVS `home_assistant` | device |
| The server's login and tokens | server data folder, `home-assistant.json` | web (6e) |

Records because both sides edit them and the sync's later-change-wins rule already settles that; the device reads
its local copy, so it works with the server down (D3). Two `trigger` records marked workout music: the one changed
last counts. The web app's pickers list entities from the server's own login (6e), so the device no longer sends
`PUT /api/v1/ha-options` (the endpoint stays, unused, *(my call)*).

**Music** (A2, A2a): `HaMediaSource`, copied from NERV OS and fitted to this firmware's `media::MediaSource`: the media
player's watch, `make_now_playing` → `media::MediaState` (title, artist, playing, position ticked from
`media_position` + `media_position_updated_at`, duration, volume), `media_player.media_play_pause`,
`media_next_track`, `media_previous_track`, `volume_set`. It calls `on_changed` only on a real change of what MUSIC
shows (carried from plan 3c: MUSIC redraws on every `on_changed`), and the position ticks the ring without a full
redraw. No player set or Home Assistant not connected → `is_available` false (MUSIC's off state, built).

**Trigger buttons** (A9–A11): `TriggerService` copied from NERV OS's `trigger` (entity → service by domain:
`script.turn_on`, `scene.turn_on`, `automation.trigger`, `button.press`, `input_button.press`), over the `trigger`
records. MUSIC's TRIGGERS row (mockup `Music.dc.html`), the session media bar's WORKOUT MUSIC button, and auto
workout music: the first set of a new session runs it once (never on a pulled session, never twice per session).
A button shows only what Home Assistant reports: no optimistic "on".

**Notifications** (T5): at the reminder or heads-up (the `reminder` slice's day decision), one `notify.<service>` call
with the banner's text, at most once per day per kind (the day kept in NVS `ha_notify`); Home Assistant down then →
sent when it connects, the same day only. **Stats sensors** (T7): `POST /api/states/sensor.workout_last_session`
(state: the last session's start, `device_class: timestamp`; attributes routine, variant) and
`sensor.workout_week` (training days this week; attributes target, fulfilled), after a session's first set and on
every connect. A 401/403 there (a non-admin user) stops them for the run and the Home Assistant page says so.

**Pages** (Settings mockup's HOME ASSISTANT section; mockups first, 6c Task 4): `Notify action` (picker of `notify.*`
services from `/api/services`), `Media player` (picker with ALL / ACTIVE / AVAILABLE), `Trigger buttons` (list, ADD
TRIGGER BUTTON, a button's page: label (keyboard), entity (picker of the action domains), WORKOUT MUSIC, DELETE; and
*Play workout music when a session starts*).

## 6d. Real-time sync

### Server time (Y13)

Every `workoutd` reply carries `X-Server-Time-Ms` (Unix ms, written as the reply leaves). The device's HTTP adapter
reads it into `shared::HttpResponse::server_time_ms`; the sync hands it on from a genuine reply only (an acked push or a
pulled page of the known database, or a pairing while none is known) to
`ClockService::apply_workout_server_time(unix_ms, round_trip_ms)` (adds half the round trip). Order of sources:
**workout server, SNTP, Home Assistant's `Date` header**: a source sets the clock when it is unknown, or when it is
at least 1 s off and no source above it set the clock in the last 3 hours. So the board's clock is the server's
within a round trip, and with the server down SNTP carries on (D3).

The replies are not authenticated, so two guards bound the server:

- **SNTP bound:** for 3 hours after an SNTP answer, a server time more than 5 minutes off it is refused, logged and not
  recorded as a server set; an SNTP answer that far off the clock wins over the server.
- **Server proof:** after the server's database changes under a pairing, its time waits until it agrees within
  5 minutes with a recent SNTP answer. Pairing counts as the owner's confirmation. Without SNTP the server therefore
  gives no time until the owner pairs again.

The web app keeps a **server clock offset** (`serverNow()`): server ms + half the round trip − the local time the reply
arrived, the median of the last 5.

### The changes channel

`GET /api/v1/stream`, upgraded to a WebSocket. **Transport, chosen *(my call)*:**

| Option | On the board | On the server and web | Verdict |
| --- | --- | --- | --- |
| **WebSocket** | `esp_websocket_client` is already there for Home Assistant (6a), with ping/pong, close codes and the PSRAM stack proven on this board; its own task, so sync's HTTP worker stays free | axum's `ws` feature; browsers send the cookie on a same-origin upgrade | **Chosen** |
| Server-Sent Events | needs a second `esp_http_client` task holding a never-ending reply (the sync worker is one request at a time with a 2 s gap per host, so it can't); no ping, so a dead link looks alive | simplest in a browser (`EventSource` reconnects by itself) | No: a second copy of the HTTP machinery without its liveness rules |
| Long-poll | a TCP connect and request per change, and it too holds a worker | trivial | No: heavier and no faster |

- **Auth:** a device sends `Authorization: Bearer <device token>` on the upgrade (never in the URL: URLs get logged);
  the web app sends its cookie, and the server checks that `Origin` names the request's own `Host` (else 403
  `bad_origin`, against cross-site WebSocket hijacking). An `Authorization` header is judged as a device only, as on
  every route. 401 before the upgrade for a bad credential.
- **Server → client** (text, ≤ 256 bytes): `{"type":"changes","change_no":N,"server_time_ms":T}` at open and whenever
  the store's newest `change_no` rises. The store keeps the newest number in a `tokio::sync::watch`, so a slow client
  gets only the latest (backpressure by design: nothing queues), at most one message per 200 ms per connection.
  6e adds `ha_status` and `ha_state` for web clients only.
- **Client → server:** nothing in 6d. A text frame over 1 KiB closes the socket (1009).
- **Liveness:** the server pings every 30 s and closes a connection silent for 75 s; the device's client pings every
  30 s with a 10 s pong timeout (6a's settings).
- **Ends:** revoking a device closes its streams with code 4401; logout, a password change elsewhere or removing the
  account closes that web session's streams with 4401. At most 64 streams; more → 503 `busy` before the upgrade.
- **Device** (`server_sync::ChangesChannel`, a second `EspWsClient`, plain `ws://` to the server address): runs while
  paired and the link is up; reconnects 1, 2, 4, 8, 16, then 30 s; link up → a try after 1 s. A `changes` with N above
  the pull cursor → `SyncService::sync_now()`, or, during a cycle, one more pull after it. 401 or close 4401 → the
  channel stops until the next pairing and calls `sync_now()` so the sync reads the 401 (NOT PAIRED); a token the sync
  sees rejected closes it too. Its `server_time_ms` does not go to the clock (an unchecked socket message would pass the
  database and server-proof gate); the pull it starts brings the time. A notice during a sync backoff is
  dropped; the scheduled retry pulls anyway. The channel's own backoff starts over only after a connection stayed open 30 s, and such a
  connection also ends an offline (never a refused) sync backoff once, so sync carries on soon after an outage. Cost: an
  8 KB PSRAM task stack, two 4100-byte PSRAM buffers, one lwIP socket (~1–2 KB internal); no TLS on the LAN.
- **Web** (`src/api/stream.ts`): opens when logged in, reconnects 1 → 30 s, closes on logout; a `changes` with N above
  the replica's cursor runs the replica's pull. Down → the replica pulls as it does now.
- **Pushing at once:** the device already pushes 1 s after its own write (`kOwnWritePushMs`; it groups a set with its
  session record), the web app writes straight to the server. Nothing else changes; the 15 min cycle and the 30 s
  outbox check stay as the fallback.

### The synced rest end

Plan 5b builds the format and the web's side first (`2026-12-25-web-session-design.md`, "Order with plan 6d"): server
time, `rest`, the web's `serverNow()`, and also a session's `variant` and a set's `hidden` on a web write.

A session record's `data` gains an optional `rest`: `{"set_id":"<the set>","ends_at_ms":N}`. The rest end is
`rest.ends_at_ms` when `rest.set_id` is the session's last counted set, else that set's `logged_at_ms` + its rest
(× 1000). `+1 MIN` writes the session record with `ends_at_ms` = the current end + 60 000, on the device and (plan 5b)
the web app; logging a set writes nothing new. The server lets a web write change a stored session's `hidden` and its
`data.rest`, nothing else (`logged_record` otherwise). The device stops reading and writing NVS `rest_extra` (one
running rest at the update loses its `+1 MIN`). Counted against the device's clock (set from server time) and the web
app's `serverNow()`; with the server down the device counts on its own clock.

## 6e. Web Home Assistant through the server's own login (separable)

Server module `src/ha/` (Rust, new; NERV OS's rules ported, not its code):

| File | What |
| --- | --- |
| `url.rs` | URL normalising as `ha_url` (bare host → `http://` + `:8123`; http/https only; trailing `/` dropped) |
| `secret.rs` | `Secret(String)`: `Debug`/`Display` print `***`; the only type tokens and passwords travel in |
| `session_file.rs` | `<data>/home-assistant.json` (0600, temp + fsync + rename, the store's permission rules): URL, user, access token, refresh token, expiry. Outside the database, so backups and a restore never carry or bring back a session |
| `login.rs` | the login flow, two-factor, code exchange; client id `http://sibyl-workoutd.local/` (Home Assistant lists it under the user's refresh tokens, where the owner can revoke it too); error codes as NERV OS's |
| `client.rs` | one tokio task owns the connection: auth, refresh 60 s before expiry and on a 401 (one at a time by construction), the revocation rule, backoff 1 → 30 s, `auth_invalid` → one refresh then backoff, ping 30 s / pong 10 s, `subscribe_entities` with only the entities in use (the `ha_settings` media player), re-sent after every reconnect, re-read after every store change |
| `entities.rs` | the watched states, diffed so only real changes go out, attributes trimmed per domain (media player: title, artist, duration, position and its time, volume, state) |
| `actions.rs` | the allowlist, below |
| `options.rs` | picker lists from one cached `/api/states` (60 s, or `refresh=1`) and `/api/services` (notify) |

No mDNS on the server: inside Docker on the Mac (Colima) multicast doesn't reach the container, and `.local` names may
not resolve there; the form asks for the address and a failure says to use the IP address.

**Web API** (web session only; a device token gets 401):

| Endpoint | → |
| --- | --- |
| `GET /api/v1/ha` | `{"status","url","username"}` (status: GLOSSARY "Home Assistant status") |
| `POST /api/v1/ha/login` `{"url","username","password"}` | `{"result":"logged_in"}` or `{"result":"two_factor"}`; 422 `bad_url`, 401 `wrong_login`, 403 `user_not_allowed`, 503 `ha_unreachable`, 502 `tls_untrusted`, 502 `ha_refused` (detail: Home Assistant's reason), 409 `login_running` |
| `POST /api/v1/ha/login/code` `{"code"}` | `{"result":"logged_in"}`; 401 `wrong_code` (may try again), 410 `login_expired` (no flow, or older than 5 min) |
| `DELETE /api/v1/ha/session` | 204: revokes the refresh token at Home Assistant (best effort), erases the file, `logged_out` |
| `GET /api/v1/ha/options?kind=media_player\|light\|presence\|action\|notify[&refresh=1]` | `{"options":[{"entity_id","name","state"}],"fetched_at_ms"}`; 409 `ha_logged_out`, 503 `ha_unreachable` |
| `POST /api/v1/ha/actions` | `{"action":"media","entity_id","command":"play_pause"\|"next"\|"previous"\|"volume","volume_pct"}` or `{"action":"trigger","entity_id"}` → 204; 422 `not_allowed`, 503 `ha_unreachable`, 502 `ha_refused` |

The login's flow id stays on the server, tied to the web session that started it; one login at a time.

**Allowlist** (`actions.rs`): `media_player.*` with `media_play_pause`, `media_next_track`, `media_previous_track`,
`volume_set` (`volume_level` = pct / 100); `script.*` → `script.turn_on`, `scene.*` → `scene.turn_on`,
`automation.*` → `automation.trigger`, `button.*` → `button.press`, `input_button.*` → `input_button.press`. Nothing
else, so a stolen web session can't unlock a door through this server.

**Live state:** the changes channel carries `{"type":"ha_status","status"}` and
`{"type":"ha_state","entity_id","state","attributes":{…}}` (the media player) to web clients, never to devices.

**Web pages** (mockup `WebSettings.dc.html`'s HOME ASSISTANT section, plus a login block it lacks; mockups first, 6e
Task 5): Settings → HOME ASSISTANT: status and user, LOG IN form (URL, user name, password; TWO-FACTOR CODE), LOG OUT;
pickers NOTIFY ACTION, MEDIA PLAYER, REFERENCE LIGHT, REFERENCE MAX, PRESENCE SENSOR; TRIGGER BUTTONS (label, runs,
workout music; ADD TRIGGER BUTTON); *Play workout music when a session starts*. The choices write the `ha_settings`
and `trigger` records (logged out, a picker shows the stored name and says to log in first). The media bar
(song, artist, previous, play/pause, next, volume) with the trigger buttons goes on the Dashboard until plan 5b's
session page takes it (pick 2 below; provisional, controller's pick 2026-12-25, owner to confirm).

## What is copied and what is new

| Piece | From esp32-music-display | New here |
| --- | --- | --- |
| HA models, ports, fakes, `HaService`, adapters | copied (namespace kept), slimmed port | `WsClient` in `shared` with bearer + close code |
| Login page, entity picker layer | rules only | our screens, mockups |
| Screen rules | models + the backlight half of `ScheduleService` | `set_kept_on`, `sun.sun` for night, rest/reminder alert wake, float backlight |
| Music | `HaMediaSource` | fitted to `media::MediaSource`, real-change-only `on_changed` |
| Triggers | `trigger_call`, `TriggerService` | records, workout music, auto workout music |
| Notify, stats sensors | — | new (`reminder` + `history` facts → service calls) |
| Changes channel, server time, rest end | advice only | all new (server, device, web) |
| Server HA client | rules only | Rust, new |

## Failure modes

| What fails | Device | Web app |
| --- | --- | --- |
| Server or Mac down | Everything works (D3): HA, screen, logging, rest. Sync and the channel back off; the clock from SNTP | Offline banner (built); no HA (6e is on the server) |
| Changes channel down, server up | The 15 min cycle and the push after own writes carry on | The replica pulls as today |
| Home Assistant down or restarting | Status `unreachable`, backoff 1 → 30 s. Presence is unknown and the screen works as without a sensor (owner 2026-12-26); the light keeps its last real level (pick 4 below, provisional, controller's pick 2026-12-25, owner to confirm), media off with its notice, a trigger tap says it failed, notifications wait for the connect (same day), stats sensors re-sent on connect | Pickers keep stored names, media bar off, `ha_unreachable` |
| Tokens refused (`invalid_grant`, `access_denied`) | Logged out; Settings says so; screen rules as without sensors | Logged out; LOG IN shown |
| An entity `unavailable` / `unknown` | Presence unknown (the screen as without a sensor); the light's last real level kept; media "unavailable" | Same |
| Wi-Fi down | Both sockets back off; link up → retry after 1 s | — |
| A non-admin Home Assistant user | Stats sensors skipped, the page says why; all else works | All works |

## Security

- Passwords: never stored, never logged, kept only until sent (device: the login form's buffer is cleared; server:
  `Secret`, dropped after the call).
- Tokens: device NVS `home_assistant` (plain: no eFuse, so no NVS encryption); server `home-assistant.json` 0600,
  outside the database and its backups. Neither ever in a log line, a URL or an error body; log tags `transport_ws`,
  `HTTP_CLIENT`, `HTTP_AUTH` stay at INFO on the board (`shared/model/secret_log_tags.h`); a test on each side greps
  the log output for a planted token.
- Tokens go only to Home Assistant's own URL; the board's outgoing allowlist holds only Home Assistant's URL, a login
  in progress and the server address.
- Revocation: LOG OUT on either side revokes that side's refresh token at Home Assistant; the owner can also revoke
  either client (`http://sibyl-system-os.local/`, `http://sibyl-workoutd.local/`) in Home Assistant's profile page.
- The changes channel: bearer header for devices, cookie + `Origin` check for the web, 4401 on revocation, frame caps.
- Server HA actions: web session only, the allowlist above.
- Plain HTTP on the LAN as everywhere in this project (the web password, the device token); remote use over Tailscale.

## Approaches considered

| Approach | Trade-off | Verdict |
| --- | --- | --- |
| Server-hosted HA for both (approved first on 2026-12-25) | One login; but the board's screen rules then need the server and the Mac up, a push stream for presence wake, and the server in every music tap | Replaced by D1–D4 (violates D3) |
| Device direct, device sends picker lists to the server (`PUT /ha-options`, the 2026-12-24 spec) | No second login; but the web app has no live media or triggers unless the device relays them, so the web app depends on the board | No (A14 asks for media and triggers on the web) |
| **Device direct + the server's own login for the web** | Two logins and two implementations (C++ copied, Rust new); each side stands alone | **Chosen** (D1, D4) |
| A long-lived access token pasted into the web app instead of the server's login flow | No refresh, no two-factor code in Rust; but the owner makes and pastes a token in Home Assistant, unlike the device's login | No: the owner asked for "a second login" (pick 5 below, provisional, controller's pick 2026-12-25, owner to confirm) |
| Settings in NVS only (as NERV OS) | Simpler on the device; the web app could not set them (A12) | No: records for what both sides edit |

## Copy

Device words go into `firmware/components/copy/include/copy/copy_table.inc` (`COPY(id, sv, zh_hk, en)`, the English
in all three as the existing rows do); web words into `server/web/src/app/copy.ts`. NERV OS's wording is the start
(its `features/home_assistant.md` → "Copy"), in this project's case rules (titles and labels upper case, rows and body
sentence case): `Home Assistant`, `Not logged in`, `URL`, `FIND`, `User name`, `Password`, `LOG IN`, `TWO-FACTOR CODE`,
`VERIFY`, `LOG OUT`, `Log out of Home Assistant?`, `Can't reach Home Assistant`, `Wrong user name or password`,
`Wrong code`, `Home Assistant's certificate isn't trusted`, `User isn't allowed to log in`,
`Login took too long. Try again`, `Home Assistant refused the login: {0}`, `Login failed. Try again`,
`Login not saved. Try again`, `Logged out. The saved login couldn't be erased` (a plain note at the top of the form),
`Logging in…`, `Searching…`, `No Home Assistant found. Type its URL`, `From your authenticator app`,
`Music, trigger buttons and light follow stop until you log in again. Your choices are kept.` (the log-out confirm's
body), `Connected`, `Connecting`, `Unreachable`, `Search`, `CLEAR`, `Nothing matches`, `TRY AGAIN`, `None`, the
picker's `ACTIVE`, `AVAILABLE`, `Media player`, the states (`On`, `Off`, `Playing`, `Paused`, `Idle`, `Standby`,
`Buffering`, `Unavailable`, `Unknown`), `Nothing to choose from in Home Assistant`, `Too many to list`,
`Search to see more`, `Log in to Home Assistant first`, `Follows light`, `Screen off when the light is off`,
`STAY ON WHILE SOMEONE IS THERE`, `Stats in Home Assistant need an administrator user`. The mockups' words win where
they exist; new words are reviewed with the mockups (caw-ux-review).

## Provisional picks (provisional, controller's pick 2026-12-25, owner to confirm)

The owner did not answer these in time; the controller took the recommended answer for each. They stand until the
owner says otherwise.

1. **Light off turns the screen off only at night** (NERV OS's later rule), not at any hour as A6 first said. Night:
   GLOSSARY "Night".
2. **The web media bar goes on the Dashboard, under NEXT**, until plan 5b's session page takes it.
3. **Auto-dim is a page** (DIM AFTER, DIM BY, SLEEP HOURS ONLY) instead of the Settings mockup's `Dim after` stepper (A3
   asks for the level).
4. **Home Assistant unreachable for a long time: the light keeps its last real level** (NERV OS's rule); no fallback
   to the brightness after some minutes. Presence no longer: the owner ruled on 2026-12-26 that presence is unknown
   while Home Assistant is down (the screen works as without a sensor; see "Presence").
5. **The server's Home Assistant login uses the login flow** (as the device does), not a pasted long-lived token.
