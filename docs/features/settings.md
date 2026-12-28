# Settings

The SETTINGS tab, Weight plates, Handles, the Wi-Fi page and About. Terms: GLOSSARY "Theme", "Weight plate", "Handle",
"Default handle", "Wi-Fi page".

## What it does

- TRAINING: weekly target (1 to 7), remind after (2 to 14 days), heads-up (off, up to one day less than remind after).
- EQUIPMENT: Weight plates (how many of each, ADD PLATE) and Handles (name, weight, count, default; ADD HANDLE, DELETE
  HANDLE).
- SCREEN: Brightness, Auto-dim, Screen off after, Sleep, Presence sensor (`docs/features/display.md`), the theme, dark
  or light, and Screen rotation, 0° 90° 180° 270° (`docs/features/display.md` "Screen rotation").
- CONNECTIONS: Wi-Fi: the joined and the saved networks, join a saved one, forget the joined one (asks), join another
  (setup's list and password pages). Server: pairing and the address (`docs/features/sync.md`). Home Assistant:
  the login and its status (`docs/features/home_assistant.md`).
- SYSTEM: About with the version.

## Files

`firmware/components/settings/` (`model/`, `ui/`),
`app/src/ui/{settings,equipment,wifi_settings}_controller.{h,cpp}`. Host tests: `tests/host/settings/`.

## Rules

- A training step shows at once; one record is written 1.5 s after the last tap. A theme change writes what is waiting
  and repaints.
- The equipment pages have SAVE; back with unsaved changes asks. A plate at count 0 is saved hidden; adding its weight
  again brings it back. There is one default handle while there is a handle. DELETE HANDLE writes at once.
- A network's name is shown as given, never upper-cased and never logged.
- The Home Assistant row: the host when connected, else its status word, or `Not logged in`
  (`docs/features/home_assistant.md`).

## Sim scenarios

`settings`, `settings.bottom`, `settings.theme_persists`, `settings.about`, `settings.target`, `settings.target_full`, `settings.target_read_only`, `settings.plates.read_only`,
`settings.plates*`, `settings.handles`, `settings.handle*`, `settings.wifi*`, `settings.server_row`,
`settings.rotation*` (and walk `settings.rotation_touch`).
