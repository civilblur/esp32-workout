# display

The screen's rules (`docs/features/display.md`): brightness, screen timeout, auto-dim and the dim fade, the sleep
schedule and the wake window, presence and relative brightness (was light follow) from Home Assistant (the presence sensor, the relative brightness light
and `sun.sun`, watched as `display`; the follow fade), kept on and alert wakes (`ScreenService`), and Settings → SCREEN's
pages. Copied from esp32-music-display's `screen_schedule` (the backlight half, at 63816ace). The Home Assistant choices
live in the `ha_settings` record: the app (`app/service/ha_settings_controller.h`) hands them to
`ScreenService::set_watched` and the screen pages change them through it (the relative brightness page:
`ui/light_follow_page.h`; Presence sensor: `ui/presence_sensor_page.h`). `model/ha_choices` reads the NVS keys plan 6b
kept them under, for the one-time move into the record.
Host tests: `tests/host/display/` (`screen_test_support.h` is the ScreenService fixture).
