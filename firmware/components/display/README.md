# display

The screen's rules (`docs/features/display.md`): brightness, screen timeout, auto-dim and the dim fade, the sleep
schedule and the wake window, presence and light follow from Home Assistant (the presence sensor, the reference light
and `sun.sun`, watched as `display`; the follow fade), kept on and alert wakes (`ScreenService`), and Settings → SCREEN's
pages. Copied from esp32-music-display's `screen_schedule` (the backlight half, at 63816ace). The Home Assistant choices
are stored by `model/ha_choices` and handed to `ScreenService::set_watched` by the app's screen pages (the light
follow page: `ui/light_follow_page.h`; Wake on presence: `ui/wake_on_presence_page.h`).
Host tests: `tests/host/display/` (`screen_test_support.h` is the ScreenService fixture).
