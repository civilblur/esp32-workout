# history

Done sessions, weekly target, the home heat map, last and best per exercise, the cached graph points.

Built so far:

- `model/training_settings.h`: the training settings (the `settings` record) and the seed.
- `model/training_state.h`: everything the seeds and the journal say, typed.
- `service/training_store.h`: the state on the main loop and every write. The state changes only after the journal
  confirmed the write; one write at a time (`busy`).

Host tests: `tests/host/history/`.
