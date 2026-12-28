# trigger

Trigger buttons: each runs a Home Assistant script, scene, automation or button; one is the workout music trigger. Copied in part from esp32-music-display `components/trigger`.

- `model/trigger_record.h`: the `trigger` record (protocol/README.md), the list of buttons shown, the workout music one.
  The records are kept by `history::TrainingState`.
- `model/trigger_call.h`: the Home Assistant service call of an entity, by its domain.
- `service/trigger_service.h`: runs a button (done, unreachable, no answer in 10 s, or refused), and the auto workout
  music once per session (the session's id in NVS `trigger`), telling its caller as it runs and answers (R44).

- `ui/trigger_views.h`: what the trigger buttons' screens show, as plain data (Settings' row, the trigger buttons
  page, a button's page and its draft, RUNS' picker, a tap's words on MUSIC and in the media bar); host-tested.
- `ui/trigger_pages.h`: the trigger buttons page and a button's page (LVGL). Their controller is
  `app/src/ui/trigger_settings_controller.h`; MUSIC's TRIGGERS row and the media bar's WORKOUT MUSIC button are the
  media slice's (`docs/features/music.md`).

Spec: `docs/superpowers/specs/2026-12-24-workout-app-design.md` → "Home Assistant: reminders, stats, triggers".
