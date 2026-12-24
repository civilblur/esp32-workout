# routines

Routines, routine types, variants, rotation.

- `model/routine.h`: a routine, its variant block, the list of one session; the rotation.
- `model/routine_record.h`: the `routine` and `rotation` records' data.
- `model/routine_draft.h`: the routine editor's draft and the records its SAVE writes.
- `model/seed_routines.h`: Routine A, Routine B and the rotation of `protocol/seed.json`.
- `ui/routines_view.h` (pure), `ui/routines_page.h`: the ROUTINES tab. Its words are filled in by
  `app/ui/routines_view_copy.h`.

Host tests: `tests/host/routines/`.
