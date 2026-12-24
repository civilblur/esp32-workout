# session

Doing a routine: logging sets, rest timer, dumbbell view.

Built so far:

- `model/session.h`: a session and a logged set.
- `model/equipment.h`: handles and weight chips, and the seeds.
- `model/session_record.h`: the `session`, `set`, `weight_chip` and `handle` records' data.
- `model/session_rules.h`: what counts, the running session (2 h), logging a set, the prefill.
- `model/rest_timer.h`: the rest countdown from the last set's record time.
- `model/dumbbell_load.h`: the chips to load on one dumbbell for a weight, and what can be loaded instead.

- `ui/session_view.h` (no LVGL, `src/ui/session_view_copy.cpp`) and `ui/session_screen.h`: the session screen. Its
  controller is `components/app/src/ui/session_controller.cpp`.
- `ui/dumbbell_view.h` (no LVGL): the dumbbell layer's words. The dumbbell and how-to layers are opened with the
  functions in `ui/session_screen.h` (`dumbbell_layer.cpp`, `how_to_layer.cpp`).

Host tests: `tests/host/session/`.
