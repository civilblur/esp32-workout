# exercises

Exercise definitions, muscle groups, synergistic and antagonistic pairs.

- `model/exercise.h`, `muscle_group.h`: the exercise and the 12 groups (the protocol's keys).
- `model/exercise_record.h`: the `exercise` record's data; keys it doesn't know are written back.
- `model/seed_exercises.h`: the 15 of `protocol/seed.json`.
- `model/weight_text.h`: grams as kg text.

Host tests: `tests/host/exercises/`.
