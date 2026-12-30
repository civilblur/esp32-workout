# Home Assistant

The device logs in to the owner's Home Assistant by itself, keeps the session, holds one WebSocket to it and offers
entity watches, actions and REST fetches to the features that use it (the screen rules, `display.md`; the music
controls, `music.md`; the trigger buttons, `triggers.md`; the stats sensors and rest alarm below; the reminders are the board's own, not Home Assistant's). It never
goes through the workout server (D3): Home Assistant works with the server down, and the server never waits on Home
Assistant. Plans 6a and 6c (spec `docs/superpowers/specs/2026-12-25-home-assistant-design.md` → "6a", "6c"); most of
the slice is copied from esp32-music-display (NERV OS), each copied file marked on its first line.

## What it does

- **Login** (Settings → CONNECTIONS → `Home Assistant`, the Home Assistant page): the URL (typed, or filled in by FIND
  over mDNS for the owner to check), user name and password, LOG IN. `/auth/login_flow` with client id
  `http://sibyl-system-os.local/`, the two-factor step only when Home Assistant asks for it (TWO-FACTOR CODE, VERIFY),
  then the `/auth/token` code exchange. The password lives only until it is sent; the form's field is empty after a
  refused login. A reply to an older or cancelled login is dropped.
- **Session**: NVS namespace `home_assistant`, key `login` (`{"ha_url","username"}`) and key `tokens`
  (`{"access_token","refresh_token","expires_at_s"}`), plain (no eFuse, so no NVS encryption). A new login erases the
  old tokens first, writes `login`, then `tokens`, each read back.
- **Token refresh** 60 s before expiry and on a 401, one at a time (callers wait on it). Only `/auth/token` answering
  400/401/403 with `invalid_grant` or `access_denied` logs out; any other refusal (a proxy's 403 page) keeps the
  session and backs off.
- **The WebSocket** (`ws://` or `wss://<host>/api/websocket`): one socket, reconnect after 1, 2, 4, 8, 16, then 30 s;
  Wi-Fi back → a waiting try runs after 1 s and the waits start over. `auth_invalid` → one refresh, then reconnect;
  refused again → the backoff (never a tight loop: Home Assistant's IP ban).
  The status every page reads: once an attempt has failed it stays `unreachable` through every retry until a
  connect succeeds; `connecting` only for the first attempt after boot, a new login or Wi-Fi back (R43; HaService
  keeps its own state for the backoff and reports this one).
- **Watches**: one `subscribe_entities` for the whole watched set after every (re)connect; states within 3 s of
  `auth_ok` are `is_resent` (sent again, not a change from outside).
- **Actions** only while connected; calls still waiting fail with `network_unreachable` when the socket drops.
- **REST**: `fetch_resource` / `post_resource` with the bearer token, only to Home Assistant's own URL.
- **The entity picker** (a layer; GLOSSARY "Entity picker"): `/api/states` (or `/api/services` for notify) under the
  2 MB cap, search, domain segments, a pinned NONE row where the choice can be empty. The presence sensor
  and light follow pages open it (6b, `display.md`), so do the rest alarm page's `Notify action` (the notify
  actions of `/api/services`, named from their ids, `notify.notify` = Default notifier, with the line "Gets the rest alarm when it is set to Notify." under the header)
  and `Media player` (ALL / ACTIVE / AVAILABLE; `Playback control`, `Volume control` and the rest alarm's `Alarm
  speaker` open the same list with `Same as media player` pinned in NONE's place, `Volume level` with `Same as volume
  control`), and a trigger button's RUNS
  (`triggers.md`).
- **Settings → Media** (a group, SettingsGroup.dc.html; owner 2026-12-29): PLAYER with `Media player` (the player's
  name, or None) and `Playback control`; VOLUME with `Volume control` and `Volume level` (the entity's name; empty
  `Same as media player` / `Same as volume control`, or None with no Media player; GLOSSARY "Media entities"); then
  `Trigger buttons` (None yet, 1 button, {0} buttons; its pages: `triggers.md`). A refused write says why where it was
  made (`settings::ui::get_not_saved_text`): a pick, under VOLUME, in the first screen. The Volume level adds a watch
  only when it is another entity (empty: the volume control's id, one watch). The pickers open through `app/src/ui/entity_picker_opening.h`.
- **Start** (`app/service/ha_start.h`, held by the app's controller): in a normal start the stored session is read at
  once (the Settings row shows `Connecting`, not `Not logged in`, before Wi-Fi), sync's server address goes on the
  outgoing allowlist straight from sync's memory (never a request, never a wait: D3), HaService starts at the first
  link up and hears every link change after (`set_network_up`). The address is given again each time the Server page
  saves one (an unpaired device's new address changes no sync status, so that can't be the signal). A safe start
  does none of it: HaService is never started, reads nothing and never connects; its `ha_http` worker task exists
  from boot all the same (12 KB in PSRAM).
- **Settings** (`app/service/ha_settings_controller.h`, held by the app's controller; GLOSSARY "Home Assistant
  settings", "Trigger record"): reads the newest `ha_settings` record and the `trigger` records, writes new versions
  through `TrainingStore::save` (the seed's id for `ha_settings`, every other field and unknown key kept; a trigger's
  delete is the hidden flag; marking one button the workout music unmarks the others in the same save), and hands the
  screen's choices to `ScreenService::set_watched` and the media entities to `HaMediaSource::set_entities`
  (`app::to_media_watch`: the Media player, Playback control and Volume control, and the Alarm speaker only while the
  rest alarm is Speaker) at a normal
  start and at every store change (own writes and pulled versions). A change is in use at once; a failed save goes
  back to the record's. A write the store answers `busy` is tried again 250 ms later. At the first 6c start it moves
  plan 6b's choices out of NVS `display` into the record (ruling R27; `display.md`). Never in a safe start.
- **Media entities** (owner 2026-12-29: "the selection of the player entity in home assistant, then a different entity
  for the actual control (play pause next prev) and then one for the audio level (volume)"; GLOSSARY "Media
  entities"): `ha_settings.media_player` is what MUSIC and the media bar show (song, artist, position, playing);
  `media_control` (Playback control) gets play/pause, next and previous, and its state and features decide play before
  next and whether previous works; `media_volume` (Volume control) gets the volume, and its level and `VOLUME_SET` are
  what shows. Each is `{"entity_id","name"}` or null; null or absent (every older record) is the Media player, so an
  existing setup works as before. With no Media player there are no music controls (both rows read None). The rest
  alarm's `rest_alarm_speaker` (Alarm speaker, owner 2026-12-29: "the media player isn't the same as the speaker")
  works the same way and plays without a Media player too. `HaMediaSource` watches each distinct entity once (two
  roles on one entity cost one watch; the Alarm speaker only while the rest alarm is Speaker), so a plain setup keeps
  its one watch; an entity's state lives in PSRAM (the default `std::pmr` resource), not internal RAM. How
  esp32-music-display's split maps here: its MEDIA PLAYER is the Media player; its VOLUME → CONTROL and VOLUME →
  LEVEL (`volume_entity`, `level_entity`) are both the one Volume control (the owner asked for three, not four); it
  has no Playback control (its commands go to the media player) and no Alarm speaker. Every id is checked at use
  (`is_media_player_id`: `media_player.` and `[a-z0-9_]+`, at most 255 bytes; the record keeps what it holds): any
  other (`all`, a comma list, another domain) counts as not set, so no call ever reaches more players than one.
  Follow-up: `set_entities` starts and stops each changed watch on its own, and HaService sends one unsubscribe and
  subscribe (and Home Assistant all the watched states again) per start or stop, so one settings change can cost a
  few round trips; a batch that sends one subscription would need a new `HaConnection` call.
- **No reminder notifications** (owner 2026-12-28: "no need for home assistant sound"; REQUIREMENTS T5): the reminder
  and heads-up are the board's reminder takeover (`display.md`, GLOSSARY "Reminder takeover"), never sent to Home
  Assistant. Until then they went to the notify action once a day each (ruling R33, R34); the NVS `ha_notify` keys
  `day_reminder` and `day_heads_up` they kept are never read again and never erased. The notify action is the rest
  alarm's (below).
- **Stats sensors** (REQUIREMENTS T7; GLOSSARY "Stats sensors"; `history/model/ha_stats.h`): `POST
  /api/states/sensor.workout_last_session` (state: the last session's start, ISO 8601 with the Stockholm offset,
  `device_class: timestamp`, attributes `routine` and `variant`, null for a free session, `friendly_name` Last
  workout) and `sensor.workout_week` (state: training days this week, as HOME's THIS WEEK; attributes `target`,
  `fulfilled`, `friendly_name` Workouts this week), on every connect and whenever a body changes (asked at every
  store change and every minute: a session's first set, a new training day, a new week, the weekly target, the clock
  set); a body already posted since the connect is not posted again. One post at a time: the week goes after the last
  session's answer (a user who is not an administrator gets one refused post, not two). With the clock not set only
  the last session goes. A 401 (after the one token refresh) or 403 there
  is `shared::Error::forbidden` (HaService's `send_fetch_request`): a user who is not an administrator. Then no stats
  post again until a log-out (another user may log in next), also across a restart: the refusal is kept in NVS
  `ha_notify` (`stats_refused`: a 64-bit hash of the saved login's URL and user name, never the names) and only the
  same login's counts, so a board that restarts often never sends a 401 per boot for Home Assistant's ban middleware
  (`http: login_attempts_threshold`) to count; a log-out erases it. The Home Assistant page says
  `Stats in Home Assistant need an administrator user` in warn
  under STATUS (HomeAssistant.dc.html `notadmin`; the open page redraws when it happens).
- **Rest alarm on Home Assistant** (task 6c-6b, rulings R50–R54; GLOSSARY "Rest alarm on Home Assistant", "Rest alarm",
  "Alarm stops after"; the Speaker plays the rest alarm sound since 2026-12-28, no text-to-speech; `home_assistant/service/rest_alarm_sender.h`, `model/rest_alarm.h`): when the running session's
  rest runs out, whatever screen shows (`app/service/rest_alarm_watch.h`: its end from the records,
  `app/model/running_rest.h`, the session screen's GLOSSARY "Rest end", so `+1 MIN` on the device or a pulled `rest`
  from the web moves it; looked at again at every store change and by a scheduler job at the end; ruling R56), with
  the rest-end alert wake, one alarm by `ha_settings.ha_rest_alarm`:
  Notify → `POST /api/services/notify/<name>` `{"message": "Rest over. Shoulder press, set 2."}` (logged as
  `/api/services/notify/<redacted>`); Speaker → one `POST /api/services/media_player/play_media` on every Alarm speaker
  (`ha_settings.rest_alarm_speakers`, at most 8, `entity_id` a list with several; an older record's single
  `rest_alarm_speaker` as a list of one; none: the Media player; owner 2026-12-29) with
  `media_content_id` `http://<the board's server address>/api/v1/sounds/<sound>/<seconds>.wav` (the `settings`
  record's `rest_alarm`, the web's REST ALARM: Chime, Pulse, Bell, Triple beep; absent or unknown: Chime, as the web
  reads it; `off`: nothing is sent, the row says No sound), `media_content_type` music, `announce` true (a player that
  supports announce pauses the music and resumes it). The media player fetches the WAV from the server
  (`protocol/README.md` "Rest alarm sounds"), which rings it for Alarm stops after (`settings.rest_alarm_stop_s`: 5,
  10 or 30 s; whole rings only, so it ends at the last ring that fits) and so ends by itself. At that time, or at a tap on the board while it rings (LVGL's
  inactive time, checked every 250 ms; a touch in the first 500 ms not counted), one `media_player.media_stop` goes to
  those speakers too, each only if its `media_content_id` (HaMediaSource watches every Alarm speaker) is still the sound's (`…/api/v1/sounds/….wav`) and
  Home Assistant is still connected. Many players keep the music's `media_content_id` during an announcement: there
  the check finds the music and sends nothing, which is safe (the file ends by itself at Alarm stops after; only a tap
  can't cut it short). A play_media answered after the 10 s drop (the request can't be cancelled) gets media_stop at
  once, by the same check. No server address on the board: nothing is sent, the row says Not paired. Once per rest (its set and end); never after a routine session's last planned
  set (no set comes next; the alert wake still ends that rest; a session without
  a routine keeps naming the exercise's next set), never for a rest cut short by the next set, an undo or the
  session's end, one
  that ran out more than 10 s before it was seen (a restart, the clock set), Home Assistant not connected, or a target missing; no queue,
  no retry; a send not answered in 10 s is dropped. Settings → Rest alarm → `On Home Assistant`
  (RestAlarm.dc.html): OFF / NOTIFY / SPEAKER, with Speaker the `Alarm speakers` row (the one's name, `2 speakers`, `Same as media
  player`, or None; it opens the picker of several: a checkbox on each row, a tap ticks or unticks it and is saved at
  once, the layer stays; search, no segments; Same as media player unticks all; 8 at most, then the rest are dim and
  the line under the pinned row says why), the line that says where it goes or what is missing (with Notify the `Notify action` row is on this page, its picker as before, owner
  2026-12-29; PAIR WITH SERVER opens the Server page; no speaker at all: the warn line, the row above is the
  picker; a sound is picked on the web, no button), MESSAGE (Notify) or SOUND (Speaker: the sound and how long it rings, `Chime, 10 s`) and SEND TEST
  (Speaker: 3 s of the sound, never longer than Alarm stops after, owner 2026-12-29: a short test; once Home Assistant
  took it, STOP TEST for as long as the sound rings with `Playing on <speakers>. Nothing
  heard? The speaker may not reach the server.`; STOP TEST, or a tap elsewhere that stops it, gives `Stopped.`, the
  sound's own end `Sent to <speakers>. …`, as Home Assistant only took the call; GLOSSARY "Stop test": STOP TEST sends
  media_stop to every speaker the test plays on, whatever they report). The line names every speaker, as the picker
  sorts them. The row's value says what is missing in warn (No speaker, No sound, Not paired, No Notify action).
  An older record's `ha_rest_alarm_voice` is ignored and kept. Logs: `rest alarm: notify sent`, `… not sent
  (<error>)`, `rest alarm: dropped, no answer in 10 s`, `rest alarm: sound stopped`, `… stopped by a tap`, `rest alarm: test stopped`; never the
  action, an entity, the message or the server's address.

## Rules (as built)

The spec's HaService rules, each one a bug NERV OS had, plus the security rounds S1–S7 of plan 6a:

- **S1, session writes fail closed**: erase the old tokens and check it (fails → the login fails, nothing written);
  write `login`, read back; write `tokens`, read back; a failed tokens write erases both, the login fails. A login
  without tokens is no session. A refresh overwrites the tokens in place; if that fails the old ones stay (same login).
- **S2, log-out checks its erases and revokes**: LOG OUT sends `POST <ha_url>/auth/revoke` (form `token=<refresh
  token>`, through the outgoing gate, the reply ignored and never waited for), then erases both keys and checks each;
  tokens that can't be erased are overwritten empty (read back as no session at the next start); the session in
  memory is dropped either way, and the form says `Logged out. The saved login couldn't be erased` in a plain note at
  its top when an erase failed.
- **S3, log-out cancels a pending login**: a user log-out also drops a login in progress (its reply logs nothing
  in); a revocation by Home Assistant only drops the session.
- **S4, discovered URLs checked**: an mDNS answer becomes a URL only through `check_discovered_url` (no user info,
  control characters, path, query or fragment; rebuilt from scheme, host and port). FIND fills the URL field only; the
  owner logs in.
- **S5, whole-request deadline**: 10 s per connect, write and read step, and 20 s for a whole request whose body is
  kept (60 s for a streamed body); past it `network_unreachable`. Caps: 16 KB for login replies, 64 KB for other
  replies, 2 MB for `/api/states` and `/api/services`. Redirects never pass the gate. Known limit (R25): a body that
  trickles without HTTP events is bounded only per step.
- **S6, cancel stops a pending login**: leaving the two-factor step or closing the page calls `cancel_login`; a reply
  still on its way stores no tokens and changes no status, and its URL leaves the allowlist (as a failed login's does,
  but a wrong two-factor code's: that one is tried again on the same flow).
- **S7, the picker bounded**: at most 2000 options (beyond: `Too many to list`, TRY AGAIN, no search field), the notify
  slice at most 64 KB (the element whose own leading key is `"domain":"notify"`), at most 60 rows of the current filter
  shown, then `Search to see more` (the chosen entity always among them: past the 60 it takes the last row); search
  covers every loaded option.
- **A rejected token is never presented again**: `auth_invalid` marks the access token stale in memory, so the next
  socket waits for a refresh; one refresh at once, and a fresh token rejected backs off (1, 2, 4 … 30 s, never reset
  while Home Assistant keeps rejecting) before the next refresh (the advice file's IP-ban trap).
- **The outgoing allowlist** (GLOSSARY): every request and the socket go only to Home Assistant's URL, a login being
  made, or the server address; the token goes only to Home Assistant's URL. A refused address is logged by host and
  port only.
- **Memory**: a WebSocket message over 256 KB, or with no free block of it + 64 KB (one trial allocation, never a heap
  walk), is dropped and logged. The entity table and watches are `std::pmr`; `app_main` makes PSRAM the default
  resource before anything else (`shared/adapter/psram_memory.h`), so they live in PSRAM. TLS buffers in PSRAM.
- **Secrets**: no log line holds a token, a password, a network name or a pairing code. `transport_ws` is off while a
  token is sent (it prints the upgrade request at ERROR); `HTTP_CLIENT`, `HTTP_AUTH` and `websocket_client` are held
  at INFO (`shared/model/secret_log_tags.h`).

## Log lines

HaService (through the app's log; tag `app` on the device):
`ha: logged in`, `ha: login failed: <error>`, `ha: session not written: <error>`, `ha: session not erased: <error>`,
`ha: tokens not written: <error>`, `ha: token refreshed`, `ha: token refresh refused: HTTP <status>`,
`ha: session revoked, logged out`, `ha: refresh token revoke sent`, `ha: socket auth ok`,
`ha: socket auth invalid; refreshing the token`, `ha: socket auth invalid again; refreshing after the backoff`,
`ha: socket closed`, `ha: socket message dropped: no session, <n> bytes`,
`ha: socket message dropped: unreadable, <n> bytes`, `ha: network back: reconnecting in 1 s`, `ha: entity watch started: <entity id>` (with
` (<watcher>)` when named), `home assistant: message too large`, `ha: message dropped: low memory`,
`outgoing refused: <host:port> (not set by the owner)`, `outgoing refused: an address it can't read`.

Device adapters: `ha_http` — `http <path> -> <status>, <n> bytes`, `http <path> failed: <error>` (the path without its
query), `reply too slow`, `reply of <n> bytes dropped: low memory`, `reply of <n> bytes is over the <m> byte limit`,
`streamed reply passed the <m> byte limit`, `streamed reply: <n> bytes read`,
`worker task not created; every request will fail`. `ws` — `socket open`, `socket closed (code <n>)`,
`upgrade refused: HTTP <status>`, `socket not started`, `message not sent: socket not open`,
`message not sent (<n> bytes)`, `message of <n> bytes over the <m> byte limit; dropped`,
`message of <n> bytes dropped: low memory`, `closer task not created; closing on the main loop`. `ha_mdns` —
`discovered <host:port>` or `discovered nothing`, `discovered URL refused` (never the value), `mdns_init failed: <err>`,
`query task not created`.

None holds a token, a password, a network name or a pairing code.

### The serial check for secrets

Some safe lines name the word "token" (none holds one): `ha: tokens not written: <error>`,
`ha: refresh token revoke sent`, `ha: socket auth invalid; refreshing the token`,
`ha: token refresh refused: HTTP <status>`, `ha: token refreshed`, `sync: token not saved: <error>`,
`sync: token refused: not paired`. One safe line names "password" (it holds none): the Wi-Fi setup's
`setup step wifi_password`, the step's name. No line names "bearer". So the check on a serial log (after a login; the
log goes to a temp file, never into the repo) is three greps: the first two print nothing, the third prints 0.

```sh
LOG="$(mktemp)" && firmware/tools/device.sh monitor 60 > "$LOG"
# 1. The words, without the safe lines above (colour codes, CR and the memory diagnostics' suffix stripped first).
perl -pe 's/\e\[[0-9;]*m//g; s/\r//g; s/ \[C\+\+ \d+, internal \d+\]$//' "$LOG" \
  | grep -i -E 'token|password|bearer' \
  | grep -v -E ': (ha: (tokens not written: [a-z_]+|refresh token revoke sent|socket auth invalid; refreshing the token|token refresh refused: HTTP [0-9]+|token refreshed)|sync: (token not saved: [a-z_]+|token refused: not paired)|setup step wifi_password)$'
# 2. Token-shaped values: a Home Assistant access token is a JWT (starts eyJ); an Authorization header's value.
grep -E 'eyJ[A-Za-z0-9_-]{8,}|[Bb]earer [A-Za-z0-9]' "$LOG"
# 3. The password typed at the login (read without echo, never in the shell history); prints 0.
read -rs PW && grep -cF -- "$PW" "$LOG"; unset PW
rm -f "$LOG"
```

## Sim scenarios

On `demo::DemoHomeAssistant` (answers at `http://192.168.1.20:8123`; `is_reachable`, `asks_two_factor`,
`is_discoverable`). The sim starts HaService through the app's start, as the device does.

- `ha.*` (`sim/scenarios/sim_scenarios_home_assistant.cpp`): `ha.row`, `ha.row_unreachable`, `ha.form`,
  `ha.searching`, `ha.not_found`, `ha.found`, `ha.logging_in`, `ha.error`, `ha.url_error`, `ha.two_factor`,
  `ha.wrong_code`, `ha.two_factor_back`, `ha.logged_in`, `ha.unreachable`, `ha.log_out`, `ha.logged_out`; the walk
  `ha.typing`.
- `picker.*` (`sim/scenarios/sim_scenarios_entity_picker.cpp`): `picker.list`, `picker.segment`, `picker.none`,
  `picker.none_chosen`, `picker.search`, `picker.nomatch`, `picker.cleared`, `picker.loading`, `picker.failed`,
  `picker.too_large`, `picker.retried`, `picker.many`, `picker.many_searched`, `picker.logged_out`, `picker.log_in`,
  `picker.media`, `picker.picked`, `picker.closed`; the walk `picker.typing`.

## Files

`firmware/components/home_assistant/` (slice README): `model/` (`ha_url`, `login_flow`, `ha_session`, `ws_protocol`,
`entity_table`, `entity_options`, `entity_filter`, `entity_picker`, `value_placeholder`, `entity_label`,
`entity_domains`, `http_date`, `media_player_mapping`, `ha_settings_record`, `rest_alarm`, `http_log`), `port/`
(`http_client.h`, `ha_connection.h`, `ha_discovery.h`), `service/ha_service.h`, `service/entity_picker_source.h`,
`service/ha_media_source.h` (`music.md`), `ui/` (`ha_page.h`, `ha_view.h`, `ha_settings_views.h`,
`entity_picker_page.h`, `entity_picker_view.h`), `adapter/` (`esp_http_client_adapter.h`: worker `ha_http`, 12 KB
stack in PSRAM, priority 3; `mdns_ha_discovery.h`: `_home-assistant._tcp`, 3 s, freed after each search).
`firmware/components/shared/`: `port/ws_client.h`, `adapter/esp_ws_client.h` (10 s network timeout, ping 30 s, pong
10 s, 4 KB chunks, no auto-reconnect, 8 KB task stack in PSRAM, priority 5, core 1), `model/frame_assembler.h`,
`model/outgoing_allowlist.h`, `service/outgoing_gate.h`, `adapter/psram_memory.h`, `adapter/heap_room.h`,
`model/secret_log_tags.h`. App: `app/service/ha_start.h`, `app/service/ha_settings_controller.h`,
`app/service/ha_stats_watch.h`, `app/service/rest_alarm_watch.h`, `app/model/running_rest.h`,
`app/src/ui/ha_controller.{h,cpp}`, `firmware/main/app_main.cpp` (the store, adapters,
HaService and `reminder::HaStatsSender` in `Device`). The rest alarm: `home_assistant/service/rest_alarm_sender.h`, `model/rest_alarm.h`, `ui/rest_alarm_views.h`,
`ui/rest_alarm_page.h`, `app/src/ui/rest_alarm_controller.{h,cpp}`. Stats: `reminder/service/ha_stats_sender.h`; history:
`history/model/ha_stats.h`.
Demo: `demo/demo_home_assistant.h`. Host tests: `tests/host/home_assistant/`, `tests/host/app/ha_start_test.cpp`,
`tests/host/app/ha_settings_controller_test.cpp`, `tests/host/shared/` (allowlist, frame assembler, fake socket, step
timeout); fakes `tests/host/fakes/fake_ha_*.h`, `fake_ws_client.h`. Managed components: `espressif/esp_websocket_client`
(shared), `espressif/mdns` (home_assistant), pinned as NERV OS pins them.

## Known limits

- Plan 6c's parts are proven on the host and in the sim only; the board and owner checks are in `docs/RESUME.md`.
- A stats post that keeps failing (not for want of an administrator) is tried every minute and holds back the week
  sensor behind it.
