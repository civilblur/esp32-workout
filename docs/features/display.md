# Display (slice `display`)

When the screen is lit and how bright: Settings → SCREEN (Brightness, Auto-dim, Screen off after, Sleep), the session
screen's hold, alert wakes and the wake overlay. Copied from esp32-music-display's `screen_schedule` (the backlight
half, at 63816ace), with Home Assistant's parts (presence sensor, light follow, `sun.sun`) from plan 6b. Terms:
GLOSSARY "Brightness", "Screen timeout", "Sleep schedule", "Sleep hours", "Auto-dim", "Sleep hours only", "Kept on",
"Alert wake", "Wake overlay", "Wake window", "Level preview", "Backlight curve", "Follow fade, dim fade", "Presence",
"Arrival", "Light follow", "Reference light", "Reference max", "Screen floor", "Night", "Sent again". Mockups:
`ScreenBrightness`, `AutoDim`, `Sleep`, `Settings` (SCREEN), `LightFollow`, `WakeOnPresence`.

## When the screen is lit

The first rule that applies (spec 6b, esp32-music-display's order):

0. *(6b, owner 2026-12-26)* A vacant room, outside the wake window: off once Screen off after (30 s with Never) has run
   from the later of going vacant and the last touch, kept on or not.
1. Sleep hours, outside the wake window: off (not with STAY ON WHILE SOMEONE IS THERE and someone there; 6b).
2. *(6b)* The reference light off at night with *Screen off when the light is off*: off.
3. The screen timeout has run out (with a presence sensor: counted from when no one is there; never while occupied;
   presence unknown: from the last touch): off.
4. An alert wake, until a touch or 30 s: the brightness, never dimmed.
5. Auto-dim: the dimmed level, faded over 60 s.
6. The brightness (6b: the level light follow gives).

**Kept on:** while the session screen shows, rules 1, 2, 3 and 5 don't apply; rule 0 does (a vacant room turns it off,
and an alert lights it for the alert wake). Leaving it (‹ HOME) keeps the screen lit
for the wake window from that touch, so it never goes black under the finger at night.

Worked out every second and on every change; the board is given a level only when it is new, and at each 100 ms step of
the dim fade.

## Rules

- **Brightness** 10–100 % in 5 % steps (default 100). The slider shows its level at once and stores on release; a lost
  release ends the preview 2 s after the last touch.
- **Screen off after** 30 s, 60 s, 5 min, 10 min, 60 min, 120 min, Never (default Never: always on). A stepper in the
  SCREEN list, stored at once.
- **Auto-dim**: DIM AFTER Never (default), 15 s, 30 s, 60 s, 5 min, 10 min; DIM BY 25 %, 50 %, 75 % of the brightness,
  or Lowest (5 %, the default); rounded down to 5 %, never below 5 %, always a step below the brightness. SLEEP HOURS
  ONLY dims only in the sleep hours. The page's line says what will happen: "Fades to 35 % over a minute.", "The
  screen never dims.", or in warn "The screen turns off before it would dim." / "Sleep is off, so the screen never
  dims." The first warning shows under SETTINGS' SCREEN section too.
- **Sleep**: the `Sleep schedule` switch, OFF FROM and TO in whole minutes (may cross midnight; default off,
  23:00–07:00). The row reads `23:00–07:00` or `Off`. While the clock is not set the screen counts as on ("The schedule
  starts once the clock is set."); equal times keep it on. A schedule that puts now into the sleep hours opens the
  wake window first, so the page doesn't go black while it is set.
- **The sleep hours beginning** (OFF FROM, or the clock first set inside them) while the screen is lit keep it for
  the wake window from the last touch, so it never goes black under a moving finger (new here: esp32-music-display
  goes dark at once). A start inside the sleep hours is dark at once.
- **HOME's first show** counts as the last touch: the boot and a Wi-Fi join may take longer than a short Screen off
  after.
- **A touch on a dark screen** only wakes it: the wake overlay (black, on LVGL's top layer) takes the press; the finger
  must lift before anything else takes a touch. A touch on a dimmed screen undims it and still acts.
- **Alert wakes**: the session's rest running out; a reminder or heads-up banner that comes up by itself on HOME,
  outside the sleep hours.
- **Dark wakes bright**: a touch or an alert lights a dark screen at the brightness at once, no fade.
- **The backlight curve** (owner on esp32-music-display, 2026-12-25): each level becomes the LED's power on a 2.2
  curve above 5 %; the LEDC runs at 11 bits and 25 kHz so the dim fade's steps stay under 1.5 % of the light.
- The rules start at the first HOME: the boot screen and the first-run setup stay at full brightness. A safe start
  never starts them.
- Every value is the device's own (NVS `display`), never a record: the web app never sets the screen (REQUIREMENTS
  Y11; spec 6b "Settings"). None of the writes is checked (as esp32-music-display): a failed one lasts until a restart.

## Stored values (NVS namespace `display`)

| Key | Value |
| --- | --- |
| `brightness_pct` | 10–100 (default 100) |
| `timeout_s` | 30, 60, 300, 600, 3600, 7200 or 0 = always on (default 0) |
| `auto_dim_s` | 0 = never, 15, 30, 60, 300, 600 (default 0) |
| `auto_dim_by_pct` | 25, 50, 75 or 0 = lowest (default 0) |
| `dim_sleep_only` | SLEEP HOURS ONLY, `1` / `0` (default 0) |
| `enabled`, `off_minute`, `on_minute` | the sleep schedule (defaults 0, 1380, 420) |
| `on_if_occupied` | STAY ON WHILE SOMEONE IS THERE (default 0; its row with a sensor, 6b) |
| `rel_least` | screen floor, 10–100 (default 10) |
| `rel_light_off` | Screen off when the light is off, `1` / `0` (default 1) |
| `presence_entity`, `presence_name` | the presence sensor (empty = none; until `ha_settings`, 6c) |
| `rel_light`, `rel_light_name` | the reference light (empty = none; until `ha_settings`, 6c) |
| `rel_strongest` | reference max, 1–100 (default 70; until `ha_settings`, 6c) |

Any other stored value reads as the default. `erase-user-data` erases the namespace.

## Files

`firmware/components/display/`: `model/` (display_brightness, display_schedule, screen_timeout, presence,
display_settings, option_step, relative_brightness, ha_choices), `service/screen_service` (`ScreenService`, `ScreenControl`), `ui/screen_views.h` +
`screen_view_copy.cpp` (texts, host-tested), `ui/screen_pages` (LVGL). `board/model/backlight_curve`,
`board::set_backlight_level`. App: `screen_settings_controller`, `wake_overlay`, the session controller (kept on, rest
end), the HOME controller (banner wake), `AppPorts::screen`. Host tests `tests/host/display/`, `board/`, `shared/setting_test.cpp`.

## Home Assistant (plan 6b)

- `ScreenService` takes `HaConnection&` first. The app reads the Home Assistant choices (`read_ha_choices`, NVS
  `display`) and hands them to `set_watched` at start and on each change; the service never stores them. It watches the
  presence sensor, the reference light and, while a light is set, `sun.sun` as watcher `display`; a choice changed or
  cleared stops its watch.
- **Night**: `sun.sun` is `below_horizon`; any other state, or none, is day.
- **Light follow**: the level is `to_relative_pct` of the light's last real level; with no light, or none reported, the
  brightness. Rule 2 only at night with the toggle on; off by day gives the brightness, off at night with the toggle off
  the screen floor. A new level fades over 1 s (`kFollowFadeMs`), also with auto-dim set; auto-dim dims from the
  followed level; going dark doesn't fade. The light turning on is an arrival. The light going off (or sunset) just
  after a touch keeps the wake window from that touch.
- **Sent again** states (`is_resent`) are values, never an arrival.
- **Presence** (owner 2026-12-26): unknown while Home Assistant is not connected or the sensor is `unavailable` /
  `unknown` (no last state kept): the other rules apply. `to_applied_timeout_s` gives the timeout rule 0 and 3 use. A
  dark screen a vacant room turned off stays dark when presence becomes unknown, until a touch (an alert still lights
  it for the alert wake). Connected again, the sensor's last state counts (HaService sends again only states that
  changed); a vacancy then counts from that moment on a lit screen, and from the last touch on a dark one (it stays
  dark).
- **Home Assistant's status**, read on the 1 s tick and in each entity callback: connecting or unreachable make presence
  unknown and keep the light's last real level; logged out runs as without them (presence unknown, the brightness,
  never rule 2), the choices kept, and a login starts again from fresh states.
- For the light follow page (Task 6b-5a): `write_screen_floor_pct`, `write_light_off_screen_off`,
  `set_reference_max_preview_pct` (the screen floor slider uses `set_level_preview_pct`), `get_relative_brightness`,
  `get_relative_now`, `on_relative_light_changed`. A new reference max comes through `set_watched`.
- For the Presence sensor page (Task 6b-5b): `has_presence_sensor`, `is_presence_unavailable` (the sensor's last
  state, while connected, was neither on nor off: not before its first state, not while Home Assistant is away),
  `on_presence_changed` (the sensor's state, or whether Home Assistant is connected, as the service reads it).

## Light follow page (Task 6b-5a)

- SETTINGS' `Brightness` row reads `Follows light` while light follow is on (a reference light and Home Assistant
  logged in; `is_following_light`), else the percent. The Brightness page's number is labelled `SCREEN CEILING` then;
  its `Light follow` row (once logged in, unreachable too) reads the light's name or `Off` and opens the light follow
  page (`display/ui/light_follow_page.h`, views `light_follow_views.h`).
- The page: REFERENCE LIGHT (the entity picker, `kLightDomains`, None pinned: light follow off), REFERENCE MAX (1–100,
  previews with `set_reference_max_preview_pct`, stored in the choices on release), SCREEN FLOOR and SCREEN CEILING
  (10–100 in 5 % steps, preview with `set_level_preview_pct`; the floor is never stored above the ceiling, the ceiling
  is the brightness), *Screen off when the light is off* with `Only at night`, and the panel: the readout
  `LIGHT 35 % → SCREEN 60 %`, DAY / NIGHT while the toggle is on, the chart (`ui_kit::make_follow_chart`), and one warn
  line when the level is kept (the light unavailable, Home Assistant unreachable). No light: one line; logged out: the
  row, `Log in to Home Assistant first` and the level it stays at. It redraws in place on `on_relative_light_changed`
  and on Home Assistant's status.
- The app (`ScreenSettingsController`) reads and writes the choices in `AppPorts::display_store` (`write_choices`) and
  hands them to `set_watched`; the picker opens over the page on show (`open_picker`), its LOG IN opens the Home
  Assistant page.

## Presence sensor page (Task 6b-5b)

- SETTINGS' `Presence sensor` row (between Sleep and Theme; renamed from Wake on presence, UX review 2026-12-26: the
  sensor also turns the screen off, and that comes first) reads the sensor's name, or `Off` with none (kept while
  logged out), and opens the page (`display/ui/presence_sensor_page.h`, views `presence_views.h`;
  WakeOnPresence.dc.html).
- The page: the PRESENCE SENSOR row (the name or `None`; at its right `Someone there`, `No one there`, or `Unknown` dim
  while presence is unknown) opens the entity picker (`kPresenceDomains` filtered by `is_presence_sensor`, each
  sensor's state as `Someone there` / `No one there` through `PickerSpec::to_state_text`, None pinned: no sensor). With
  a known presence the lines under it: `The screen wakes when someone comes in.`, `Not in sleep hours (23:00–07:00).`
  (sleep schedule on, Stay on while someone is there off), `It turns off after 10 min with no one there, even during a
  session.` (30 s with Never). Unknown shows only why and that the screen works as without a sensor: `Sensor
  unavailable` (warn; also for `unknown`) + `Until it's back …`, `Can't reach Home Assistant` (warn) + `Until then …`,
  `Connecting` or, before the sensor's first state, `Loading…` (dim) + `Until then …`. No sensor: `Pick a sensor to
  wake the screen when someone comes in.` Logged out: the name kept, `Log in to Home Assistant first` and `Until then
  the screen works as without a sensor.` It redraws in place on `on_presence_changed` and on Home Assistant's status;
  Home Assistant's status is read as it is now.
- The Sleep page's `Stay on while someone is there` switch shows only with a presence sensor (kept while logged out)
  and writes `on_if_occupied` through `write_schedule`.
- The app (`ScreenSettingsController`) writes the pick to the choices (`write_choices`, from `choices_` while the page
  shows) and hands them to `set_watched`, as for light follow.

## Sim scenarios

`display.settings_rows`, `display.settings_rows.notice`, `display.brightness`, `display.brightness.slide`,
`display.auto_dim`, `display.auto_dim.never`, `display.auto_dim.off_first`, `display.auto_dim.sleep_off`,
`display.sleep`, `display.sleep.off`, `display.sleep.clock_not_set`, `display.dark`, `display.session_kept_on` (a
rest past Screen off after in the sleep hours stays lit, one alert wake, ‹ HOME lets go: lit 30 s, then dark),
`display.banner_wakes`, `display.banner_sleep_hours`, `display.settings_rows.follows`,
`display.brightness.light_follow`, `display.brightness.follows`, `display.light_follow` and its states (`above_max`,
`night_off`, `day_off`, `unavailable`, `unreachable`, `on_off`, `no_light`, `logged_out`, `picker`, `picked`, `slide`);
`display.settings_rows.presence`, `display.presence_sensor` and its states (`vacant`, `never`, `screen_never_off`,
`unavailable`, `unreachable`, `logged_out`, `picker`, `picked`), `display.sleep.stay_on`; the owner's presence rule,
timed on the demo sensor: `display.presence.vacant_beats_session.before` / `.vacant_beats_session` and
`display.presence.arrival.before` / `.arrival.lit_60` (on the session screen), `.unknown_falls_back`, `.ha_drop`,
`.only_real_off`; walk `display.wake_overlay`.

## For the owner

- At Brightness 10 % auto-dim's lowest level (5 %) is barely darker on the backlight curve (5.15 % against 5.00 % of
  the LED's power; 15 %: 5.67 %). The page still says "Fades to 5 %". The same constants as esp32-music-display:
  raise the brightness floor, or lower the lowest level?
