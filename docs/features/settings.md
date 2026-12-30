# Settings

The SETTINGS tab, Weight plates, Handles, the Wi-Fi page and About. Terms: GLOSSARY "Theme", "Weight plate", "Handle",
"Default handle", "Wi-Fi page".

## What it does

The tab is a short list of drill-downs (owner 2026-12-29: "using drill downs instead of having everything flat";
GLOSSARY "Settings group", `Settings.dc.html`, `SettingsGroup.dc.html`): each row has a worded summary and opens a page
of its own (its back to the tab, where it was). Leaving a group's page writes a waiting change at once, as leaving the
tab did.

- TRAINING → `Reminders` (`2 days a week`): weekly target (1 to 7), remind after (2 to 14 days), heads-up (off, up to
  one day less than remind after). `Rest alarm` (`Rings 10 s · Speaker`, the missing part in warn): Alarm stops after,
  On Home Assistant (`docs/features/home_assistant.md`). `Equipment` (`12 plates · 2 handles`): Weight plates (how
  many of each, ADD PLATE) and Handles (name, weight, count, default; ADD HANDLE, DELETE HANDLE).
- DEVICE → `Screen` (`75 % · Off after 10 min`): LEVEL (Brightness, Relative brightness, Auto-dim), SCREEN OFF (Screen
  off after, Sleep, Presence sensor), LOOK (the theme, dark or light, and Screen rotation, 0° 90° 180° 270°;
  `docs/features/display.md`). `Media` (the player's name): PLAYER (Media player, Playback control), VOLUME (Volume
  control, Volume level), then Trigger buttons (`docs/features/home_assistant.md`, `triggers.md`).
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

`settings`, `settings.reminders`, `settings.screen_group`, `settings.media_group`, `settings.bottom`, `settings.theme_persists`, `settings.about`, `settings.target`, `settings.target_full`, `settings.target_read_only`, `settings.plates.read_only`,
`settings.plates*`, `settings.handles`, `settings.handle*`, `settings.wifi*`, `settings.server_row`,
`settings.rotation*` (and walk `settings.rotation_touch`).
