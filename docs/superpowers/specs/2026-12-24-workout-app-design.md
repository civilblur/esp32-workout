# Workout display: design (draft)

Status: **draft for the owner's review**, 2026-12-24. Nothing is built yet. What to build is in
`docs/REQUIREMENTS.md`; open questions there (Q1–Q9) can change this design. Calls marked *(my call)* are proposals
the owner can overrule.

## Intent

The owner trains about twice a week with free-form routines (their Routine A / B plan with A1/A2 and B1/B2 variants).
They want a device at home that holds those routines, logs what was done, suggests the next routine from what was
trained, and nudges when it has been too long. The history must never be lost and should become graphs. The same
screen doubles as a calm Home Assistant panel: music controls, and a screen that follows the room's light.

## Goals, non-goals, anti-goals

- **Goals:** log sets fast with minimal taps; correct suggestion; no data loss; graphs; screen behaviour copied from
  esp32-music-display; elegant Psycho-Pass-like look in dark and light mode.
- **Non-goals:** cloud access, separate training data per person (several logins to the same data are fine), nutrition or cardio tracking, a phone app.
- **Anti-goals:** a sync that can lose or duplicate sets; a heavy server stack (databases, queues, many containers);
  a screen that lights up a dark room at night.

## Monorepo layout

| Folder | What |
| --- | --- |
| `firmware/` | The ESP-IDF project (ESP-IDF 5.5, C++23, LVGL 9.2), structured like esp32-commute-simple: `components/<slice>/`, `main/`, `sim/`, `tests/host/`, `tools/` |
| `server/` | The sync server and graphs page, one Docker container |
| `protocol/` | The sync API contract and its JSON fixtures, shared by the firmware's host tests and the server's tests, so both sides test against the same examples |
| `docs/` | Requirements, glossary, design language, foundations (copied), feature docs, specs and plans |

## Sync

### Approaches considered

| Approach | Trade-off | Verdict |
| --- | --- | --- |
| **WebDAV** (device uploads files) | Simple server, but files have no queries: graphs mean parsing files; no per-record confirmation, so "never lose, never duplicate" is on the device; two writers conflict on whole files | No |
| **MQTT into Home Assistant** | No new server, but Home Assistant's recorder is not a training database (purged after 10 days by default, no per-set structure) | No (Home Assistant may still *show* a few numbers, below) |
| **Small HTTP JSON API + SQLite, one container** | One small service to write; real queries for graphs; per-record confirmation makes sync safe | **Recommended** |

### How it works

Revised 2026-12-24 after an independent review (data-loss risks fixed; version counter and compaction dropped).

- **Journal on the device:** every exercise, routine, session and set is a record: random 128-bit id, kind, data,
  change time (with an "approximate" flag, below), writer id, and a journal sequence number that only goes up.
  Stored on a LittleFS partition (the registry component `joltwallet/littlefs`; ESP-IDF 5.5 has none built in),
  append-only, one file per month. Each logged set is written and flushed before the screen confirms it.
- **Never auto-format the journal partition** (`format_if_mount_failed` off): a mount failure shows an error and
  keeps the data for recovery. The **writer id is stored inside the journal** and made new whenever a journal is
  created, so a fresh journal can never inherit an old acknowledged number.
- **Outbox:** records with a sequence number above the acknowledged one (stored in the journal next to the writer
  id). The device sends them in batches (`POST /api/v1/sync`). The server stores each record in one SQLite
  transaction and replies with the **highest sequence number of this batch** it handled, for each record either
  stored or lost the comparison below (both count as handled, so a losing record isn't resent forever). Only then
  does the device move the acknowledged number. A lost reply means the batch is sent again; the server's comparison
  makes that harmless.
- **Which change wins (owner, Y5: the later change):** per record id, the later change time wins; a tie goes to the
  higher writer id. No version counter. The server and the device apply the same rule.
- **Time:** the board has no real-time clock. Sources in order (owner, 2026-12-25, REQUIREMENTS Y13; was Home
  Assistant's `Date` header, then SNTP): the server's time (`X-Server-Time-Ms` on every reply), SNTP, Home
  Assistant's HTTP `Date` header. Before either, a record takes the last known wall time
  (saved in NVS, `docs/foundations/time.md`) plus uptime, flagged **approximate**; it syncs like any other and is
  never held back, so one record can't block the outbox. An approximate time loses to an exact one in a tie.
- **Pull (two-way, owner 2026-12-24):** the server gives every stored change a **server change number** that only
  goes up, bumped only when a row really changes. The device asks `GET /api/v1/changes?since=<number>` after each
  push, applies each record with the same comparison, and saves the new number. Pulled records are stored as
  "from the server": they get no device sequence number and never enter the outbox, so nothing echoes back.
- **Deletes:** a delete is a hidden flag on the record (its change time decides as usual); nothing is removed.
  A hidden session hides its sets; a hidden exercise or routine leaves history and graphs intact (shown as
  archived). A set logged later than its session's delete un-hides the session, so an offline set is never lost.
- **Seed data:** the owner's Routines A and B (`docs/OWNER-ROUTINE.md`) ship with **fixed ids** in both the
  firmware and the server, so a device set up before the server and the server create the same records.
- **Space:** ~150–200 bytes per set as JSON; at ~2,600 sets a year a 4 MB partition lasts about 10 years. When it
  nearly fills, the device drops its oldest **acknowledged** month (the server has it); unacknowledged records are
  never dropped. Warn at 80 % if the outbox itself is that large.
- **Auth and pairing:** the web app shows a short pairing code (6 digits, 10 min); the owner types it on the device,
  which trades it for a device token (stored in NVS, never logged). HTTP on the LAN; HTTPS optional later. The
  server is found by mDNS `_workout._tcp`, or its address is typed.
- **When:** after every finished session, on boot, and every 15 min while there is an outbox.
- **Home Assistant lists** (for the web app's pickers) are not journal records: the device sends them with a plain
  `PUT /api/v1/ha-options`, and the server keeps only the latest.

## Server

- **Rust** (owner, 2026-12-24): axum (HTTP), serde (JSON), rusqlite with SQLite bundled; one static binary (musl) in a
  ~10 MB image, a few MB of RAM, data in one SQLite file on a Docker volume. Reasons: memory safe for a network
  service, light as the owner asked. The firmware's C++ isn't shared: the server only stores records, answers sync and
  runs the graph queries; the suggestion and reminders live on the device. `protocol/fixtures/` keeps both sides in
  step.
- **Web app (owner, 2026-12-24):** the full interface (edit exercises, routines, weight plates, settings; graphs); the
  device is the simplified one. Served by the same binary: a **React + TypeScript** app (owner, 2026-12-24; Vite build, embedded with `rust-embed`), built as a design system with the `new-component-framework` skill (see "Web app framework" below),
  the same design language as the device, dark and light *(my call: the stack)*. Plain HTTP on the LAN at first;
  built PWA-ready (manifest, service worker), so putting HTTPS in front later (a reverse proxy) makes it installable
  without changes.
- Layout: one Cargo crate `workoutd`: `src/main.rs`, `src/api/` (HTTP handlers), `src/store/` (SQLite; migrations in
  `server/migrations/`), `src/stats/` (the graph queries), `web/` (the page), `Dockerfile`, `compose.yaml`.
- Backup: the SQLite file; a nightly copy into the volume *(my call)*.

## Firmware slices

Copied (read only) from the sibling repos and adapted, or new:

| Slice | What | From |
| --- | --- | --- |
| `board` | Panel, touch, backlight | esp32-commute-simple (same board) |
| `shared` | Errors (`Result<T>`), main loop, NVS store, HTTP client, backoff | esp32-commute-simple |
| `ui_kit` | Widgets, fonts, colours, the dark/light themes | esp32-commute-simple, restyled |
| `copy` | The copy table: every word on a screen | esp32-commute-simple |
| `network` | Wi-Fi | esp32-commute-simple |
| `calendar` | Date helpers (`Date`, day arithmetic); the lunar and festival code is not copied | esp32-commute-simple |
| `local_time` | SNTP, time zone | esp32-commute-simple |
| `logbook` | The event log (diagnostics) | esp32-commute-simple |
| `home_assistant` | Login flow, tokens, WebSocket, entity watch, actions, mDNS, entity picker | esp32-music-display |
| `display` | Brightness, screen timeout, auto-dim, sleep schedule, presence, light follow | esp32-music-display `screen_schedule` + new light follow |
| `media` | Music controls for a media player | esp32-music-display `player`, slimmed |
| `trigger` | Trigger buttons, incl. workout music | esp32-music-display `trigger` |
| `exercises` | Exercise definitions, muscle groups, the synergistic and antagonistic muscle group pairs | new |
| `routines` | Routines, types, variants, rotation | new |
| `session` | Doing a routine, logging sets, rest timer, dumbbell view | new |
| `history` | Done sessions, weekly target, the heat map, last/best per exercise, graph points cache | new |
| `suggestion` | Next routine and its reason | new |
| `reminder` | Days since last session, reminder and heads-up | new |
| `journal` | The durable record store (LittleFS) | new |
| `sync` | Outbox, server client, sync state | new |
| `settings`, `setup` | Settings pages, first-run setup | esp32-commute-simple, adapted |
| `app`, `app_shell` | Wiring of screens and the shared screen frame | esp32-commute-simple, adapted |
| `demo` | Fake providers for the simulator and tests | new |

Rules as in the sibling repos (`docs/foundations/architecture.md`): pure `model/`, `port/`, `service/`; one main
loop; `shared::Result<T>`; host tests for rules; the simulator for screens.

Partition table *(my call)*: the commute table (two 5 MB app slots, coredump, 1 MB event log) with the art partition
shrunk from 4.75 MB to 0.75 MB to make room for a 4 MB `journal` (LittleFS).

## Graphs

Owner, 2026-12-24: the server computes the data points; the device reads them and plots them.

- `GET /api/v1/graphs/<name>?range=12w` returns a small JSON series (labels and values, at most ~100 points, a few
  hundred bytes). Graphs: training days per week against the target, volume per muscle group per week, weight progression
  per exercise. The training calendar is the heat map widget, not an LVGL chart.
- The device draws them with LVGL's chart widget in its own theme; the web app draws the same series.
- The device keeps the last series it received (NVS or the journal partition) and shows them, with their date, while
  the server is unreachable.
- **Not a server-made image** *(my call)*: a 480×480 image is ~100 KB to download and decode against a few hundred
  bytes, it can't follow dark/light mode or the device's colours, and it can't respond to a tap.

## Dumbbell view

Owner, 2026-12-24: you define your own weight plates; tapping a dumbbell exercise's weight shows how to load one
dumbbell for it. The weight is **per dumbbell** (8 kg = one 8 kg dumbbell, not the total).

- Settings, both user-defined (owner): **weight plates** (weight, how many you own) and **handles** (name, weight, how
  many you own; one marked default). A dumbbell exercise may name its handle, else the default is used. The weight
  includes the handle (owner: 8 kg with a 1 kg handle = 3.5 kg each side). An exercise uses 2 dumbbells unless set
  otherwise *(my call)*.
- Per side: `(weight − handle) / 2`, made from the plates, fewest plates first, heaviest nearest the grip; enough only
  if you own the handles and plates for every dumbbell the exercise uses.
- **Rounded (owner, 2026-12-24):** the handle and plates rarely make the exact weight (a 1.25 kg handle never gives
  exactly 8 kg), so the view picks the nearest weight they can make and shows it: `7.75 kg ≈ 8`. A tie goes to the
  lighter load, and the next heavier one is shown small beside it. The logged weight stays what you entered
  *(my calls)*.
- Drawn as a side view: the handle in the middle, plates as bars whose height grows with their weight, each labelled.
  Small search (a few plate types), done on the device.

## Variants (UX)

Owner, 2026-12-24: variants live inside the routine, if the UX is good. Proposal:

- **Editing (web app, and the device's simple editor):** a routine is a list of exercises; below it a "Variants"
  section with tabs `1`, `2`, `+`. Each tab holds the extra exercises for that variant. No variants → the section is
  just an "Add variant" button, so a simple routine stays simple. Variant names are generated: the routine's short
  name + number (`A1`, `A2`); a short name is optional (default: first letter).
- **Starting a session:** the start card shows `ROUTINE A · A2` with the variant as a small segmented switch
  (`A1 | A2`), preselected by the rotation. One tap overrides it for this session; the rotation continues from what
  was actually done.
- **Position:** the variant block sits at a place in the routine's list (owner's Routine B has B2 after the
  shoulder press and B1 at the end), shown as one row "Variant block" that expands to the chosen variant's
  exercises. Variants are whole blocks of exercises, not substitutions (`docs/OWNER-ROUTINE.md`).
- **During the session:** one flow in list order, the variant's exercises tagged with the variant; no separate
  screens.
- **History:** a session records routine and variant, so the suggestion and Home Assistant can say "A2".

## Carried weight

Owner, 2026-12-24: an exercise keeps its previous weight: 15 kg today, 14 kg tomorrow → it says 14 kg next time.

- The session prefills each set from the last session that had this exercise (any routine), set by set; reps too.
- The exercise's own weight is the value before its first session; routines set sets and reps, not weight.
- Read from the journal on the device (the latest set records per exercise, kept in a small index), so it works
  offline; the web app shows the same value from the server's data.

## Rest timer

Owner, 2026-12-24: each exercise has a rest time; the timer runs by itself after a set is logged.

- Rest time on the exercise (default 90 s *(my call)*), changeable per exercise inside a routine.
- Logging a set starts it. The form shows the countdown (no label) directly above the log button, with a progress
  line and a `+1 MIN` button (owner, 2026-12-24); logging the next set ends it, so there is no skip button.
- The end: the screen wakes (it never sleeps during a session, unless the room is vacant,
  owner 2026-12-26); no flashing. **The device makes no sound**: no
  speaker is connected (owner, 2026-12-24; `docs/HARDWARE.md`, "Speaker").
- **Web app (phone) plays the alarm (owner, 2026-12-24):** one sound, once, when the rest runs out. The owner picks it
  in web Settings → TRAINING → `REST ALARM`: predefined sounds only (Off, Chime, Pulse, Bell, Triple beep; a play
  button to hear it). Stored with the user's settings on the server.
- At the end the readout counts up past the rest in the accent (`+0:08`) and `+1 MIN` goes *(my call; web mockup
  `WebSessionOverPhone`; the device should match, Y11)*.
- Browser limits *(to check when building)*: a page may only play sound after a tap, so the first `LOG SET` tap
  unlocks it; a locked or backgrounded phone may hold the sound back, so the session page keeps the screen awake
  (Screen Wake Lock), which browsers allow only over HTTPS, so away from home the web app should be served over
  Tailscale's HTTPS (`tailscale serve`), not plain HTTP.
- The timer survives a reboot like the session (its end time is stored, not a countdown).

## Home screen: heat map

Owner, 2026-12-24: when not working out the home screen shows a binary heat map; the goal is two lit dots each week.

- Columns are weeks, rows the 7 days, Monday first (owner, 2026-12-24: "seven dots per week, monday starts"); a dot is lit if you trained that day, dim otherwise;
  no shades. Mockup (2026-12-24): the last weeks grouped by month, as many as fit (device HOME: to the right margin, 2026-12-25) (24 px between months). Past training days at half
  strength (owner: "less harsh"): dark mode 50 % white, light mode 78 % black; this week's days in the accent; empty days faint.
- A week with lit dots ≥ the weekly target (default 2) is **fulfilled**: its column gets an accent line under it. The
  current week shows its count (`1 / 2`).
- Below it: the suggestion card (next routine, variant, reason, `START`), and the reminder banner when due.
- Computed on the device from its own journal, so it works without the server.

```
 JUL      AUG       SEP       OCT       NOV       DEC
 · · ● · · ● · · · ● · · ● · · ● · · · ● · · ● ·  ·   M
 ● · · ● · · · ● · · ● · · · ● · · ● · · · · ● ·  ●   T
 · · · · ● · · · · · · ● · · · · ● · · ● · · · ·  ·   W
 … (7 rows)
 ─ ─ ─ ─ ─   ─ ─ ─   ─ ─ ─ ─   ─ ─ ─ ─   ─ ─ ─       ← fulfilled weeks
 NEXT  ROUTINE B · B1   back, legs rested 3 days  [START]
```

## Home Assistant: reminders, stats, triggers

Updated 2026-12-25: `2026-12-25-home-assistant-design.md` replaces this section where they differ (owner
decisions D1–D5 there): the device talks to Home Assistant itself, and the web app goes through the server's own,
separate login, so the server does talk to Home Assistant now, for the web app only; the device no longer sends
`PUT /api/v1/ha-options`.

Owner, 2026-12-24: integrate reminders and some stats, without over-engineering; last workout and its routine matter.

- **Stats** *(my call: the simplest way)*: the device, already logged in to Home Assistant, sets two sensor states
  over Home Assistant's REST API (`POST /api/states/<entity>`) after each session and whenever it reconnects:
  - `sensor.workout_last_session`: state = the session's end time, `device_class: timestamp` (Home Assistant shows
    "2 days ago" itself); attributes: routine, variant.
  - `sensor.workout_week`: state = training days this week; attributes: target, fulfilled.
  - No Home Assistant setup needed. Trade-off: such states vanish when Home Assistant restarts until the device sets
    them again (it does on reconnect), and they can't be renamed in Home Assistant's UI. If that bothers the owner,
    the step up is MQTT discovery (needs an MQTT broker), not now.
- **Picking Home Assistant things (owner, 2026-12-24):** the notify action, media player, reference light, presence
  sensor and trigger buttons are all settings, set on the device or the web app and synced like other records. The
  device lists them from Home Assistant (`/api/states` for entities, `/api/services` for notify actions), as
  esp32-music-display's entity picker does. The server never talks to Home Assistant *(my call)*: the device sends the
  lists it fetched with `PUT /api/v1/ha-options` (latest only, not in the journal), so the web app's pickers show the
  same choices.
- **Reminders:** the notify action you pick (e.g. `notify.mobile_app_<phone>`) gets the reminder and heads-up text.
  Sent by the device; if the device is off, nothing is sent *(accepted for now)*.
- **Trigger buttons** (from esp32-music-display `trigger`): a list you set up, each a label + a Home Assistant script,
  scene, automation or button (e.g. your shuffle script). Any number of buttons; one of them may be marked **workout music** (your script for the Plex
  workout playlist): it sits on the session screen, and optionally runs by itself when a session starts (default
  off).

## Light follow

```
light_pct   = the reference light's brightness (0–100 %), 0 when its state is off
ratio       = min(light_pct / reference_max, 1)           # reference_max e.g. 70 %
screen_pct  = floor + ratio × (ceiling − floor)           # floor, ceiling: the user's brightness range
light off   → screen off  (setting "Screen off when the light is off", default on)
```

- A light group's brightness is the mean of its lights that are on; the group is `off` only when all are off, which
  matches the owner's "turn off the device when I shut all lights at night".
- Changes fade over ~1 s; a touch while the screen is off for this reason wakes it for the screen timeout.
- Combined with the esp32-music-display rules: the sleep schedule and the screen timeout can still turn it off;
  light follow replaces the fixed brightness; auto-dim uses `min(auto-dim level, light follow level)`.
- Home Assistant unreachable or the light `unavailable`: keep the last real value (presence is unknown there instead,
  owner 2026-12-26).

## Suggestion

1. A rotation exists → next routine in the rotation after the last session's; its next variant.
2. Otherwise score each routine: for each primary muscle group of its exercises, hours since that group was last
   trained; a group under 48 h counts against it; the routine with the most rested groups wins; ties go to the
   routine done longest ago.
3. Core: fewer than 2 core sessions this week → prefer a routine with core, or note "add core" (owner: pull or leg
   days).
4. The reason line names the deciding fact ("Back and legs rested 3 days", "Next in rotation", "Core due").

## Reminder

`days = today − date of last session`. Heads-up when `days = X − lead` (lead default 1), reminder when `days ≥ X`.
Shown as a banner on the home screen; wakes the screen only outside the sleep hours; optional Home Assistant
notification (Q7). X defaults to 7 / target rounded down, at least 2 (2 a week → 3 days); the heads-up is sent only when
`X − lead ≥ 1`, and never on a day you trained.

## Settled after the builder check (2026-12-24)

Answers to a fresh reviewer's questions. Marked *(my call)* unless the owner said it.

- **Exercises are weight × reps.** Bodyweight exercises (sit-ups, Russian twists) log reps with weight 0 or optional
  added weight; time-based exercises (planks) are not in the owner's notes and wait until asked *(my call)*.
- **Seed data:** the owner's exercises (with their built-in pictures) and Routine A and B with their variants and
  rotation (`docs/OWNER-ROUTINE.md`), entered on first run of the server so both sides start with them (owner,
  2026-12-24: "the ones I have defined should be available by default"); all of it editable and deletable (E16).
- **A training day:** a day (local midnight to midnight *(my call)*) on which a session with at least one logged set
  started (owner: a session past midnight counts for its start day; sessions end by themselves, REQUIREMENTS S7–S8). The heat map, the weekly target, "fulfilled" and the reminder all count **training days**, as
  the owner put the goal in dots ("two lit dots each week"); two sessions in one day are one dot. Any routine type
  counts *(my call)*. `sensor.workout_week` reports training days this week.
- **History can be corrected** *(my call: a wrong weight must be fixable)*: undo the last set on the device (owner, 2026-12-24: from the menu of the split `LOG SET` button); edit or
  delete sets and sessions on the web app. Sets and sessions are records like the rest, so an edit is a new version
  and a delete a tombstone; the carried weight and the graphs recompute from them.
- **Ordering edits:** the later change time wins, ties by writer id; see "Sync" (revised after the review).
- **Writers:** one device plus the web app. Records carry a writer id and the device's sequence numbers are per
  device, so a replaced board works: a new device pairs and pulls everything (`/api/v1/changes?since=0`), which also
  restores a wiped board from the server *(my call)*.
- **Triggers:** any number, set up on the device or the web app (A12), each a `script`, `scene`, `automation`,
  `button` or `input_button`; any one may be flagged workout music.
- **Home Assistant rights:** the login flow gives tokens with the logged-in user's rights. Writing sensor states
  (`POST /api/states`) needs an **administrator** user in Home Assistant; listing actions does not. Logged in as a
  non-admin, the stats sensors are skipped and the settings page says why; everything else works.
- **Journal nearly full:** see "Sync" → "Space": the oldest acknowledged month goes first; unacknowledged records
  never.
- **Web app access (owner, 2026-12-24):** reachable by anyone on the network, login required. Accounts: user name +
  password, stored as Argon2 hashes in SQLite; a login sets an HttpOnly session cookie (30 days). The first account
  is created on the first visit (a setup page shown only while there are no accounts); a logged-in user can add
  others. All accounts see the same training data; separate data per person is out of scope (REQUIREMENTS Y10). Over
  plain HTTP the password crosses the network in clear text, acceptable on the home LAN until HTTPS is added. Login
  attempts are rate-limited. The device keeps its own token, not an account *(my calls: the details)*.

## What's left to the builder

Screen layouts beyond the home sketch (`docs/DESIGN-LANGUAGE.md`), the font, exact colours on the board, the sync
batch size, the record encoding on flash, the server's API details beyond the two calls above.

## Web app framework (owner, 2026-12-24)

Owner: "the dashboard should be built in react later read also /new-component-framework". When the web app is built:

- React + TypeScript, Vite, bootstrapped with the `new-component-framework` skill (Mode 1): vocabulary registry
  first, then tokens → shared prop mixins → foundation → primitives → elements → shells → composites → layouts, with
  the project's own docs written alongside.
- Tokens come from `docs/DESIGN-LANGUAGE.md`: the colour table (dark and light as theme scopes; role tokens such as
  accent mark vs accent text, lines, dim), the web type scale, the spacing steps, the cut corner as a surface
  property. The mockups' values are the source; nothing is re-picked.
- The width rules (`docs/mockups/RESPONSIVE.md`) become layout components: the page shell switches side menu ↔ top
  bar + bottom tabs by its own width; tables have a stacked-row form; charts take a tap detail on touch.
- Shared pieces the mockups already repeat become one component each: heat map (one design, device proportions),
  segmented switch, −/+ stepper, list row (label, value, ›), layer with fixed header and ×, split button, readout
  (label above value).
- The bootstrap questions the skill asks (component prefix, styling engine, token source, theming, headless behaviour
  library, icons, accessibility target) are asked when that work starts, not now.

