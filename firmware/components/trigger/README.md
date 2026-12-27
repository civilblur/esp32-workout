# trigger

Trigger buttons: each runs a Home Assistant script, scene, automation or button; one is the workout music trigger. Copied in part from esp32-music-display `components/trigger`.

- `model/trigger_record.h`: the `trigger` record (protocol/README.md), the list of buttons shown, the workout music one.
  The records are kept by `history::TrainingState`.
- `model/trigger_call.h`: the Home Assistant service call of an entity, by its domain.
- `service/trigger_service.h`: runs a button (done, unreachable or refused), and the auto workout music once per
  session (the session's id in NVS `trigger`).

The buttons on screen are not built yet. Plan:
`docs/superpowers/specs/2026-12-24-workout-app-design.md` → "Home Assistant: reminders, stats, triggers".
