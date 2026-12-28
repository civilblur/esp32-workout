# Trigger buttons (slice `trigger`)

Buttons that run a Home Assistant script, scene, automation or button (REQUIREMENTS A9–A12), one of them the workout
music. Terms: GLOSSARY "Trigger button", "Trigger record", "Workout music", "Auto workout music", "Trigger buttons
page", "Trigger button page", "Trigger tap". Mockups: `TriggerButtons`, `TriggerEdit`, `Music`, `SessionSet`.

## The record

- One `trigger` record per button: `label`, `entity_id`, `order`, `workout_music` (`protocol/README.md`). The device
  and the web app both edit them (A12).
- Delete is the record's hidden flag; Home Assistant keeps the entity.
- The buttons show by `order`, then label. A new one goes last (highest `order` + 1); no reorder on the device yet.
- One button is the workout music: marking one unmarks the others in the same save. Of two marked (two writers), the
  one changed last counts.

## Pages (Settings → HOME ASSISTANT → `Trigger buttons`)

- **The list:** each button with what it runs (the entity's name; its id while names can't be read), ADD TRIGGER
  BUTTON, and the auto workout music switch (off until a button is the workout music). Logged out: LOG IN over the
  dim rows, ADD hidden.
- **A button's page:** a draft with SAVE; BACK with changes asks `Discard changes?`.
  - `Label`: at most 16 characters (UTF-8 code points), `{0}/16` on the keyboard page. The default is the entity's name
    cut at the last word boundary within 16 (inside the word when the first is longer), in the hint style. It follows
    `Runs`; an own label stays; an emptied field takes the default again.
  - `Runs`: the entity picker (action domains; only automations show a state). SAVE waits for it.
  - `Workout music`: the line says which button holds it now.
  - `DELETE TRIGGER BUTTON`: asks first.
- A refused write says why on the page it was made on; SAVE keeps the edits.

## Running one

From MUSIC's TRIGGERS row or the media bar's WORKOUT MUSIC button (`music.md`).

| Domain | Home Assistant service |
| --- | --- |
| `script`, `scene` | `turn_on` |
| `automation` | `trigger` |
| `button`, `input_button` | `press` |
| Any other | none: shown as `Home Assistant couldn't run it` |

Only what Home Assistant answers is shown:

| Outcome | Words |
| --- | --- |
| Sent | `Sending…` (that button takes no second tap) |
| Ran | `Done` (2 s) |
| Not connected, or the connection dropped | `Can't reach Home Assistant` (4 s) |
| No answer in 10 s | `Home Assistant didn't answer` |
| Refused | `Home Assistant couldn't run it` |
| Logged out | `Log in to Home Assistant first` |

## Auto workout music

- Default off (A11; `ha_settings.auto_workout_music`). At the first set of a new session on the device it runs the
  workout music button, shown on the media bar as a tap (ruling R44).
- Once per session id, also across a restart: the id is stored (NVS `trigger`, `auto_session`) before sending; a
  failed store write sends nothing.
- Home Assistant not connected at that first set: the bar says `Can't reach Home Assistant`, and it is not tried
  again for that session. The WORKOUT MUSIC button still runs it by hand.
- Undoing a session's only set and logging again starts a new session, so it runs again.

## For the web app (plan 6e)

- `label` is always filled: the record keeps no entity name, and the device must show the button with Home Assistant
  down. Same 16-character cap and default rule.
- Delete sets `hidden`; a new button's `order` is the highest + 1; marking one workout music unmarks the others.
- `ha_settings` is written with the seed id (slug `main`), keeping every other field and unknown key. A newer record
  with another id would hide the device's versions.

## Files

`firmware/components/trigger/` (slice README): `model/` (`trigger_record`, `trigger_call`),
`service/trigger_service`, `ui/` (`trigger_views`, `trigger_pages`). App: `trigger_settings_controller`,
`app/ui/trigger_taps.h`, `service/ha_settings_controller.h` (the writes). Host tests `tests/host/trigger/`,
`tests/host/app/trigger_taps_test.cpp`; sim
`sim/scenarios/sim_scenarios_triggers.cpp` (`trigger.*`, `music.triggers*`, `session.media.*`). Copied in part from
esp32-music-display's `trigger`.
