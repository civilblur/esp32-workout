# history

Done sessions, weekly target, the home heat map, last and best per exercise, the cached graph points.

Built so far:

- `model/training_settings.h`: the training settings (the `settings` record) and the seed.
- `model/training_state.h`: everything the seeds and the journal say, typed.
- `model/stats.h`: what the STATS tab shows (ranges, top sets, sets per muscle group), counted as the server does.
- `model/training_days.h`, `model/heat_map.h`, `model/home_summary.h`: the training days, the home heat map and what
  HOME says about the history (the running session too).
- `ui/stats_view.h`, `ui/stats_screen.h`: the STATS tab (its view and words in `stats_view_copy.cpp`) and its
  exercise picker; the chart and the bars are ui_kit widgets.
- `model/ha_stats.h`: the stats sensors' `POST /api/states` bodies (the last session, training days this week).
- `service/training_store.h`: the state on the main loop and every write. The state changes only after the journal
  confirmed the write; one write at a time (`busy`). `store_pulled` writes and applies the records sync pulled
  from the server that are newer than the kept ones (one `pulled` append, no R9 bump).
- `service/load_training.h`: the seeds and the journal into the training store, once at the start.
- `ui/home_view.h`, `ui/home_screen.h`: the HOME screen (the readouts, the heat map, the split bar) and its OTHER
  ROUTINE layer (the words come from
  `app/ui/home_view_copy.h`).

Host tests: `tests/host/history/`.
