# session

Doing a routine: logging sets, rest timer, dumbbell view.

Built so far:

- `model/session.h`: a session and a logged set.
- `model/equipment.h`: handles and weight chips, and the seeds.
- `model/session_record.h`: the `session`, `set`, `weight_chip` and `handle` records' data.
- `model/session_rules.h`: what counts, the running session (2 h), logging a set, the prefill.
- `model/rest_timer.h`: the rest countdown from the last set's record time.

Host tests: `tests/host/session/`.
