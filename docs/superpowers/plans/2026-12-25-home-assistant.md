# Home Assistant and real-time sync (plan 6) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The board talks to Home Assistant itself (music, trigger buttons, a screen that sleeps, dims and follows the
room's light, notifications, stats sensors); the server tells every client at once when records change and gives
everyone its time; the web app gets music, triggers and pickers through the server's own Home Assistant login.

**Architecture:** Five sub-plans, each its own branch and each shippable alone: 6a the device's Home Assistant core
(copied from esp32-music-display), 6b the device's screen rules (slice `display`), 6c music, triggers, the settings
records, notifications and stats sensors, 6d real-time sync (server time, the changes channel on server, device and
web, the synced rest end), 6e the web app's Home Assistant through the server (separable: dropping it leaves 6a–6d
whole). The device never needs the server for anything but sync.

**Tech Stack:** firmware ESP-IDF 5.5.1, C++23, LVGL 9.2.2, doctest, SDL2 sim, managed components
`espressif/esp_websocket_client` and `espressif/mdns`; server Rust 1.100 (axum 0.8 + `ws`, tokio, rusqlite; 6e adds
`reqwest` with rustls and `tokio-tungstenite`); web React + TypeScript (Vite, vitest, Playwright).

**Spec:** `docs/superpowers/specs/2026-12-25-home-assistant-design.md` (the design; its "Owner decisions" D1–D5 are
the source of every rule here), `docs/REQUIREMENTS.md` (A1–A14, T4, T5, T7, Y11–Y14), `docs/GLOSSARY.md`, the
contract `protocol/README.md`. Reference (read only, never build or run there): `/Users/caw/git/esp32-music-display`
(paths below are relative to it when they start with `ref:`), and the advice file
`~/git/.test-queue/handoff/esp32-workout-ha-advice.md`.

## Global Constraints

- Every Global Constraint of plans 3c, 4 and 5 stands (records are the protocol's envelope, times in ms, grams, pure
  view headers, dark and light shots, every device word from `firmware/components/copy/include/copy/copy_table.inc`,
  every web word from `server/web/src/app/copy.ts`, design-system rules in `server/web/docs/README.md`).
- One branch per sub-plan from `main`: `plan-6a-ha-core`, `plan-6b-screen`, `plan-6c-music-triggers`,
  `plan-6d-realtime`, `plan-6e-web-ha`; merged and pushed when done and reviewed (OWNER-NOTES "Working mode").
- `/Users/caw/git/esp32-music-display` is read only: copy files out, never write, build, flash or run there. A copied
  file keeps a first-line comment `// Copied from esp32-music-display <path> at a4cb6b61; changed: <what>`.
- **D3 (owner):** nothing on the device blocks on, or waits for, the server. Home Assistant never goes through the
  server on the device. A test that runs the device with the server unreachable stays green in every sub-plan.
- **P1:** nothing deletes or rewrites a confirmed journal line; new record kinds are records like the others.
- Secrets: a password lives only until sent; tokens never in a log line, URL, error body or commit. The owner types
  every login on the device or the web page; no test touches the owner's Home Assistant except the owner-run steps
  marked 👉. No eFuse, no NVS encryption, no flash encryption.
- GLOSSARY first: a new term goes into `docs/GLOSSARY.md` before any code or screen uses it.
- New packages need a line in this plan: firmware `espressif/esp_websocket_client`, `espressif/mdns` (6a); server
  axum feature `ws` and dev-dependency `tokio-tungstenite` (6d), `reqwest` (no default features; `rustls-tls`,
  `json`) and `tokio-tungstenite` with `rustls-tls-webpki-roots` (6e); 6e also moved `futures-util` (already locked)
  from dev-dependencies to dependencies (ruling R22); web none. Rerun `server/tools/vendor.sh` after a server
  dependency.
- Board: only `/dev/cu.usbserial-16`, only in the checkpoint tasks; small flash/monitor runs may use
  `firmware/tools/device.sh` directly, heavy runs go through the test queue.
- Fast checks per task (named in each task). Heavy checks only at each sub-plan's checkpoint: `firmware/tools/test-host.sh`
  (ends `Status: SUCCESS!`), `firmware/tools/sim.sh shots` and `SIM_LIGHT=1 firmware/tools/sim.sh shots` ("0
  failed"), `firmware/tools/device.sh build`; in `server/`: `cargo test --locked`,
  `cargo clippy --locked --all-targets -- -D warnings`, `cargo fmt --check`; in `server/web`: `npm run check`,
  `npm run build`, `npm run e2e`; `server/tools/smoke.sh` through the queue.
- Memory floor on the board (spec 6a): internal free ≥ 100 KB and lowest ≥ 90 KB 30 s after boot with Home
  Assistant connected and the changes channel up.
- The spec's "Provisional picks" 1–5 (provisional, controller's pick 2026-12-25, owner to confirm) are built as written: light off → screen off only at night,
  the web media bar on the Dashboard under NEXT, an Auto-dim page, last presence and light kept while Home Assistant
  is unreachable, the login flow on the server.
- UI: a page without a mockup gets one first (`docs/mockups/project/*.dc.html` per `docs/mockups/BRIEF.md`), reviewed
  with the `caw-ux-review` skill, before its UI task. Never open a browser except Orca's or Playwright.

---

# Plan 6a: device Home Assistant core

Branch `plan-6a-ha-core`. Ends with the owner logging in on the board.

## Review Focus (6a)

- A refresh reply that is a proxy's 403 page (no `invalid_grant`) must keep the session and back off, never log out
  → test in Task 3 `refresh 403 without invalid_grant keeps the session`.
- `auth_invalid` right after a fresh token must back off, never refresh in a loop (IP ban) → Task 4
  `auth_invalid twice backs off`.
- A reconnect sends the whole watched set again and its states don't count as outside changes → Task 4
  `reconnect resubscribes and marks states as sent again`.
- A `/api/states` reply over 2 MB, or a WebSocket message over 256 KB, is refused without a crash → Task 4
  `oversized message is dropped and logged`, Task 8 `picker shows TRY AGAIN on too_large`.
- The password or a token must never reach the event log → Task 9 boot check greps the serial log; Task 3
  `log lines hold no token` (scans `FakeLog`).

### Task 6a-1: Pure Home Assistant models, copied

**Files:**
- Create: `firmware/components/home_assistant/include/home_assistant/model/{ha_url,login_flow,ha_session,ws_protocol,frame_assembler,entity_table,entity_options,entity_filter,entity_picker,value_placeholder,entity_label,entity_domains,http_date,media_player_mapping}.h` and the matching `src/model/*.cpp`, copied from `ref:components/home_assistant/`
- Create: `firmware/components/home_assistant/CMakeLists.txt` (from `ref:`, requires `shared`, `json`)
- Create: `firmware/tests/host/home_assistant/*_test.cpp`, copied from `ref:tests/host/home_assistant/` for the files above
- Modify: `firmware/components/home_assistant/README.md` (what is built), `firmware/tests/host/CMakeLists.txt` only if the glob needs it

**Interfaces:**
- Produces: the `home_assistant::` model API exactly as in `ref:` (`make_ha_url`, `parse_login_step`, `HaSession`,
  `is_session_revoked`, `ServiceCall`, `WsMessage`, `parse_ws_message`, `FrameAssembler`, `EntityTable`,
  `EntityState`, `EntityOption`, `parse_entity_options`, `kActionDomains`, `kMediaPlayerDomains`, `kPresenceDomains`,
  `kLightDomains`, `parse_http_date`, `make_now_playing`). Changes: `login_flow`'s client id
  `http://sibyl-system-os.local/`; `entity_domains` gains `kNotifyDomain = "notify"` and drops domains this firmware
  has no picker for (sensor channels, alerts).

- [ ] **Step 1: Copy the tests first** and add one new case to `login_flow_test.cpp`:
  `CHECK(make_login_start_body().find("http://sibyl-system-os.local/") != std::string::npos);`
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*login*'` → FAIL (no sources).
- [ ] **Step 3: Copy the sources**, rename includes from `ref:`'s `shared/…` to this repo's where they differ
  (`shared/model/error.h`, `shared/model/json.h`), put `EntityTable` and `EntityState` strings on `std::pmr` as `ref:`
  does, set the client id.
- [ ] **Step 4: Run** `firmware/tools/test-host.sh -tc='*home_assistant*'` → PASS.
- [ ] **Step 5: Commit** `feat(home_assistant): pure models copied from esp32-music-display`.

### Task 6a-2: Ports and fakes, the WebSocket port in `shared`

**Files:**
- Create: `firmware/components/shared/include/shared/port/ws_client.h`
- Create: `firmware/components/home_assistant/include/home_assistant/port/{http_client,ha_connection,ha_discovery}.h` (from `ref:`, slimmed)
- Create: `firmware/tests/host/fakes/{fake_ws_client.h,fake_ha_http_client.h,fake_ha_connection.h,fake_ha_discovery.h}` (from `ref:tests/host/fakes/`)
- Test: `firmware/tests/host/shared/fake_ws_client_test.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace shared {
  class WsClient {  // one WebSocket; callbacks on the main loop; on_text_received gets whole messages
   public:
    virtual ~WsClient() = default;
    virtual void start_socket(std::string url, std::string bearer_token = {}) = 0;  // token: Authorization header
    virtual void stop_socket() = 0;
    virtual void send_text(std::string text) = 0;
    std::function<void()> on_socket_opened;
    std::function<void(int32_t close_code)> on_socket_closed;  // 0: no close frame (dropped, refused, timed out)
    std::function<void(int32_t http_status)> on_upgrade_refused;  // the upgrade answered without 101 (401 …)
    std::function<void(std::string_view)> on_text_received;
  };
  }
  namespace home_assistant {
  enum class HaStatus { logged_out, connecting, connected, unreachable };
  class HaConnection {
   public:
    virtual void start_entity_watch(std::string_view entity_id, EntityCallback on_change, std::string_view watcher = {}) = 0;
    virtual void stop_entity_watch(std::string_view entity_id, std::string_view watcher = {}) = 0;
    virtual void send_service_call(const ServiceCall& call, DoneCallback on_done) = 0;
    virtual void fetch_resource(std::string path, size_t max_bytes, BytesCallback on_done) = 0;
    virtual void post_resource(std::string path, std::string json_body, BytesCallback on_done) = 0;
    virtual HaStatus get_status() const = 0;
    std::function<void(HaStatus)> on_status_changed;
  };
  }
  ```
  `FakeWsClient` records `started_url`, `bearer_token`, `sent_texts` and has `open()`, `close(int32_t)`,
  `refuse(int32_t)`, `receive(std::string_view)`. `FakeHaConnection` holds watches by id and `emit(EntityState)`,
  `set_status(HaStatus)`, `calls` (sent `ServiceCall`s) and `answer_call(shared::Result<void>)`.

- [ ] **Step 1: Write** `fake_ws_client_test.cpp`: `start_socket("ws://h/x","tok")` then `CHECK(fake.bearer_token == "tok")`; `fake.close(4401)` reaches `on_socket_closed` with `4401`; `fake.refuse(401)` reaches `on_upgrade_refused(401)`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*fake_ws*'` → FAIL.
- [ ] **Step 3: Write the ports and copy the fakes** (rename `ref:`'s `home_assistant::WsClient` to `shared::WsClient`).
- [ ] **Step 4: Run** the same → PASS.
- [ ] **Step 5: Commit** `feat(shared): WebSocket port; home_assistant ports and fakes`.

### Task 6a-3: `HaService` login and session

**Files:**
- Create: `firmware/components/home_assistant/include/home_assistant/service/ha_service.h`, `src/service/ha_service.cpp` (from `ref:`, the login, session and storage parts first)
- Test: `firmware/tests/host/home_assistant/ha_service_login_test.cpp` (from `ref:`)

**Interfaces:**
- Consumes: Task 6a-1 models, Task 6a-2 ports, `shared::KvStore`, `shared::Clock`, `shared::Scheduler`.
- Produces: `class HaService : public HaConnection` with `HaService(HttpClient&, shared::WsClient&, HaDiscovery&,
  shared::KvStore& store /* namespace home_assistant */, shared::Clock&, shared::Scheduler&)`;
  `read_stored_session()`, `start()`, `set_network_up(bool)`, `fetch_discovered_url(std::function<void(std::optional<std::string>)>)`,
  `start_login(std::string url, std::string username, std::string password)`, `send_two_factor_code(std::string)`,
  `erase_session()`, `has_session()`, `get_username()`, `get_ha_url()`,
  `std::function<void(const LoginOutcome&)> on_login_outcome`, `std::function<void(std::string_view)> log`.
  Keys `login`, `tokens` as in `ref:` (no `session` migration, no pattern lock).

- [ ] **Step 1: Copy the login tests** and add: `refresh 403 without invalid_grant keeps the session` (refresh reply
  403 body `<html>`: `CHECK(service.has_session())`, status `unreachable`); `log lines hold no token` (every string
  passed to `log` during login + refresh: `CHECK(line.find("access-123") == npos)` for the fake token).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*ha_service_login*'` → FAIL.
- [ ] **Step 3: Copy and adapt** the login, two-factor, code exchange, session write/read and `is_session_revoked`
  paths; drop pattern-lock sealing.
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** `feat(home_assistant): login flow and session`.

### Task 6a-4: `HaService` connection, watches, actions

**Files:**
- Modify: `firmware/components/home_assistant/src/service/ha_service.cpp`, `include/.../ha_service.h`
- Test: `firmware/tests/host/home_assistant/ha_service_connection_test.cpp` (from `ref:`)

**Interfaces:**
- Produces: the `HaConnection` overrides; constants `kTokenRefreshMarginS = 60`, `kReconnectDelaysMs = {1000, 2000,
  4000, 8000, 16000, 30000}`, `kWsMessageMaxBytes = 256 * 1024`, `kMessageSpareBytes = 64 * 1024`,
  `kHaQuietMs = 3000` (states after a (re)connect are "sent again": `EntityState::is_resent` true).

- [ ] **Step 1: Copy the connection tests** and add: `auth_invalid twice backs off` (after `auth_invalid`, one refresh,
  `auth_invalid` again → no second refresh; the next socket start only after 1000 ms on `FakeScheduler`);
  `reconnect resubscribes and marks states as sent again` (two watches; close; reopen; one `subscribe_entities` with
  both ids; the first state within 3000 ms has `is_resent`); `oversized message is dropped and logged` (a 300 KB text
  → no watcher call, one log line `home assistant: message too large`); `fetch to another host is refused` (an
  `entity_picture` URL on another host → `outgoing_refused`, nothing sent; copy `ref:components/shared/…/outgoing_gate.h`
  into `shared/service/outgoing_gate.h`, allowing Home Assistant's URL, a login in progress and the server address).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*ha_service_connection*'` → FAIL.
- [ ] **Step 3: Copy and adapt** `ref:`'s socket, refresh, backoff, watch, subscription and service-call code; drop
  templates, covers, time zone, home location; `fetch_resource` and `post_resource` over `HttpClient` with the token.
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** `feat(home_assistant): connection, watches and actions`.

### Task 6a-5: Device adapters

**Files:**
- Create: `firmware/components/shared/src/adapter/esp_ws_client.cpp`, `include/shared/adapter/esp_ws_client.h`, `src/adapter/websocket_task_memory.h` (from `ref:components/home_assistant/src/adapter/`)
- Create: `firmware/components/home_assistant/src/adapter/{esp_http_client_adapter,mdns_ha_discovery}.cpp` + headers (from `ref:`)
- Modify: `firmware/main/idf_component.yml` (the two managed components, pinned as `ref:` pins them), `firmware/sdkconfig.defaults` (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y` if not set), `firmware/components/shared/include/shared/model/secret_log_tags.h` (add `websocket_client`)

**Interfaces:**
- Produces: `shared::EspWsClient(int core = 1, uint32_t stack_bytes = 8192)` implementing `shared::WsClient`
  (`Authorization: Bearer` header when a token is given; close code and refused upgrade status reported; ping 30 s,
  pong timeout 10 s, network timeout 10 s, 4 KB buffer, no auto-reconnect); `home_assistant::EspHttpClient` (worker
  `ha_http`, 12 KB PSRAM stack, priority 3); `home_assistant::MdnsHaDiscovery`.

- [ ] **Step 1: Copy the adapters**, change the namespace of the WebSocket one to `shared`, add the bearer header
  (`esp_websocket_client_append_header`) and the close-code / upgrade-status reporting.
- [ ] **Step 2: Build:** `firmware/tools/device.sh build` → succeeds; the app partition's free space printed.
- [ ] **Step 3: Commit** `feat(shared,home_assistant): ESP-IDF WebSocket, HTTP and mDNS adapters`.

### Task 6a-6: Mockups for the Home Assistant page and the entity picker

**Files:**
- Create: `docs/mockups/project/HomeAssistant.dc.html` (logged out form, two-factor, logged in, log out confirm, an error), `docs/mockups/project/EntityPicker.dc.html` (list, search with keyboard, empty, loading, failed)

- [ ] **Step 1: Draw** per `docs/mockups/BRIEF.md` (copy `Home.dc.html`'s head and colour object; example data from
  BRIEF "Example data"; the URL `http://192.168.1.20:8123`).
- [ ] **Step 2: Review** with the `caw-ux-review` skill; fix its findings; list the words it settled.
- [ ] **Step 3: Commit** `docs(mockups): Home Assistant page and entity picker`.

### Task 6a-7: The Home Assistant page

**Files:**
- Create: `firmware/components/home_assistant/include/home_assistant/ui/{ha_view.h,ha_page.h}`, `src/ui/{ha_page.cpp,ha_view_copy.cpp}`
- Create: `firmware/components/app/src/ui/ha_controller.{h,cpp}`
- Modify: `firmware/components/copy/include/copy/copy_table.inc` (the spec's "Copy" words for this page), `firmware/components/settings/…` (CONNECTIONS row `Home Assistant`), `firmware/components/app/include/app/app.h` (`AppPorts::home_assistant`)
- Create: `firmware/sim/scenarios/sim_scenarios_home_assistant.cpp`
- Test: `firmware/tests/host/home_assistant/ha_view_test.cpp`

**Interfaces:**
- Consumes: `HaService` (Task 6a-3/4).
- Produces: `struct HaView { enum class Mode { form, two_factor, logged_in } mode; std::string url, username, error; HaStatus status; bool is_busy; }`,
  `HaView make_ha_view(const HaService&, const LoginOutcome* last)`, `std::string_view to_ha_status_text(HaStatus)`;
  `AppPorts` gains `home_assistant::HaService& home_assistant`.

- [ ] **Step 1: Write** `ha_view_test.cpp`: logged out → `Mode::form`; `LoginOutcome` needs two-factor → `two_factor`;
  `invalid_auth` → `error == copy "Wrong user name or password"`; `to_ha_status_text(HaStatus::unreachable) ==
  "Unreachable"`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*ha_view*'` → FAIL.
- [ ] **Step 3: Implement** the view, the page (fields open the keyboard; FIND fills the URL from mDNS; the password
  field cleared after LOG IN), the controller (posts every answer as a job; drops one for a page no longer shown) and
  the row (value: the host from `get_ha_url`, or `Not logged in`).
- [ ] **Step 4: Run** the test → PASS; `firmware/tools/sim.sh shot 'ha*'` → 0 failed (scenarios `ha.form`,
  `ha.two_factor`, `ha.logged_in`, `ha.error`, `ha.log_out`).
- [ ] **Step 5: Commit** `feat(home_assistant): the Home Assistant page`.

### Task 6a-8: The entity picker page

**Files:**
- Create: `firmware/components/home_assistant/include/home_assistant/ui/entity_picker_page.h`, `src/ui/entity_picker_page.cpp`, `src/ui/entity_picker_copy.cpp`
- Create: `firmware/components/home_assistant/include/home_assistant/service/entity_picker_source.h`, `src/service/entity_picker_source.cpp`
- Test: `firmware/tests/host/home_assistant/entity_picker_source_test.cpp`

**Interfaces:**
- Produces: `struct PickerSpec { std::span<const std::string_view> domains; bool has_player_state_filter; std::optional<std::string> pinned_label; std::function<bool(const EntityOption&)> keep; }`;
  `void open_entity_picker(const PickerSpec&, std::optional<std::string> selected_id, std::function<void(std::optional<EntityOption>)> on_pick)`;
  `class EntityPickerSource { void fetch(const PickerSpec&, std::function<void(shared::Result<std::vector<EntityOption>>)>); }`
  over `HaConnection::fetch_resource("/api/states", 2 * 1024 * 1024, …)`; the notify list from `/api/services`.

- [ ] **Step 1: Write** `entity_picker_source_test.cpp`: `/api/states` fixture with a light, a motion binary sensor
  and a door sensor; spec `kPresenceDomains` + `keep = is_presence_sensor` → one option; a `too_large` reply →
  error `too_large` (the page shows TRY AGAIN: `picker shows TRY AGAIN on too_large`, a sim scenario);
  `/api/services` with `notify.mobile_app_phone` → option `notify.mobile_app_phone`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*entity_picker_source*'` → FAIL.
- [ ] **Step 3: Implement** the source (parse in PSRAM, once) and the page (rules from `ref:docs/features/home_assistant.md`
  → "The entity picker": case-blind search, segments only with more than one domain, ALL/ACTIVE/AVAILABLE for media
  players, pinned row).
- [ ] **Step 4: Run** → PASS; `firmware/tools/sim.sh shot 'picker*'` → 0 failed.
- [ ] **Step 5: Commit** `feat(home_assistant): entity picker`.

### Task 6a-9: Wiring and checkpoint

**Files:**
- Modify: `firmware/main/app_main.cpp` (make `HaService` with its adapters, start it at the first link up),
  `firmware/components/app/src/ui/start_app.cpp` (pass the link; a safe start never starts it),
  `docs/features/home_assistant.md` (new: what it does, files, rules, log lines, sim scenarios),
  `ARCHITECTURE.md` (component row), `docs/RESUME.md`
- Test: `firmware/tests/host/app/ha_start_test.cpp`

- [ ] **Step 1: Write** `ha_start_test.cpp`: a normal start with a stored session and the link up → `FakeWsClient`
  started with `ws://…/api/websocket`; a safe start → never started; with the server address unreachable
  (`FakeHttpClient` for sync answering `network_unreachable`) the Home Assistant connection still opens (D3).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*ha_start*'` → FAIL, then implement, then PASS.
- [ ] **Step 3: Heavy checks:** test-host, both sim shot runs, `device.sh build` (Global Constraints).
- [ ] **Step 4: Board:** `firmware/tools/device.sh flash`, `firmware/tools/device.sh monitor 60` → boot to HOME,
  0 crashes, `Synced`; the memory line meets the floor.
- [ ] **Step 5: 👉 Owner:** on the board, Settings → Home Assistant → FIND or type the URL, log in (with two-factor if
  set); the row shows the host and `Connected`. Then `firmware/tools/device.sh monitor 30` and
  `grep -i -E 'token|password|bearer' ` on its output → nothing.
- [ ] **Step 6: Commit** `docs: Home Assistant feature doc, plan 6a done`.

---

# Plan 6b: device screen rules (slice `display`)

Branch `plan-6b-screen`, after 6a.

## Review Focus (6b)

- The presence sensor going `unavailable` must not turn the screen off, and must not keep a last state either (owner
  2026-12-26): presence is unknown and the timeout runs as without a sensor → Task 6b-2b
  `presence unavailable falls back to the timeout` (was 6b-2 `presence unavailable keeps occupied`).
- A light change must use the 1 s follow fade, not the 60 s dim fade, also while auto-dim is set → Task 6b-2
  `light change follows in one second with auto-dim set`.
- A touch on a dark screen must only wake it, not press what is under it → Task 6b-3 sim walk
  `display.wake_overlay` (tap on a button while dark: no action, backlight on).
- The session screen must never time out or dim during a rest, even in the sleep hours (unless the room is
  vacant, owner 2026-12-26) → Task 6b-2
  `kept on skips timeout, sleep and dim`.
- Turning the reference light off just after a touch must not black out the person using the screen → Task 6b-2
  `light off within 30 s of a touch keeps the wake window`.

### Task 6b-1: Display models, copied

**Files:**
- Create: `firmware/components/display/include/display/model/{display_brightness,presence,display_schedule,screen_timeout,relative_brightness,display_settings}.h` and `src/model/*.cpp`, from `ref:components/screen_schedule/` (namespace `display`)
- Create: `firmware/components/display/CMakeLists.txt`
- Test: `firmware/tests/host/display/*_test.cpp`, from `ref:tests/host/screen_schedule/` for these files

**Interfaces:**
- Produces: `display::to_backlight_pct`, `to_dimmed_pct`, `to_dim_fade_pct`, `to_relative_pct`, `is_off_with_light`,
  `to_light_reading`, `to_presence`, `to_timeout_idle_ms`, `is_presence_sensor`, `RelativeBrightness`
  (`strongest_pct` = reference max, `least_pct` = screen floor), and settings in namespace `display`
  (`display_settings.h`: the keys and defaults of spec 6b "Settings"; `rel_light_off` is a `bool`, true = screen off).
  `LightOffChoice` keeps only `screen_off` and `screen_at_least` (the toggle).

- [ ] **Step 1: Copy the tests**; change the light-off cases to the toggle; add `to_relative_pct({70, 10, screen_off},
  75, 45, false) == 50` (the spec's example).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*display*'` → FAIL.
- [ ] **Step 3: Copy the sources**, drop clock, time zone, rotation and colour.
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** `feat(display): backlight models copied from esp32-music-display`.

### Task 6b-2: `ScreenService`

**Files:**
- Create: `firmware/components/display/include/display/service/screen_service.h`, `src/service/screen_service.cpp` (the backlight half of `ref:…/schedule_service.cpp`)
- Test: `firmware/tests/host/display/screen_service_test.cpp` (adapted from `ref:`'s schedule service tests)

**Interfaces:**
- Consumes: `home_assistant::HaConnection` (Task 6a-2; `FakeHaConnection` in tests), `shared::KvStore`, `Clock`, `Scheduler`.
- Produces:
  ```cpp
  class ScreenService {
   public:
    ScreenService(home_assistant::HaConnection&, shared::KvStore&, shared::Clock&, shared::Scheduler&,
                  std::function<void(float pct)> set_backlight, std::function<int64_t()> get_touch_idle_ms,
                  std::function<bool()> is_clock_known, std::function<int32_t()> get_local_minute);
    void start();
    void set_watched(const HaChoices& choices);  // presence sensor, reference light, reference max (from the record, 6c)
    void set_kept_on(bool is_kept_on) override;  // the session screen
    bool is_kept_on() const;
    void start_wake();  void start_alert_wake() override;
    bool is_sleep_hours() const override;
    bool is_backlight_on() const;  bool is_backlight_dimmed() const;
    void write_brightness_pct(int32_t);  void set_level_preview_pct(int32_t);  // + the other write_/get_ pairs of ref:
    RelativeNow get_relative_now() const;
    std::function<void()> on_relative_light_changed;  std::function<void(bool is_on)> on_backlight_changed;
  };
  struct HaChoices { std::optional<home_assistant::EntityOption> presence, light; int32_t reference_max_pct = 70; };
  // What the app's controllers see of it (a test double stands in for it in their tests).
  class ScreenControl { public: virtual ~ScreenControl() = default; virtual void set_kept_on(bool) = 0;
                        virtual void start_alert_wake() = 0; virtual bool is_sleep_hours() const = 0; };
  ```
  `ScreenService` derives from `ScreenControl`.
  Watches as watcher `display`: the presence sensor, the light, and `sun.sun` (night = `below_horizon`).
  `kWakeWindowMs = 30000`, `kFollowFadeMs = 1000`, `kDimFadeMs = 60000`.

- [ ] **Step 1: Write the tests** (copy `ref:`'s, then add): `presence unavailable keeps occupied`;
  `light change follows in one second with auto-dim set` (auto-dim 60 s, a light change → the level reaches the new
  value at 1000 ms on `FakeClock`, `is_backlight_dimmed()` false); `kept on skips timeout, sleep and dim` (sleep
  hours now, timeout 30 s, idle 10 min, `set_kept_on(true)` → level = followed level); `light off within 30 s of a
  touch keeps the wake window`; `sun unknown counts as day` (light off, no `sun.sun` state → brightness);
  `alert wake shows brightness until a touch`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*screen_service*'` → FAIL.
- [ ] **Step 3: Implement** by copying `ScheduleService`'s backlight code (`to_backlight_pct` order, `refresh_backlight`,
  both fades, wake window, arrival, presence and light watches, `is_backlight_dimmed` against the followed level) and
  adding `set_kept_on` and the `sun.sun` watch.
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** `feat(display): ScreenService`.

### Task 6b-3: Board wiring: backlight level, touch idle, wake overlay, alert wakes

**Files:**
- Modify: `firmware/components/board/include/board/board.h`, `src/adapter/board.cpp` (`void set_backlight_level(float pct)`: LEDC duty at full resolution)
- Create: `firmware/components/app/src/ui/wake_overlay.{h,cpp}`
- Modify: `firmware/main/app_main.cpp` (make `ScreenService`; `get_touch_idle_ms` from `lv_display_get_inactive_time`), `firmware/components/app/src/ui/session_controller.cpp` (`set_kept_on` while shown; rest end → `start_alert_wake()`), the HOME controller (reminder or heads-up banner newly shown and not sleep hours → `start_alert_wake()`), `firmware/components/app/include/app/app.h` (`AppPorts::screen`)
- Test: `firmware/tests/host/app/screen_wiring_test.cpp`; sim scenario `display.wake_overlay`

**Interfaces:**
- Consumes: `ScreenService`, `ScreenControl` (6b-2). Produces: `AppPorts` gains `display::ScreenService& screen`; the
  session and HOME controllers take `display::ScreenControl&`.

- [ ] **Step 1: Write** `screen_wiring_test.cpp`: the session controller shown → `screen.is_kept_on()`; the rest's end
  tick → one `start_alert_wake` (a counting `ScreenControl` double); a banner in the sleep hours → none.
- [ ] **Step 2: Run** → FAIL; implement; → PASS. `firmware/tools/sim.sh shot 'display.wake_overlay'` → 0 failed
  (tap while dark: the button under it not pressed).
- [ ] **Step 3: Build:** `firmware/tools/device.sh build` → succeeds.
- [ ] **Step 4: Commit** `feat(app): screen rules wired to the board`.

### Task 6b-4: Mockups for the screen pages

**Files:**
- Create: `docs/mockups/project/{ScreenBrightness,AutoDim,Sleep,WakeOnPresence}.dc.html`; Modify: `docs/mockups/project/Settings.dc.html` (SCREEN section: `Brightness`, `Auto-dim`, `Screen off after`, `Sleep`, `Wake on presence`), `docs/mockups/project/LightFollow.dc.html` (only if the review changes it)

- [ ] **Step 1: Draw**; **Step 2: review** with `caw-ux-review`, fix; **Step 3: commit** `docs(mockups): screen pages`.

### Task 6b-5: The screen pages

**Files:**
- Create: `firmware/components/display/include/display/ui/{screen_views.h,light_follow_page.h,screen_pages.h}`, `src/ui/{light_follow_page.cpp,screen_pages.cpp,screen_view_copy.cpp}`
- Create: `firmware/components/app/src/ui/screen_settings_controller.{h,cpp}`
- Modify: `copy_table.inc`, the SETTINGS tab's SCREEN section
- Create: `firmware/sim/scenarios/sim_scenarios_display.cpp`
- Test: `firmware/tests/host/display/screen_views_test.cpp`

**Interfaces:**
- Produces: `std::string make_brightness_row_text(const ScreenService&)` (`75%` or `Follows light`),
  `LightFollowView make_light_follow_view(const ScreenService&)` (rows, chart points, `LIGHT 35 % → SCREEN 58 %` or
  the unavailable text), `std::string make_sleep_row_text(const DisplaySchedule&)` (`23:00–07:00` or `Off`).

- [ ] **Step 1: Write** `screen_views_test.cpp`: the mockup's numbers (light 35, max 70, floor 15, brightness 100 →
  readout `LIGHT 35 % → SCREEN 58 %` to the copy's spacing, and the chart point x 99, y 24 per the mockup's comment);
  no reference light → `make_brightness_row_text == "100%"`; sleep 23:00–06:30 → `23:00–06:30`.
- [ ] **Step 2: Run** → FAIL; implement pages (sliders preview with `set_level_preview_pct`, store on release; the
  reference light picker uses Task 6a-8 with `kLightDomains`, the presence picker `kPresenceDomains` + `is_presence_sensor`);
  → PASS. `firmware/tools/sim.sh shot 'display*'` → 0 failed.
- [ ] **Step 3: Commit** `feat(display): screen settings pages`.

### Task 6b-6: Checkpoint

**Files:** Create `docs/features/display.md`; Modify `ARCHITECTURE.md`, `docs/RESUME.md`.

- [ ] **Step 1: Heavy checks** (Global Constraints) → all pass.
- [ ] **Step 2: Board:** flash, `monitor 60`: 0 crashes, the memory floor. 👉 Owner: pick the reference light and the
  presence sensor; dim the light (the screen follows in about 1 s), turn it off at night (off; a tap lights it 30 s),
  leave the room for the timeout and come back (wakes).
- [ ] **Step 3: Commit** `docs: display feature doc, plan 6b done`.

---

# Plan 6c: music, trigger buttons, settings records, notifications

Branch `plan-6c-music-triggers`, after 6b.

## Review Focus (6c)

- A trigger tap while Home Assistant is down must say it failed, not show it ran → Task 6c-3 `trigger fails offline`.
- Auto workout music must run once per session: not on a pulled session, not on a reboot mid-session → Task 6c-3
  `auto workout music once per session`.
- Two trigger records marked workout music (one per side) must not show two WORKOUT MUSIC buttons → Task 6c-3
  `latest workout music wins`.
- MUSIC must not redraw for a state that changed nothing it shows (a position update) → Task 6c-2
  `position tick does not call on_changed`.
- A reminder must not be sent twice on one day across a reboot → Task 6c-6 `notify once per day across restart`.

### Task 6c-1: Record kinds `ha_settings` and `trigger`

**Files:**
- Modify: `protocol/README.md` (kinds table, the `ha_settings` seed record; `trigger` no longer reserved), `protocol/seed.json` (add `ha_settings` slug `main`, id = first 32 hex of SHA-256 of `sibyl-seed/ha_settings/main`), `protocol/fixtures/records/{ha_settings,trigger}.json`
- Modify: `firmware/components/journal/include/journal/model/record.h` (`RecordKind::ha_settings`, `RecordKind::trigger`), its `to_kind_name`/`parse_kind_name`
- Create: `firmware/components/home_assistant/include/home_assistant/model/ha_settings_record.h`, `src/model/ha_settings_record.cpp`; `firmware/components/trigger/include/trigger/model/trigger_record.h`, `src/model/trigger_record.cpp`
- Modify: `firmware/components/history/…/training_state.h` (keep the newest `ha_settings` and every `trigger`)
- Test: `firmware/tests/host/home_assistant/ha_settings_record_test.cpp`, `firmware/tests/host/trigger/trigger_record_test.cpp`; `server/tests/protocol_fixtures.rs`, `server/tests/seed.rs` (23 records)

**Interfaces:**
- Produces:
  ```cpp
  struct HaSettings { std::optional<EntityOption> media_player, presence_sensor, reference_light;
                      int32_t reference_max_pct = 70; std::optional<std::string> notify_action; bool auto_workout_music = false; };
  shared::Result<HaSettings> parse_ha_settings(std::string_view data);  std::string encode_ha_settings(const HaSettings&);
  struct TriggerButton { journal::RecordId id; std::string label, entity_id; int32_t order = 0; bool is_workout_music = false; };
  shared::Result<TriggerButton> parse_trigger(const journal::Record&);
  std::vector<TriggerButton> make_trigger_list(const TrainingState&);  // not hidden, by order then label
  std::optional<TriggerButton> find_workout_music(const TrainingState&);  // the workout_music one changed last
  ```
  `data` fields: `ha_settings` `{"media_player":{"entity_id","name"}|null,"presence_sensor":…,"reference_light":…,
  "reference_max_pct":70,"notify_action":null,"auto_workout_music":false}`; `trigger`
  `{"label","entity_id","order","workout_music"}`. Unknown keys survive a device rewrite.

- [ ] **Step 1: Write** the two firmware tests from the fixtures (round trip; unknown key kept; `reference_max_pct`
  outside 1–100 reads 70) and extend `server/tests/seed.rs`: 23 records, one `ha_settings`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*record*'` and `cargo test --locked seed` (in `server/`) → FAIL.
- [ ] **Step 3: Implement** the kinds, codecs, the seed record, the README rows.
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** `feat(protocol): ha_settings and trigger records`.

### Task 6c-2: `HaMediaSource`

**Files:**
- Create: `firmware/components/home_assistant/include/home_assistant/service/ha_media_source.h`, `src/service/ha_media_source.cpp` (from `ref:`, fitted to `media::MediaSource`)
- Modify: `firmware/main/app_main.cpp` (the app's `media` port is `HaMediaSource`; `NoMediaSource` stays for the safe start)
- Test: `firmware/tests/host/home_assistant/ha_media_source_test.cpp`

**Interfaces:**
- Consumes: `HaConnection`, `HaSettings::media_player`. Produces: `HaMediaSource(HaConnection&, shared::Clock&,
  shared::Scheduler&)`, `void set_player(std::optional<EntityOption>)`; `MediaSource` overrides; `on_changed` only
  when `title`, `artist`, `is_playing`, `duration_s`, `volume_pct` or `is_available` change; `std::function<void(int32_t
  position_s)> on_position` once a second while playing.

- [ ] **Step 1: Write**: a `media_player` state playing "Midnight City" / "M83", 134 of 243 s, volume 0.45 →
  `get_state()` matches; `position tick does not call on_changed` (a second state with only `media_position` → no
  `on_changed`, one `on_position`); `next()` → call `media_player.media_next_track` on the entity; status
  `unreachable` → `is_available` false.
- [ ] **Step 2: Run** → FAIL; implement; → PASS (`-tc='*ha_media*'`).
- [ ] **Step 3: Commit** `feat(home_assistant): media player as the media source`.

### Task 6c-3: `TriggerService` and auto workout music

**Files:**
- Create: `firmware/components/trigger/include/trigger/model/trigger_call.h`, `src/model/trigger_call.cpp` (from `ref:`), `include/trigger/service/trigger_service.h`, `src/service/trigger_service.cpp`
- Modify: `firmware/components/app/src/ui/session_controller.cpp` (first set of a new own session → `run_auto_workout_music`)
- Test: `firmware/tests/host/trigger/trigger_service_test.cpp`

**Interfaces:**
- Produces: `std::optional<home_assistant::ServiceCall> make_trigger_call(std::string_view entity_id)`;
  `TriggerService(HaConnection&, shared::KvStore& /* namespace trigger, key auto_session */)` with
  `void run(const TriggerButton&, std::function<void(shared::Result<void>)> on_done)` and
  `void run_auto_workout_music(const journal::RecordId& session_id, const HaSettings&, const TrainingState&)`.

- [ ] **Step 1: Write**: `make_trigger_call("scene.x")` → `scene.turn_on`; `"light.x"` → nullopt; `trigger fails
  offline` (status unreachable → `on_done` error `network_unreachable`); `auto workout music once per session` (twice
  for one session id, also after a new service on the same store → one call; off in settings → none);
  `latest workout music wins` (two records → `find_workout_music` gives the later `changed_at_ms`).
- [ ] **Step 2: Run** → FAIL; implement; → PASS (`-tc='*trigger*'`).
- [ ] **Step 3: Commit** `feat(trigger): trigger buttons and auto workout music`.

### Task 6c-4: Mockups for the Home Assistant settings and triggers

**Files:**
- Create: `docs/mockups/project/{TriggerButtons,TriggerEdit,NotifyPicker}.dc.html`; Modify: `Music.dc.html` and `SessionSet.dc.html` only if the review changes them

- [ ] **Step 1: Draw**; **Step 2: review** with `caw-ux-review`, fix; **Step 3: commit** `docs(mockups): trigger and notify pages`.

### Task 6c-5: Settings → HOME ASSISTANT, MUSIC's triggers, the session's WORKOUT MUSIC

**Files:**
- Create: `firmware/components/trigger/include/trigger/ui/{trigger_pages.h,trigger_views.h}`, `src/ui/{trigger_pages.cpp,trigger_view_copy.cpp}`
- Create: `firmware/components/app/src/ui/ha_settings_controller.{h,cpp}` (writes `ha_settings` and `trigger` records through `TrainingStore::save`; feeds `ScreenService::set_watched` and `HaMediaSource::set_player` on every store change)
- Modify: `firmware/components/media/src/ui/{music_screen.cpp,media_bar.cpp}` (TRIGGERS row; WORKOUT MUSIC button), `copy_table.inc`, the SETTINGS tab (HOME ASSISTANT section: Notify, Music player, Trigger buttons)
- Create: `firmware/sim/scenarios/sim_scenarios_triggers.cpp`
- Test: `firmware/tests/host/app/ha_settings_controller_test.cpp`

- [ ] **Step 1: Write**: picking a media player writes one `ha_settings` version with it and keeps the other fields;
  a pulled `ha_settings` with another reference light → `set_watched` gets it; a hidden trigger leaves the list.
- [ ] **Step 2: Run** → FAIL; implement; → PASS; `firmware/tools/sim.sh shot 'trigger*' 'music*' 'session.media*'` → 0 failed.
- [ ] **Step 3: Commit** `feat(app): Home Assistant settings, trigger buttons on MUSIC and in the session`.

### Task 6c-6: Notifications and stats sensors

**Files:**
- Create: `firmware/components/reminder/include/reminder/service/ha_notifier.h`, `src/service/ha_notifier.cpp`; `firmware/components/history/include/history/model/ha_stats.h`, `src/model/ha_stats.cpp`
- Test: `firmware/tests/host/reminder/ha_notifier_test.cpp`, `firmware/tests/host/history/ha_stats_test.cpp`

**Interfaces:**
- Produces: `std::string encode_last_session_state(const TrainingState&, …)` (the `POST /api/states` body:
  `{"state":"<ISO time>","attributes":{"device_class":"timestamp","routine","variant","friendly_name":"Last workout"}}`),
  `std::string encode_week_state(…)` (`{"state":"1","attributes":{"target":2,"fulfilled":false,"friendly_name":"Workouts this week"}}`);
  `HaNotifier(HaConnection&, shared::KvStore& /* namespace ha_notify, keys day_reminder, day_heads_up */)` with
  `void on_notice(reminder::Notice, std::string text, calendar::Date today, std::optional<std::string> notify_action)`,
  `void on_connected()`, `void on_session_changed()`; `bool is_stats_refused() const` (a 401/403 on `/api/states`).

- [ ] **Step 1: Write**: `notify once per day across restart` (notice, then a new notifier on the same store, same day →
  one call); Home Assistant down at the notice, connected later that day → one call; connected the next day → none;
  stats body matches the fixture strings above; a 403 reply → `is_stats_refused()` and no further posts this run.
- [ ] **Step 2: Run** → FAIL; implement (wire in `app_main.cpp`; the Home Assistant page shows
  `Stats in Home Assistant need an administrator user` when refused); → PASS.
- [ ] **Step 3: Commit** `feat(reminder,history): reminders and stats in Home Assistant`.

### Task 6c-7: Checkpoint

**Files:** Modify `docs/features/music.md`, create `docs/features/triggers.md`, modify `ARCHITECTURE.md`, `docs/RESUME.md`.

- [ ] **Step 1: Heavy checks** → all pass (server's `cargo test` for the seed change too).
- [ ] **Step 2: Board:** flash, `monitor 60`, memory floor. 👉 Owner: pick the music player and play from MUSIC; add
  the workout music trigger and run it from the session; pick the notify action. Server stopped
  (`docker compose -f server/compose.yaml stop workoutd`): music, triggers and the screen still work (D3); start it
  again.
- [ ] **Step 3: Commit** `docs: music and triggers, plan 6c done`.

---

# Plan 6d: real-time sync

Branch `plan-6d-realtime`. Needs 6a Tasks 2 and 5 on `main` (the WebSocket port and adapter); independent of 6b and 6c.

Plan 5b (`docs/superpowers/plans/2026-12-25-web-session.md`, spec "Order with plan 6d") goes first and takes over
6d-1 (5b Task 1), 6d-3 widened (5b Task 2: also a session's `variant` and a set's `hidden`, and repeated writes) and
6d-7's server clock (5b Task 4). Skip those here once 5b is on `main`; 6d-7 keeps the stream, which replaces 5b's 15 s
session-page refresh.

## Review Focus (6d)

- A slow or stalled client must not grow memory on the server → Task 6d-2 `stalled client gets only the latest`
  (a client that reads nothing while 1000 commits happen, then reads: one message with the newest number).
- A revoked device's open stream must close and the device must go NOT PAIRED → Task 6d-2 `revoke closes 4401`,
  Task 6d-5 `4401 stops the channel and syncs`.
- A cross-site page must not open the stream with the owner's cookie → Task 6d-2 `foreign origin is refused`.
- A clock source lower in the order must not drag the clock back and forth against the server's → Task 6d-4
  `sntp within 3 h of server time is ignored`.
- A `+1 MIN` from the phone during a rest must move the board's countdown, and an old pulled session must not undo a
  newer local `+1 MIN` → Task 6d-6 `pulled rest end moves the countdown`, `older rest loses by R9`.

### Task 6d-1: Server time on every reply

Taken over by plan 5b Task 1.

**Files:**
- Modify: `server/src/api/mod.rs` (a `map_response` layer adding `X-Server-Time-Ms` from `AppState`'s `Clock`), `protocol/README.md` (Conventions: the header)
- Test: `server/tests/health.rs`

- [ ] **Step 1: Write** `server_time_header_on_every_reply`: with the fixed test clock at 1797872520000, `GET
  /api/v1/health`, a 404 and a 401 each carry `x-server-time-ms: 1797872520000`.
- [ ] **Step 2: Run** `cargo test --locked server_time_header` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(server): server time on every reply`.

### Task 6d-2: The changes channel on the server

**Files:**
- Modify: `server/Cargo.toml` (axum feature `ws`; dev-dependency `tokio-tungstenite`), `server/src/store/mod.rs` (a `tokio::sync::watch::Sender<i64>` of the newest `change_no`, sent after every commit that bumped it: sync batches, web writes, seed), `server/src/store/devices.rs` + `server/src/api/accounts.rs` (revocation and session ends notify the hub)
- Create: `server/src/api/stream.rs` (route `GET /api/v1/stream`), `server/src/stream_hub.rs` (open streams by device id and by web session, the 64 cap, closing with 4401)
- Modify: `protocol/README.md` (endpoint row and a "Changes channel" section from the spec), `ARCHITECTURE.md` (modules)
- Test: `server/tests/stream.rs`

**Interfaces:**
- Produces: `pub struct StreamHub { pub fn close_device(&self, device_id: i64); pub fn close_session(&self, session_hash: &str); }`;
  `Store::subscribe_changes(&self) -> tokio::sync::watch::Receiver<i64>`; message
  `{"type":"changes","change_no":N,"server_time_ms":T}`.

- [ ] **Step 1: Write** `stream.rs` (each over a real listener with `tokio-tungstenite`): `device_stream_says_changes`
  (bearer token; first message has the current `change_no`; a `/sync` push → a message with the new number within 1 s);
  `web_stream_with_cookie` (`Origin` = own host); `foreign origin is refused` (403 `bad_origin`); `bad token is 401`;
  `revoke closes 4401`; `logout closes the web stream 4401` (also a password change from another session and the
  account's removal); `stalled client gets only the latest`; `silent client closed after 75 s` (paused tokio time);
  `65th stream is busy` (503); `text over 1 KiB closes 1009`.
- [ ] **Step 2: Run** `cargo test --locked --test stream` → FAIL.
- [ ] **Step 3: Implement** (per connection: one task selecting on the watch receiver, a 30 s ping interval and the
  socket; at most one message per 200 ms).
- [ ] **Step 4: Run** → PASS; `cargo clippy --locked --all-targets -- -D warnings`.
- [ ] **Step 5: Commit** `feat(server): the changes channel`.

### Task 6d-3: The rest end in the session record (protocol and server)

Taken over and widened by plan 5b Task 2.

**Files:**
- Modify: `protocol/README.md` (`session` gains optional `rest` `{"set_id","ends_at_ms"}`; the web-write rule), `protocol/fixtures/records/session.json` (a second fixture `session-rest.json`), `server/src/store/records.rs` (`logged_record_kept`: a stored session may change `data.rest` and `hidden` only)
- Test: `server/tests/web_records.rs`

- [ ] **Step 1: Write**: `web_write_may_move_rest_end` (stored session; write with the same data plus `rest` → stored);
  `web_write_may_not_change_session_day` (`day` changed → 422 `logged_record`), existing set rule unchanged.
- [ ] **Step 2: Run** `cargo test --locked --test web_records` → FAIL; implement (compare the two `data` objects
  with `rest` removed from both); → PASS.
- [ ] **Step 3: Commit** `feat(protocol): the rest end in the session record`.

### Task 6d-4: The device clock takes the server's time first

**Files:**
- Modify: `firmware/components/shared/include/shared/port/http_client.h` (`HttpResponse::server_time_ms`, `std::optional<int64_t>`), `firmware/components/shared/src/adapter/esp_http_client.cpp` (read `X-Server-Time-Ms`), `firmware/components/local_time/include/local_time/service/clock_service.h` + `.cpp`, `firmware/components/sync/src/service/sync_service.cpp` (hand each reply's time on), `firmware/tests/host/fakes/fake_http_client.h`
- Test: `firmware/tests/host/local_time/clock_service_test.cpp`, `firmware/tests/host/sync/sync_service_test.cpp`

**Interfaces:**
- Produces: `ClockSetBy::workout_server`; `void ClockService::apply_workout_server_time(int64_t unix_ms, int64_t
  round_trip_ms)`; `std::function<void(int64_t unix_ms, int64_t round_trip_ms)> SyncService::on_server_time`.
  Rule: a source sets the clock when unknown, or at least 1000 ms off and no higher source (order: workout server,
  SNTP, date header) set it in the last 3 h.

- [ ] **Step 1: Write**: `server time sets an unknown clock` (+ half the round trip); `sntp within 3 h of server time
  is ignored`; `sntp after 3 h without the server sets it`; `date header never beats sntp or server within 3 h`;
  a sync reply with `server_time_ms` → `on_server_time` called once.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*clock_service*' -tc='*sync_service*'` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(local_time): the server's time first`.

### Task 6d-5: The changes channel on the device

**Files:**
- Create: `firmware/components/sync/include/sync/service/changes_channel.h`, `src/service/changes_channel.cpp`, `include/sync/model/changes_message.h`, `src/model/changes_message.cpp`
- Modify: `firmware/components/sync/include/sync/service/sync_service.h` + `.cpp` (`void note_server_changes(int64_t change_no)`: above the pull cursor → `sync_now()`, or one more pull when the running cycle ends; at or below → nothing), `firmware/main/app_main.cpp` (a second `shared::EspWsClient`), `firmware/components/app/src/ui/start_app.cpp` (start it with sync; never in a safe start)
- Test: `firmware/tests/host/sync/changes_channel_test.cpp`

**Interfaces:**
- Consumes: `shared::WsClient` (6a-2), `SyncService`, `ClockService`.
- Produces: `struct ChangesMessage { int64_t change_no; int64_t server_time_ms; }`,
  `std::optional<ChangesMessage> parse_changes_message(std::string_view)`;
  `struct ChannelTarget { std::string url; std::string token; };` (`ws://<server address>/api/v1/stream`, the device
  token; nullopt while not paired);
  `ChangesChannel(shared::WsClient&, SyncService&, shared::Scheduler&, std::function<std::optional<ChannelTarget>()> get_target)`
  with `start()`, `set_link_up(bool)`, `on_paired()`, `std::function<void(int64_t, int64_t)> on_server_time`;
  delays `{1000, 2000, 4000, 8000, 16000, 30000}`, link up → 1000 ms.

- [ ] **Step 1: Write** (`changes_channel_test.cpp` with a fake sync double, and in `sync_service_test.cpp`
  `note_server_changes`: above the cursor → a cycle; during a cycle → one more pull after it; at or below → nothing):
  open with the token as bearer; a `changes` → `note_server_changes(N)` and `on_server_time`; a broken message → ignored and logged as
  `changes channel: bad message`; `4401 stops the channel and syncs` (no reconnect until `on_paired`, one `sync_now`);
  upgrade refused 401 → the same; a drop → reconnect after 1000, then 2000 ms; link back → 1000 ms; not paired → never
  started.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*changes*' -tc='*sync_service*'` → FAIL; implement; → PASS.
- [ ] **Step 3: Build:** `firmware/tools/device.sh build`.
- [ ] **Step 4: Commit** `feat(sync): the changes channel`.

### Task 6d-6: The synced rest end on the device

**Files:**
- Modify: `firmware/components/session/include/session/model/rest_timer.h` + `src/model/rest_timer.cpp` (`RestView get_rest(int64_t ends_at_ms, int32_t total_s, int64_t now_ms)`; `int64_t get_rest_end_ms(const SessionRest&, const LoggedSet& last, int32_t rest_s)`), the session record codec (`rest`), `firmware/components/app/src/ui/session_controller.{h,cpp}` (`+1 MIN` writes the session record; NVS `rest_extra` no longer read or written), `docs/features/session.md`
- Test: `firmware/tests/host/session/rest_timer_test.cpp`, `firmware/tests/host/app/session_controller_test.cpp`

**Interfaces:**
- Produces: `struct SessionRest { journal::RecordId set_id; int64_t ends_at_ms; };` in the session record model
  (`std::optional<SessionRest> rest`).

- [ ] **Step 1: Write**: no `rest` → end = set time + rest; `rest` naming another set → ignored; `+1 MIN` → one
  session record version with `ends_at_ms` = old end + 60000; `pulled rest end moves the countdown` (a pulled session
  version with a later end → the readout grows by 60 s on the next tick); `older rest loses by R9` (a pulled version
  with an older `changed_at_ms` than the local `+1 MIN` → the local end stays).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh -tc='*rest*' -tc='*session_controller*'` → FAIL; implement; → PASS;
  `firmware/tools/sim.sh shot 'session*'` → 0 failed.
- [ ] **Step 3: Commit** `feat(session): the rest end synced with the session`.

### Task 6d-7: The web app's channel and server clock

The server clock (`serverClock.ts`, the client reading the header) is plan 5b Task 4; this task keeps the stream.

**Files:**
- Create: `server/web/src/api/stream.ts`, `server/web/src/model/serverClock.ts`
- Modify: `server/web/src/api/client.ts` (every reply's `X-Server-Time-Ms` to `serverClock`), `server/web/src/model/replica.ts` (`getCursor(): number`), `server/web/src/model/ReplicaProvider.tsx` (open the stream while logged in; `changes` above the cursor → `replica.refresh()`)
- Test: `server/web/src/api/stream.test.ts`, `server/web/src/model/serverClock.test.ts`, `server/web/src/model/ReplicaProvider.test.tsx`

**Interfaces:**
- Produces: `export function openChangesStream(onChanges: (m: {changeNo: number; serverTimeMs: number}) => void): () => void`
  (reconnect 1, 2, 4, 8, 16, 30 s; returns close); `export function noteServerTime(serverMs: number, sentAt: number, receivedAt: number): void`;
  `export function serverNow(): number` (median of the last 5 offsets; `Date.now()` before any sample).

- [ ] **Step 1: Write**: a fake `WebSocket` sends `changes` 12 with the replica at 10 → one `refresh`; at 10 → none;
  close → reopen after 1000 ms (fake timers); `serverNow()` with samples offsets 100, 120, 5000, 110, 115 → `Date.now()
  + 115`; logout closes the stream.
- [ ] **Step 2: Run** `npx vitest run src/api/stream.test.ts src/model/serverClock.test.ts src/model/ReplicaProvider.test.tsx`
  (in `server/web`) → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(web): the changes channel and the server clock`.

### Task 6d-8: Checkpoint

**Files:** Modify `server/tools/smoke.sh` (open the stream with `websocat` if present, else skip that step with a note;
read one `changes`), `docs/features/sync.md` ("The changes channel", "Server time"), `docs/features/web-app.md`,
`docs/RESUME.md`.

- [ ] **Step 1: Heavy checks** (firmware, server, web, smoke through the queue) → all pass.
- [ ] **Step 2: Real server** on the new image (`server/tools/docker-build.sh` on a clean main after the merge,
  `docker compose -f server/compose.yaml up -d`); board flashed; `monitor 60`: `changes channel: open`, memory floor.
- [ ] **Step 3: Proof:** rename Routine A in the web app → the board shows it within 5 s (watch with `device.sh
  run`); rename it back. Stop the server: the board logs a set (it reads `1 WAITING`), the rest timer runs; start the
  server: `SYNCED` within 60 s.
- [ ] **Step 4: Commit** `docs: real-time sync, plan 6d done`.

---

# Plan 6e: the web app's Home Assistant through the server (separable)

Branch `plan-6e-web-ha`, after 6c Task 1 and 6d. Dropping this plan removes `server/src/ha/`, `api/ha.rs` and the web
section; nothing else depends on it.

## Review Focus (6e)

- A Home Assistant behind a proxy answering the refresh with a 403 page must not log the server out → Task 6e-3
  `proxy 403 keeps the session`.
- The tokens must never reach a log line, an error body or a backup → Task 6e-1 `session file not in backup`, Task 6e-2
  `no token in logs or errors` (captures `tracing`/stderr output during a login and a refresh).
- A media command or trigger must never become an arbitrary service call → Task 6e-4 `light.turn_on is not allowed`,
  `device token is refused`.
- The owner's Home Assistant URL as `homeassistant.local` inside Docker must give a clear answer, not a hang → Task 6e-2
  `unresolvable host is ha_unreachable within 10 s`.
- A web page left open over a Home Assistant restart must come back live → Task 6e-3 `reconnect resubscribes` and
  Task 6e-7 `media bar returns after ha_status connected`.

### Task 6e-1: URL, secrets and the session file

**Owner, 2026-12-27 (binding):** "Can i place the login in an env for now?" … "my login is local only anyway so no
worries, so i use login details as normal". The server also takes its Home Assistant login from the git-ignored
`server/.env` (made, mode 0600, the owner fills it in): `WORKOUTD_HA_URL`, `WORKOUTD_HA_USERNAME`,
`WORKOUTD_HA_PASSWORD`; `compose.yaml` reads it with an optional `env_file`. With all three set and no valid session
file, the server runs the same login flow as the web login (6e-2) with them and writes the session file; refresh as
usual. A two-factor step or a refused login shows on Settings → HOME ASSISTANT ("the server's login was refused"),
never retried in a loop. While the env login is set, Settings shows "from the server's settings" and no log out. The
password is a `Secret`: never logged, never sent to the browser, never in a backup or an error body. Tests: env read,
login with a fake Home Assistant, precedence, `Debug` = `***`, the password absent from logs and API replies.

**Files:**
- Modify: `server/Cargo.toml` (`reqwest` no default features + `rustls-tls`, `json`; `tokio-tungstenite` with `rustls-tls-webpki-roots`), run `server/tools/vendor.sh`
- Create: `server/src/ha/{mod.rs,url.rs,secret.rs,session_file.rs}`
- Test: `server/tests/ha_session_file.rs`

**Interfaces:**
- Produces: `pub fn normalize_ha_url(input: &str) -> Result<String, HaUrlError>`; `pub struct Secret(String)` (`expose(&self) -> &str`; `Debug`/`Display` = `***`);
  `pub struct HaSessionFile { url: String, username: String, access_token: Secret, refresh_token: Secret, expires_at_ms: i64 }`,
  `pub fn read(data_dir: &Path) -> Result<Option<HaSessionFile>, StoreError>`, `pub fn write(data_dir: &Path, s: &HaSessionFile) -> Result<(), StoreError>`,
  `pub fn erase(data_dir: &Path) -> Result<(), StoreError>`; file `<data>/home-assistant.json`, 0600.

- [ ] **Step 1: Write**: `normalize_ha_url("192.168.1.20") == "http://192.168.1.20:8123"`, `"https://ha.example/" →
  "https://ha.example"`, `"ftp://x"` → error; `format!("{:?}", Secret::from("abc")) == "***"`; write then read round
  trip, mode 0600; `session file not in backup` (run the daily backup: the backup folder holds no `home-assistant`
  file and the copied database has no token string).
- [ ] **Step 2: Run** `cargo test --locked --test ha_session_file` → FAIL; implement (reuse the store's permission
  helpers; temp file + `sync_all` + rename); → PASS.
- [ ] **Step 3: Commit** `feat(server): Home Assistant URL, secrets and session file`.

### Task 6e-2: Login flow and the login API, with a fake Home Assistant

**Files:**
- Create: `server/src/ha/login.rs`, `server/src/api/ha.rs` (`GET /api/v1/ha`, `POST /api/v1/ha/login`, `POST /api/v1/ha/login/code`, `DELETE /api/v1/ha/session`), `server/tests/common/fake_ha.rs` (an axum app: `/auth/login_flow`, `/auth/login_flow/{id}`, `/auth/token`, `/auth/revoke`, `/api/websocket`, `/api/states`, `/api/services`, scripted per test)
- Modify: `protocol/README.md` (the endpoints), `server/src/api/mod.rs`
- Test: `server/tests/ha_login.rs`

**Interfaces:**
- Produces: `pub enum LoginResult { LoggedIn, TwoFactor }`; errors as the spec's table (`bad_url`, `wrong_login`,
  `user_not_allowed`, `ha_unreachable`, `tls_untrusted`, `ha_refused`, `login_running`, `wrong_code`,
  `login_expired`); client id `http://sibyl-workoutd.local/`; every Home Assistant request 10 s timeout.

- [ ] **Step 1: Write** against `fake_ha`: login without two-factor → `logged_in` and the file written; with two-factor
  → `two_factor`, a wrong code → 401 `wrong_code`, the right one → `logged_in`; `invalid_auth` → 401 `wrong_login`;
  a code after 5 min (paused time) → 410; a second login while one waits for its code → 409 `login_running`; `unresolvable host is ha_unreachable within 10 s`
  (`http://nohost.invalid:8123`); logout → `/auth/revoke` called, file gone; `no token in logs or errors` (capture the
  server's log output and every reply body: no fake token); a device token on these routes → 401.
- [ ] **Step 2: Run** `cargo test --locked --test ha_login` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(server): Home Assistant login for the web app`.

### Task 6e-3: The connection task

**Files:**
- Create: `server/src/ha/{client.rs,ws.rs,entities.rs}`; Modify: `server/src/main.rs` (start the task when a session file exists or after a login), `server/src/api/mod.rs` (`AppState` holds its handle)
- Test: `server/tests/ha_client.rs`

**Interfaces:**
- Produces: `pub struct HaHandle { pub fn status(&self) -> HaStatus; pub fn subscribe(&self) -> tokio::sync::broadcast::Receiver<HaEvent>; pub async fn call(&self, call: ServiceCall) -> Result<(), HaCallError>; pub async fn fetch_states(&self) -> Result<Vec<EntityStateJson>, HaCallError>; }`;
  `pub enum HaEvent { Status(HaStatus), State { entity_id: String, state: String, attributes: serde_json::Value } }`;
  `pub struct ServiceCall { pub domain: String, pub service: String, pub entity_id: String, pub data: serde_json::Value }`;
  `pub struct EntityStateJson { pub entity_id: String, pub state: String, pub attributes: serde_json::Value }`;
  `pub enum HaStatus { LoggedOut, Connecting, Connected, Unreachable }` (serialized snake case);
  watched set = the `ha_settings` record's `media_player`, re-read on every store change (`Store::subscribe_changes`).

- [ ] **Step 1: Write** against `fake_ha` with paused time: auth then `subscribe_entities` with exactly the media
  player id; a state change → one `HaEvent::State` with trimmed attributes; the same state again → none; refresh at
  expiry − 60 s; a 401 on REST → one refresh then retry; `proxy 403 keeps the session` (refresh answers 403 HTML →
  file kept, `unreachable`, retry after backoff); `invalid_grant` → file erased, `logged_out`; `auth_invalid` twice →
  backoff 1 s, 2 s; `reconnect resubscribes` (drop the socket → reconnect after 1 s → the subscription again); ping
  every 30 s, no pong in 10 s → reconnect; the record's media player changes → unsubscribe, subscribe the new one.
- [ ] **Step 2: Run** `cargo test --locked --test ha_client` → FAIL; implement (one tokio task owns the socket and the
  session; callers talk to it over an mpsc; one refresh at a time by construction); → PASS.
- [ ] **Step 3: Commit** `feat(server): Home Assistant connection task`.

### Task 6e-4: Options, actions and live state on the channel

**Files:**
- Create: `server/src/ha/{actions.rs,options.rs}`; Modify: `server/src/api/ha.rs` (`GET /api/v1/ha/options`, `POST /api/v1/ha/actions`), `server/src/api/stream.rs` (web clients also get `ha_status` and `ha_state`), `protocol/README.md`
- Test: `server/tests/ha_api.rs`

**Interfaces:**
- Produces: `#[serde(tag = "action", rename_all = "snake_case")] pub enum WebAction { Media { entity_id: String, command: MediaCommand, volume_pct: Option<u8> }, Trigger { entity_id: String } }`;
  `pub enum OptionKind { MediaPlayer, Light, Presence, Action, Notify }`; `pub struct OptionJson { entity_id, name, state }`;
  `pub fn to_service_call(action: &WebAction) -> Result<ServiceCall, ActionError>` (the spec's allowlist);
  `pub fn filter_options(states: &[EntityStateJson], kind: OptionKind) -> Vec<OptionJson>` (presence: binary sensors
  of class occupancy, presence, motion; action: script, scene, automation, button, input_button); notify from
  `/api/services`.

- [ ] **Step 1: Write**: `{"action":"media","entity_id":"media_player.lr","command":"volume","volume_pct":45}` →
  `media_player.volume_set` with `volume_level` 0.45; `{"action":"trigger","entity_id":"script.workout"}` →
  `script.turn_on`; `light.turn_on is not allowed` (`{"action":"trigger","entity_id":"light.x"}` → 422
  `not_allowed`); `device token is refused` (401); options `presence` from a fixture of 5 states → 2; logged out → 409
  `ha_logged_out`; a web stream gets `ha_state` after a fake state change, a device stream never does.
- [ ] **Step 2: Run** `cargo test --locked --test ha_api` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(server): Home Assistant options, actions and live state for the web app`.

### Task 6e-5: Mockups for the web Home Assistant section and the media bar

**Files:** Modify `docs/mockups/project/{WebSettings,WebSettingsPhone,WebDashboard,WebDashboardPhone}.dc.html` (the
login block: status, URL, user name, password, LOG IN, two-factor, LOG OUT; the media bar with trigger buttons on the
Dashboard under NEXT, per the spec's pick 2, provisional, controller's pick 2026-12-25, owner to confirm).

- [ ] **Step 1: Draw**; **Step 2: review** with `caw-ux-review`, fix; **Step 3: commit** `docs(mockups): web Home Assistant`.

### Task 6e-6: Web Settings → HOME ASSISTANT

**Files:**
- Create: `server/web/src/api/ha.ts`, `server/web/src/model/haSettings.ts`, `server/web/src/app/pages/settings/HomeAssistantSection.tsx` (+ test), `TriggerButtonsEditor.tsx` (+ test)
- Modify: `server/web/src/app/copy.ts`, `server/web/src/api/types.ts`, the Settings page

**Interfaces:**
- Produces: `haApi = { status(), login(url, username, password), sendCode(code), logout(), options(kind, refresh?), act(action) }`;
  `readHaSettings(snapshot) -> HaSettings`, `writeHaSettings(snapshot, change) -> WebWrite` (keeps unknown keys),
  `readTriggers(snapshot) -> TriggerButton[]`.

- [ ] **Step 1: Write** component tests with a fake `haApi`: logged out shows the form; `two_factor` shows TWO-FACTOR
  CODE; `wrong_login` shows the copy line; picking a media player saves one `ha_settings` write with the others kept;
  logged out, a picker shows the stored name and the "log in first" line; adding a trigger writes a `trigger` record;
  WORKOUT MUSIC on one clears it on the other in the same batch.
- [ ] **Step 2: Run** `npx vitest run src/app/pages/settings` → FAIL; implement with `Sb` components only; → PASS;
  `npm run check`.
- [ ] **Step 3: Commit** `feat(web): Home Assistant settings`.

### Task 6e-7: The web media bar and trigger buttons

Plan 5b ruling WS22: the media bar goes on the session page (`WebSession.dc.html`'s `music` slot), not the Dashboard.

**Owner, 2026-12-27 (binding; replaces WS22's placement):** where the media bar sits depends on the width.
- **Phone, during a workout:** the bottom tab bar is replaced by the media bar (as on the board's session screen).
  The session page's back button becomes a chevron only (no word; its tap area stays at least 44 × 44 px, with an
  accessible label from `copy.ts`) and takes you to HOME (the Dashboard). Outside a workout the phone keeps its tab bar.
- **Tablet:** the media bar sits above the tab bar, so both show at once (orchestrator's ruling: during a workout,
  as on the phone; outside one, the tab bar alone).
- **Desktop:** the media bar is always shown at the bottom of the window, in and out of a workout.
- No media player chosen or Home Assistant unreachable: the bar shows its off notice in the same place (phone: the
  tab bar comes back if there is no player chosen at all). Mockup the three widths first (6e-5) and run caw-ux-review.
Files: the bar lives in the app shell (the layout that owns the tab bar), not in `pages/dashboard/MusicPanel.tsx`;
tests cover each width, the chevron's size and label, and back → HOME.

**Files:**
- Create: `server/web/src/ds/components/SbMediaBar/` (component, css, examples, test), `server/web/src/app/pages/dashboard/MusicPanel.tsx` (+ test), `server/web/src/model/useHaLive.ts` (+ test)

**Interfaces:**
- Produces: `useHaLive(): {status: HaStatus; player: MediaState | null}` from the changes channel's `ha_status` and
  `ha_state` (6d-7's `openChangesStream` gains an `onHa` callback); `SbMediaBar` props `{title, artist, isPlaying,
  positionS, durationS, volumePct, isAvailable, onPrevious, onPlayPause, onNext, onVolume}`.

- [ ] **Step 1: Write**: an `ha_state` playing "Midnight City" → the bar shows it; play/pause → `haApi.act` with
  `play_pause`; `media bar returns after ha_status connected` (unreachable → off notice; connected → live); a trigger
  button tap → `act({action:"trigger"})`, a 503 → the "not run" line; no media player chosen → the panel says so.
- [ ] **Step 2: Run** `npx vitest run src/ds/components/SbMediaBar src/app/pages/dashboard src/model/useHaLive.test.ts`
  → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(web): media bar and trigger buttons`.

### Task 6e-8: Checkpoint

**Files:** Create `docs/features/web-home-assistant.md`; Modify `server/README.md` (the session file, logout, the
`.local` note), `server/web/CHANGELOG.md`, `docs/RESUME.md`.

- [ ] **Step 1: Heavy checks** (server, web incl. `npm run e2e` with Home Assistant logged out, smoke) → all pass.
- [ ] **Step 2:** new image, real server restarted. 👉 Owner: in the web app, Settings → HOME ASSISTANT, log in with
  the IP address URL (two-factor if set); pick the media player; play/pause from the Dashboard; run the workout music
  trigger; log out. Then `docker compose -f server/compose.yaml logs workoutd | grep -i -E 'token|password'` → nothing.
- [ ] **Step 3: Commit** `docs: web Home Assistant, plan 6e done`.
