# Routines

The ROUTINES tab, the routine editor and the exercise editor. Terms: GLOSSARY "Draft", "Exercise editor", "Toggle".

## What it does

- ROUTINES: the rotation's tags with the next one marked, then every routine with its type, variants, muscle groups and
  when it was last done. A routine without a visible exercise is left out of the rotation line and is never next.
- A tap on a routine opens its editor; ADD ROUTINE asks for a name first. Routines are started from HOME.
- Routine editor: name, type, the exercises with sets × reps, the variants; REORDER, ADD EXERCISE (pick one or NEW
  EXERCISE), ADD VARIANT, DELETE ROUTINE (asks first).
- REORDER (reads DONE while on): every row shows a drag handle (GLOSSARY) instead of its chevron and takes no edit
  tap. A press on the handle, or a long press on the row, lifts it; it follows the finger within its own list (the
  main list with the variant block, or its variant), the others slide to open the gap, the page scrolls by itself near
  its top or bottom edge, and the release drops it there (DESIGN-LANGUAGE "Reorder by drag").
- Exercise editor (a tap on an exercise): sets, reps and rest in this routine; name, equipment, handle (dumbbells),
  primary and secondary groups, note; How to (the steps' count, or None, and the how-to icon), which opens the how-to
  layer to read the steps (they are edited in the web app); REMOVE FROM this routine; DELETE EXERCISE (asks; it is hidden everywhere but
  the STATS picker, its logged sets stay).
- The rotation is shown, not edited (the web app will). A new routine joins no rotation.

## Files

`firmware/components/routines/` (`model/routine_draft.h`, `ui/`), `exercises/` (`ui/exercise_edit_*`),
`app/src/ui/{routines,routine_edit,exercise_edit}_controller.{h,cpp}` and their `*_view_copy.cpp`. Host tests:
`tests/host/routines/`, `exercises/`, `app/`.

## Rules

- A drop moves the row in the draft like any edit (`routines::drop_item`); a cancelled drag (an input reset) changes
  nothing, and a drop the editor refuses (a save under way) puts the rows back in the draft's order. A variant of one
  exercise shows no drag handle. Where it lands and the auto-scroll are `ui_kit/reorder_plan.h` (host-tested);
  `ui_kit::make_reorderable` only moves the rows.
- Every edit changes the draft. SAVE writes the changed exercises and the routine in one append; a refusal keeps the
  page and says so. Back with unsaved changes asks. DELETE ROUTINE writes at once, without the unsaved edits.
- SAVE needs a change, a name and an exercise; after DELETE EXERCISE no exercise is needed. REMOVE FROM on a
  routine's only exercise leaves SAVE off.
- Sets 1 to 10, reps 1 to 100, rest 0 to 600 s in steps of 15. Names up to 40 bytes.
- An empty variant is dropped on SAVE.
- The exercise picture and a custom dumbbell count can't be edited on the device.

## Sim scenarios

`routines`, `routines.empty_rotation`, `routines.next_day`, `routines.many`, `routine_edit` and `routine_edit.*`
(`bottom`, `order`, `drag`, `drag_scroll`, `drag_variant`, `drag_cancel`, `reorder_one`, `add`, `type`, `discard`,
`save`, `save_failed`, `read_only`, `new`, `delete`), `exercise_edit` and `exercise_edit.*` (`bottom`, `primary`,
`equipment`, `note`, `howto`, `delete`, `new`, `long_names`).
