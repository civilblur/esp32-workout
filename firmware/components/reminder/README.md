# reminder

Days since the last training day; reminder and heads-up.

- `model/reminder.h`: `get_reminder`.
- `service/ha_notifier.h`: the reminder and heads-up to Home Assistant's notify action, once per day per kind (NVS
  `ha_notify`), and the stats sensors (`history/model/ha_stats.h`) with their refusal. The app asks it
  (`app/service/ha_notices.h`).

Host tests: `tests/host/reminder/`.
