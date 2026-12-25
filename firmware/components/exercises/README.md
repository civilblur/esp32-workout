# exercises

Exercise definitions, muscle groups, synergistic and antagonistic pairs.

- `model/exercise.h`, `muscle_group.h`: the exercise and the 12 groups (the protocol's keys).
- `model/exercise_record.h`: the `exercise` record's data; keys it doesn't know are written back.
- `model/seed_exercises.h`: the 15 of `protocol/seed.json`.
- `model/weight_text.h`: grams as kg text.
- `model/muscle_colours.h`, `muscle_map.h`, `exercise_picture.h`: the group colours, the body map and the built-in
  pictures as vector data (`ui_kit/vector_drawing.h`; the `.inc` files come from `tools/make_pictures.mjs`).
- `ui/muscle_icon.h`: the muscle icon and the exercise picture as widgets.
- `ui/exercise_edit_view.h` (pure), `ui/exercise_edit_page.h`: the exercise editor and its Equipment, Handle and Primary
  group layers. Words: `app/ui/exercise_edit_view_copy.h`; the controller is in the app slice.
- `ui/how_to_layer.h`: the how-to layer (picture, note, steps), from the session screen and the exercise editor's How
  to row. Words: `make_how_to_view` in `app/ui/exercise_edit_view_copy.h`.

Host tests: `tests/host/exercises/`.
