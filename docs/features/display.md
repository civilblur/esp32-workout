# Display (slice `display`)

When the screen is lit and how bright: Settings → SCREEN (Brightness, Auto-dim, Screen off after, Sleep), the session
screen's hold, alert wakes, the wake overlay and when the reminder takeover may show; and which way the picture is
turned (Screen rotation, below). Copied from esp32-music-display's `screen_schedule` (the backlight
half, at 63816ace), with Home Assistant's parts (presence sensor, light follow, `sun.sun`) from plan 6b. Spec:
`docs/superpowers/specs/2026-12-25-home-assistant-design.md` "6b". Terms:
GLOSSARY "Brightness", "Screen timeout", "Sleep schedule", "Sleep hours", "Auto-dim", "Sleep hours only", "Kept on",
"Alert wake", "Wake overlay", "Wake window", "Level preview", "Backlight curve", "Follow fade, dim fade", "Presence",
"Arrival", "Relative brightness", "Relative brightness light", "Light's strongest", "Screen floor", "Night", "Sent again", "Screen
rotation". Mockups: `ScreenBrightness`, `AutoDim`, `Sleep`, `Settings` (SCREEN; its `rotation` prop turns the frame),
`LightFollow`, `WakeOnPresence`.

## When the screen is lit

The first rule that applies (spec 6b, esp32-music-display's order):

0. A vacant room (presence has priority, owner 2026-12-26), outside the wake window: off once Screen off after (30 s
   with Never) has run from the later of going vacant and the last touch, kept on or not.
1. Sleep hours, outside the wake window: off (not with STAY ON WHILE SOMEONE IS THERE and someone there).
2. The reference light off at night with *Screen off when the light is off*, outside the wake window: off.
3. The screen timeout has run out, outside the wake window: off. With a presence sensor it never runs while someone is
   there; presence unknown: from the last touch, or from when presence became unknown while lit.
4. An alert wake, until a touch or its length: the brightness, never dimmed (not the followed level). A rest's end lasts Alarm stops after (5, 10 or 30 s; `settings.rest_alarm_stop_s`; no Never since 2026-12-28), the reminder takeover until a touch. Before task 6c-6b every alert lasted 30 s; HOME's reminder banner lasted 30 s until 2026-12-28.
5. Auto-dim: the dimmed level of the level below, faded over 60 s.
6. The level light follow gives, or the brightness with no reference light or none reported yet.

**Kept on:** while the session screen shows, rules 1, 2, 3 and 5 don't apply; rule 0 does (a vacant room turns it off,
and an alert lights it for the alert wake). Leaving it (‹ HOME) keeps the screen lit for the wake window from the last
touch, so it never goes black under the finger at night.

Worked out every second and on every change; the board is given a level only when it is new, and at each step of a fade.

## Rules

- **Brightness** 10–100 % in 5 % steps (default 100). The slider shows its level at once and stores on release; a lost
  release ends the preview 2 s after the last touch.
- **Screen off after** 30 s, 60 s, 5 min, 10 min, 60 min, 120 min, Never (default Never: always on; a vacant room
  still turns it off after 30 s). A stepper in the SCREEN list, stored at once.
- **Auto-dim**: DIM AFTER Never (default), 15 s, 30 s, 60 s, 5 min, 10 min; DIM BY 25 %, 50 %, 75 % of the brightness,
  or Lowest (5 %, the default); rounded down to 5 %, never below 5 %, always a step below the brightness. SLEEP HOURS
  ONLY dims only in the sleep hours. The page's line says what will happen: "Fades to 35 % over a minute.", "The
  screen never dims.", or in warn "The screen turns off before it would dim." / "Sleep is off, so the screen never
  dims." The first warning shows under SETTINGS' SCREEN section too.
- **Sleep**: the `Sleep schedule` switch, OFF FROM and TO in whole minutes (may cross midnight; default off,
  23:00–07:00). The row reads `23:00–07:00` or `Off`. While the clock is not set the screen counts as on ("The schedule
  starts once the clock is set."); equal times keep it on. A schedule that puts now into the sleep hours opens the
  wake window first, so the page doesn't go black while it is set.
- **Never black under a finger:** whenever a lit screen stops being due on (the sleep hours begin or the clock is
  first set inside them, the light starts to keep it off, STAY ON WHILE SOMEONE IS THERE turned off or the sensor
  cleared in the sleep hours, ‹ HOME from the session screen), it stays lit for the wake window from the last touch
  (new here: esp32-music-display did this for the light only). A start inside the sleep hours is dark at once.
- **HOME's first show** counts as the last touch: the boot and a Wi-Fi join may take longer than a short Screen off
  after.
- **A touch on a dark screen** only wakes it: the wake overlay (black, on LVGL's top layer) takes the press; the finger
  must lift before anything else takes a touch. A touch on a dimmed screen undims it and still acts.
- **Alert wakes**: the session's rest running out; the reminder takeover appearing (below). HOME's reminder notice
  itself is quiet (it woke the screen for 30 s until 2026-12-28).
- **Dark wakes bright**: a touch or an alert lights a dark screen at once, no fade: an alert at the brightness, a touch
  at the level of rules 5 and 6 (with light follow the followed level: the screen floor while the light is off at
  night).
- **The backlight curve** (owner on esp32-music-display, 2026-12-25): each level becomes the LED's power on a 2.2
  curve above 5 %; the LEDC runs at 11 bits and 25 kHz so the dim fade's steps stay under 1.5 % of the light.
- The rules start at the first HOME: the boot screen and the first-run setup stay at full brightness. A safe start
  never starts them.
- Every value is the device's own (NVS `display`), never a record: the web app never sets the screen (REQUIREMENTS
  Y11; spec 6b "Settings"). The screen settings' writes are not checked (as esp32-music-display): a failed one lasts until
  a restart. The Home Assistant choices are the exception: they live in the `ha_settings` record (below). A failed save
  of them is logged and the record's choices are in use again; only a failed save of the move (below) keeps the
  moved choices in use for the run, so the screen keeps the sensor and light it had before 6c.

## The reminder takeover

The day's reminder or heads-up over the whole screen (GLOSSARY "Reminder takeover"; owner 2026-12-28; mockup
`ReminderTakeover.dc.html`; `app/service/reminder_takeover.h`, `reminder/model/takeover.h`,
`reminder/ui/takeover_screen.h`). The sleep schedule stays a display setting; the takeover only reads it.

- **When it may show:** outside the sleep hours only. Due in the sleep hours (a new day at midnight), it comes when
  they end; with the sleep schedule off, as soon as it is due (right after local midnight for a new day). Not while a
  session runs or the session screen is up: it comes after ‹ HOME or the session's end. Not while the clock is not set.
  STAY ON WHILE SOMEONE IS THERE does not bring it into the sleep hours. If the sleep hours begin while it is up, it
  goes and comes back when they end.
- **The wake:** when a notice appears (the heads-up, or the reminder in its place) it is an alert wake until a touch,
  at the brightness; the screen's own rules (Screen off after, a vacant room) still turn it off. **Presence wins:** in
  an empty room there is no alert wake, the screen stays dark and the takeover is up for whoever comes in (their
  arrival lights it).
- **On the screen:** a layer on LVGL's top layer, over every screen and its bars, behind the wake overlay (a dark
  screen's first touch still only wakes it). It takes every press; only DISMISS acts.
- **Dismissed:** gone, HOME's notice under LAST SESSION stays, and that notice does not come back the same day (NVS
  `reminder` `dismissed`: "2026-12-28 reminder"; a failed write holds it for the run). The next day, or the other
  notice, shows. A set logged here or on the web closes it (no notice any more). It never touches the journal.
- **Never** a sound, a ringing alarm or a Home Assistant notification (owner 2026-12-28).

## Screen rotation

`Screen rotation` (SETTINGS → SCREEN's last row, REQUIREMENTS A15) turns the picture so it reads upright however the
board hangs: 0° (default), 90°, 180° or 270°. 90° is for a board hung a quarter turn clockwise (the picture turns a
quarter counter-clockwise), 270° for one hung a quarter turn counter-clockwise. Copied from esp32-music-display's
SCREEN ROTATION (`ROT-01`): there a picker, here four segments in the row, as the Theme row (this project's pattern
for a short choice; UX review 2026-12-28).

- **At once:** a segment turns the picture as the finger lifts (LVGL's CLICKED; the turn waits for the next main-loop
  job, out of the segment's own event), never under a held finger. Nothing is rebuilt: the screen is square, so the
  list keeps its place and the row stays where it was in the turned picture.
- **Touch follows:** LVGL turns every touch point itself once its display is turned (`lv_indev.c`); nothing in the app
  reads raw panel points.
- **At start:** the device turns the picture before the boot screen, from the same key (`main/app_main.cpp`), also in
  a safe start (as the theme). The screen service reads it when made and never turns it at its start.
- **Any other stored value** reads as 0°. A failed save still turns the picture (`screen: rotation not saved`): it
  lasts until a restart.
- **The cost** (docs/foundations/rendering.md "Price screen rotation before you offer it"): turned, LVGL draws into
  one more 480 × 480 frame in PSRAM (460 KB, allocated on the first turn) and every changed area is copied, turned,
  into the framebuffer (`docs/HARDWARE.md`, rotation). The board logs `rotation N: full redraw X ms (turning Y ms)`
  after each change and after a turned boot. Not measured on this board yet (see For the owner).
- Device only, never a record: the web app never turns the board's screen (REQUIREMENTS Y11).

## Relative brightness (was Light follow)

The screen dims with a Home Assistant light or light group, the reference light (REQUIREMENTS A5–A8; GLOSSARY "Light
follow"). It is on while a reference light is chosen and Home Assistant is logged in.

- **Formula:** `screen = floor + min(light / reference max, 1) × (brightness − floor)`, to the nearest 5 %.
- **Ceiling and floor:** the screen ceiling is the brightness itself. The screen floor (default 10 %) is never above it.
- **Light level:** the light's brightness in percent; on without a level counts as 100 %. A group reports the mean of
  its lamps that are on.
- **Night:** `sun.sun` is `below_horizon`; any other state, or none, is day.
- **Light off:** by day the brightness. At night the screen is off (*Screen off when the light is off*, default on), or
  at the screen floor with the toggle off. STAY ON WHILE SOMEONE IS THERE does not override this; kept on does.
- **Follow fade:** a new level fades over 1 s (`kFollowFadeMs`), also with auto-dim set; going dark doesn't fade.
  Auto-dim dims from the followed level.
- **Turning on** is an arrival (not when sent again). The light going off (or sunset) just after a touch keeps the
  wake window from that touch.
- **Light unavailable or unknown, Home Assistant connecting or unreachable:** the last level is kept.
- **Logged out:** as without a light (the brightness, never rule 2). The choice is kept.

## Presence

Whether someone is in the room, from the presence sensor: a binary sensor with device class `occupancy`, `presence` or
`motion` (GLOSSARY "Presence"). `on` is occupied, `off` is vacant. Only a real `off` turns the screen off.

- **Priority** (owner 2026-12-26): a vacant room turns the screen off after Screen off after, also during a session
  (rule 0). With Never: after 30 s.
- **Unknown:** no sensor, none reported yet, the sensor `unavailable` or `unknown`, or Home Assistant not connected
  (connecting, unreachable, logged out). Never taken as vacant, and no last state is kept: the screen works as without
  a sensor (screen timeout, sleep hours, auto-dim, the session hold). The timeout counts from the last touch, or from
  when presence became unknown while lit, so it never goes dark at once.
- **A dark screen when a vacant room's presence becomes unknown** stays dark until a touch or an arrival (the
  reference light turned on), also with Never or kept on. An alert still lights it for the alert wake.
- **Connected again**, presence stays unknown until the sensor's state comes (sent again: it changed meanwhile) or
  the quiet window (`kHaQuietMs`, 3 s) ends; then the last state counts (unchanged: HaService sends again only states
  that changed). So an `on` from before the dropout never lights a room the person left meanwhile. A vacancy counts
  from that moment on a lit screen, and from the last touch on a dark one.
- **Arrival:** turning occupied (from vacant or unknown, not when sent again) counts as a touch for the screen timeout,
  so the screen wakes. Where auto-dim applies and there was no touch for DIM AFTER, it wakes dimmed. Not in the sleep
  hours unless STAY ON WHILE SOMEONE IS THERE, and not while the light keeps the screen off.
- **Alert in a vacant room:** the alert wake lights the screen (the brightness until a touch or its length; a vacant room still turns the screen off after the 30 s wake window).
- **STAY ON WHILE SOMEONE IS THERE:** the sleep hours give way while the sensor says someone is there (default off).

## Sent again and Home Assistant's status

- `ScreenService` takes a `HaConnection`. The app reads the Home Assistant choices from the `ha_settings` record
  (`app::HaSettingsController`) and hands them to `set_watched` at a normal start and at every change of the record
  (the device's own pages and a pulled version alike); the service never stores them. Plan 6b kept them in NVS
  `display`: the first 6c start moves them into the record once (ruling R27: marker `ha_moved`, set only after the
  save and tried again at each store change while its write fails; only a `not_found` marker counts as missing; a
  record that already holds the NVS choices gets only the marker, never a new version; the old keys are never erased
  and never read again). An open light follow or Presence sensor page redraws when a pulled version changes them. It watches the presence
  sensor, the reference light and, while a light is set, `sun.sun` as watcher `display`; a choice changed or cleared
  stops its watch.
- **Sent again** states (`is_resent`) are values, never an arrival.
- Home Assistant's status is read on the 1 s tick and in each entity callback. Logged out drops the last states; a
  login starts again from fresh ones.

## Pages

- **The Screen group** (SETTINGS → Screen, a page of its own, `SettingsGroup.dc.html`; modelled on
  esp32-music-display's DISPLAY, owner 2026-12-29): LEVEL with `Brightness` (the percent, or `Up to 75 %` while
  relative brightness is on), `Relative brightness` (the light's name, or `Off`; it opens the relative brightness
  page) and `Auto-dim`; SCREEN OFF with `Screen off after`, `Sleep`, `Presence sensor` (the sensor's name, or `Off`);
  LOOK with `Theme` and `Screen rotation`. The tab's `Screen` row reads `75 % · Off after 10 min` (or `Always on`).
- **Brightness:** the slider. While relative brightness is on its number is labelled `SCREEN CEILING`
  (`ScreenBrightness.dc.html`).
- **Relative brightness** (`LightFollow.dc.html`; was Light follow, owner 2026-12-29): LIGHT (the entity picker,
  `kLightDomains`, `None` pinned: relative brightness off), LIGHT'S STRONGEST (1–100, default 70, previewed while it moves, stored on release), SCREEN FLOOR and SCREEN
  CEILING (10–100 in 5 % steps; the floor is never stored above the ceiling, the ceiling is the brightness), *Screen
  off when the light is off* with `Only at night`, and the panel: the readout `LIGHT 35 % → SCREEN 60 %` (`OFF` / `ON`
  in place of a number, `–` with no level yet), DAY / NIGHT while the toggle is on, the chart, and one warn line when
  the level is kept (the light unavailable, Home Assistant unreachable). A light that can only be on or off has no
  LIGHT'S STRONGEST and no chart. No light: one line. Logged out: the row, `Log in to Home Assistant first` and the level
  the screen stays at. It redraws in place on the light's changes and Home Assistant's status.
- **Presence sensor** (`WakeOnPresence.dc.html`; renamed from Wake on presence, UX review 2026-12-26: the sensor also
  turns the screen off, and that comes first): the PRESENCE SENSOR row (the name or `None`; at its right `Someone
  there`, `No one there`, or `Unknown` dim) opens the entity picker (presence binary sensors, each as `Someone there` /
  `No one there`, `None` pinned). With a known presence the lines under it: `The screen wakes when someone comes in.`,
  `Not in sleep hours (23:00–07:00).` (sleep schedule on, Stay on while someone is there off), `It turns off after 10
  min with no one there, even during a session.` (30 s with Never). Unknown shows only why and that the screen works as
  without a sensor: `Sensor unavailable` (warn; also for `unknown`) + `Until it's back …`, `Can't reach Home
  Assistant` (warn) + `Until then …`, `Connecting` or, before the sensor's first state, `Loading…` (dim) + `Until then
  …`. No sensor: `Pick a sensor to wake the screen when someone comes in.` Logged out: the name kept, `Log in to Home
  Assistant first` and `Until then the screen works as without a sensor.` It redraws in place.
- **Sleep:** `Stay on while someone is there` shows only with a presence sensor (kept while logged out).
- **The app** (`ScreenSettingsController`) writes each pick through `HaSettingsController` into the `ha_settings`
  record, which hands the choices to `set_watched`; the picker opens over the page on show, its LOG IN opens the Home
  Assistant page.

## Stored values (NVS namespace `display`)

| Key | Value |
| --- | --- |
| `brightness_pct` | 10–100 (default 100) |
| `timeout_s` | 30, 60, 300, 600, 3600, 7200 or 0 = Never (default 0) |
| `auto_dim_s` | 0 = never, 15, 30, 60, 300, 600 (default 0) |
| `auto_dim_by_pct` | 25, 50, 75 or 0 = lowest (default 0) |
| `dim_sleep_only` | SLEEP HOURS ONLY, `1` / `0` (default 0) |
| `enabled`, `off_minute`, `on_minute` | the sleep schedule (defaults 0, 1380, 420) |
| `on_if_occupied` | STAY ON WHILE SOMEONE IS THERE (default 0; its row with a sensor, 6b) |
| `rel_least` | screen floor, 10–100 (default 10) |
| `rel_light_off` | Screen off when the light is off, `1` / `0` (default 1) |
| `presence_entity`, `presence_name` | plan 6b's presence sensor (empty = none); moved into `ha_settings` once, kept |
| `rel_light`, `rel_light_name` | plan 6b's reference light (empty = none); moved into `ha_settings` once, kept |
| `rel_strongest` | plan 6b's reference max, 1–100 (default 70); moved into `ha_settings` once, kept |
| `ha_moved` | `1` once the three above are saved in the `ha_settings` record (the move never runs again) |
| `rotation_deg` | Screen rotation: 0, 90, 180 or 270 (default 0) |

Any other stored value reads as the default. `erase-user-data` erases the namespace.

## Files

`firmware/components/display/`: `model/` (display_brightness, display_schedule, screen_timeout, presence,
display_settings, option_step, relative_brightness, ha_choices, screen_rotation), `service/screen_service` (`ScreenService`,
`ScreenControl`), `ui/` (screen_views.h, light_follow_views.h, presence_views.h and their `*_view_copy.cpp` texts,
host-tested; screen_pages, light_follow_page, presence_sensor_page in LVGL). `board/model/backlight_curve`,
`board::set_backlight_level`, `board::set_display_rotation_deg`. App: `screen_settings_controller`, `wake_overlay`, the session controller (kept on, rest
end), the reminder takeover (`app/service/reminder_takeover.h`, `app/src/ui/reminder_takeover_layer.{h,cpp}`),
`AppPorts::screen`, `AppPorts::display_store`. Host tests
`tests/host/display/` (`screen_rotation_test.cpp`, `screen_service_rotation_test.cpp` for the rotation), `board/`,
`shared/setting_test.cpp`; sim `sim/scenarios/sim_scenarios_display.cpp` and, for the rotation,
`sim_scenarios_settings.cpp`.

## Log lines

All start `screen:`.

- Backlight: `backlight on 60%`, `backlight off`, `light off at night, backlight off`, `dimming to 35%`, `alert wake`,
  `kept on`, `no longer kept on`.
- Presence: `presence sensor set`, `no presence sensor`, `presence vacant, backlight 60%` (occupied, unknown),
  `presence sensor unavailable, presence unknown`, `Home Assistant connected, presence occupied`,
  `Home Assistant not connected, presence unknown`, `Home Assistant logged out, no presence or light until a login`.
- Light: `light follow, reference max 70%`, `no light follow`, `light reports 35%`, `light unavailable, level kept`,
  `night`, `day`, `light 35%, level 60%` (once a follow fade lands).
- The reminder takeover (prefix `reminder takeover:`): `reminder`, `heads-up`, `reminder, the room empty: no wake`,
  `reminder dismissed` (`, not saved`), `gone`.
- Settings pages: `brightness 60%`, `screen floor 15%`, `reference light set`, `no reference light`,
  `Home Assistant choices not saved`.
- Rotation: `rotation 90` (at each change), `rotation not saved`. The board's own (tag `board`): `rotation 90`, then
  `rotation 90: full redraw X ms (turning Y ms)`.

## Sim scenarios

`display.settings_rows`, `display.settings_rows.notice`, `display.brightness`, `display.brightness.slide`,
`display.auto_dim`, `display.auto_dim.never`, `display.auto_dim.off_first`, `display.auto_dim.sleep_off`,
`display.sleep`, `display.sleep.off`, `display.sleep.clock_not_set`, `display.dark`, `display.session_kept_on` (a
rest past Screen off after in the sleep hours stays lit, one alert wake, ‹ HOME lets go: lit 30 s, then dark),
`display.takeover_wakes`, `display.takeover_sleep_hours`, `display.takeover_vacant` (the reminder takeover at
midnight: woken; in the sleep hours dark until 07:00, then woken; in an empty room up but dark until someone comes
in), `display.settings_rows.follows`,
`display.brightness.light_follow`, `display.brightness.follows`, `display.light_follow` and its states (`above_max`,
`night_off`, `day_off`, `unavailable`, `unreachable`, `on_off`, `on_off_unavailable`, `no_light`, `logged_out`, `picker`,
`picked`, `pulled`, `slide`);
`display.settings_rows.presence`, `display.presence_sensor` and its states (`vacant`, `never`, `screen_never_off`,
`unavailable`, `unreachable`, `logged_out`, `picker`, `picked`), `display.sleep.stay_on`; the owner's presence rule,
timed on the demo sensor: `display.presence.vacant_beats_session.before` / `.vacant_beats_session` and
`display.presence.arrival.before` / `.arrival.lit_60` (on the session screen), `.unknown_falls_back`, `.ha_drop`,
`.only_real_off`; walk `display.wake_overlay`. Rotation: `settings.rotation`, `settings.rotation_90`, `_180`, `_270`,
`settings.rotation_persists` (180° at once, the list in place, turned before the boot screen after a restart),
`home.rotation_90`, `home.rotation_180`; walk `settings.rotation_touch` (the finger taps the picture turned 90° where
it shows its words: the sim's finger reports the panel's point and LVGL turns it back, so a wrong turn misses). The
simulator writes a turned run's PNGs as the panel shows them.

## For the owner

Open; each stands as built until the owner says otherwise.

- Screen rotation: after the flash, turn it to 90° and check the board's log for `rotation 90: full redraw X ms
  (turning Y ms)`; on esp32-music-display the turned copy costs about 0.15 µs a pixel. Then watch the busiest motion
  turned (the dumbbell plates sliding, the boot reticle, the rest timer's ring): smooth, or does it skip?

- The light off turns the screen off only at night (`sun.sun`), not at any hour (provisional, spec 6b pick 1; A6).
- With Home Assistant unreachable, light follow keeps the last level for as long as it takes; no fallback to the
  brightness after some minutes (provisional, pick 4).
- With Screen off after on Never, a vacant room goes dark after 30 s. Right span?
- The light follow readout says `OFF` / `ON` in capitals (the readout's font has capitals and figures only). `Off` needs
  a font rebuild.
- At Brightness 10 % auto-dim's lowest level (5 %) is barely darker on the backlight curve (5.15 % against 5.00 % of
  the LED's power; 15 %: 5.67 %). The page still says "Fades to 5 %". The same constants as esp32-music-display:
  raise the brightness floor, or lower the lowest level?
