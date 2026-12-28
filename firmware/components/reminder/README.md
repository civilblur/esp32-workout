# reminder

Days since the last training day; reminder and heads-up; the reminder takeover (GLOSSARY "Reminder takeover").

- `model/reminder.h`: `get_reminder`, `format_day` / `parse_day`.
- `model/takeover.h`: when the takeover shows (`get_takeover_notice`) and its dismissal's text (NVS `reminder`
  `dismissed`). The app runs it: `app/service/reminder_takeover.h`.
- `ui/takeover_view.h` (no LVGL; the words: `app/ui/home_view_copy.h` `make_takeover_view`), `ui/takeover_screen.h`
  (the layer on LVGL's top layer; ReminderTakeover.dc.html).
- `service/ha_stats_sender.h`: the stats sensors (`history/model/ha_stats.h`) with their refusal (NVS `ha_notify`).
  The app asks it (`app/service/ha_stats_watch.h`). The reminder is never sent to Home Assistant (owner 2026-12-28).

Host tests: `tests/host/reminder/`, `tests/host/app/reminder_takeover_test.cpp`.
