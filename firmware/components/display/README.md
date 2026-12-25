# display

The screen's rules (`docs/features/display.md`): brightness, screen timeout, auto-dim and the dim fade, the sleep
schedule and the wake window, presence (fed in; the sensor comes with plan 6b), kept on and alert wakes
(`ScreenService`), and Settings → SCREEN's pages. Copied from esp32-music-display's `screen_schedule` (the backlight
half, at 63816ace); light follow and the Home Assistant watches come with plan 6b. Host tests: `tests/host/display/`.
