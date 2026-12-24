# board

Panel, touch, backlight of the Guition ESP32-4848S040, LVGL and C++ memory, the crash count in RTC memory and the serial
reader. Copied whole from esp32-commute-simple (same board); Kconfig symbols `WORKOUT_*`. Requires `app` (the crash
count rule and the serial commands live in `app/model`). Device only: host tests never read `src/adapter/`.
