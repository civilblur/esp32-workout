# exercises

Exercise definitions, muscle groups, synergistic and antagonistic pairs.

- `model/exercise.h`, `muscle_group.h`: the exercise and the 12 groups (the protocol's keys).
- `model/exercise_record.h`: the `exercise` record's data; keys it doesn't know are written back.
- `model/seed_exercises.h`: the 15 of `protocol/seed.json`.
- `model/weight_text.h`: grams as kg text.
- `model/muscle_colours.h`, `muscle_map.h`, `exercise_picture.h`: the group colours, the body map and the built-in
  pictures as vector data (`ui_kit/vector_drawing.h`; the `.inc` files come from `tools/make_pictures.mjs`).
- `ui/muscle_icon.h`: the muscle icon and the exercise picture as widgets.

Host tests: `tests/host/exercises/`.
