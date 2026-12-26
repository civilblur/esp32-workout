# trigger

Trigger buttons: each runs a Home Assistant script, scene, automation or button; one is the workout music trigger. To copy from esp32-music-display `components/trigger`.

- `model/trigger_record.h`: the `trigger` record (protocol/README.md), the list of buttons shown, the workout music one.
  The records are kept by `history::TrainingState`.

The service call and the buttons on screen are not built yet. Plan:
`docs/superpowers/specs/2026-12-24-workout-app-design.md` → "Home Assistant: reminders, stats, triggers".
