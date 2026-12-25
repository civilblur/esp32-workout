# Exercise how-to: design

2026-12-25. Owner: "add description on how to perform each exercise". Built unattended (no questions); the rulings
below are the controller's and this worker's, logged so they can be reversed.

## Intent

Every exercise carries a short description of how to do it (setup, the movement, the key cues, one common mistake),
readable during a session on the board and in the web app, and editable in the web app. The seeded exercises come
with one written for them. The owner's own **note** (GLOSSARY "Exercise note") stays what it is: their own cue,
separate from the how-to.

## The field

`exercise.data.how`: plain text, up to **600 bytes of UTF-8** (the project counts text limits in UTF-8 bytes, as the
name's 40 and the note's 160; the seed text is ASCII, so bytes are characters there). One step per line; the steps
carry their own numbers (`1. …`), so the text is shown as written, line breaks kept, and nothing is parsed out of it.

- **Optional everywhere.** A record without `how` is valid on the device, the server and the web app: it reads as
  empty. The device and the web app write `how` as a string (empty when none), as they write `note`.
- **The server** keeps `data` opaque as before. A web write (`POST /api/v1/records`) of an `exercise` whose `how` is
  present and is not a string, or is over 600 bytes, is refused with 422 `invalid_record` `bad_how` (null counts as
  none). A device push is not checked for it: the device never makes one (it does not edit `how`), and a sync batch is
  never refused for a data field.
- **The device** reads `how` (absent: empty) and writes it back unchanged; it shows it, it does not edit it.

## The seed: a seed revision

The seed is applied on every start by the conflict rule, and a changed seed record under the same id used to be a
full tie (time 0, the seed writer), so it never reached a database or a board that already held it
(`protocol/README.md` "Seed data"). The how-to text has to reach the owner's running server and their paired board.

Ruling: a seed record's `changed_at_ms` is its **seed revision**: 0 at first, raised by one each time the seed record
changes. The 15 exercises get `how` and revision 1. Then:

- a database or a device holding the revision-0 seed version takes revision 1 (later time wins), and the server
  bumps its change number, so paired boards pull it;
- any real edit or hide (a real time, far above 1) still wins over it, so **an exercise the owner already edited keeps
  its edit and gets no how-to from the seed**; they can paste one in the web app;
- the device's built-in seed (revision 1) beats the revision-0 seed versions it pulled before, at once, before its
  next pull.

### Approaches considered

1. **Seed revision (chosen):** one number per record, no new ids, the conflict rule unchanged.
2. **New slugs** (the old rule: "add a new slug and hide the old record by a real edit"): new ids would break every
   routine's `exercise_id` and split each exercise's logged history in two. Rejected.
3. **Merge on seed** (the server fills `how` into a stored version that lacks it): the server would write a version
   the owner never made, racing an unpushed device edit. Rejected.
4. **A built-in how-to table by picture slug** (not in the record): the text could not be edited, and a renamed or new
   exercise could not have one. Rejected.

## Where it shows

The field is labelled **STEPS** wherever it is labelled (board and web; the web's error is "Steps: too long,
600 bytes at most"); "How to" names only the how-to layer and the controls that open it. The **note** is the owner's own
reminder ("seat at 4"), the steps are how the movement is done; NOTE always comes before STEPS.

| Surface | What |
| --- | --- |
| Board, session screen | The how-to button (already there) opens the **how-to layer** (GLOSSARY), a look layer headed "HOW TO · <EXERCISE NAME>", × its only exit. It holds the picture (120 px) with the owner's note beside it under NOTE, then STEPS, the how-to text at full width, as written. Without a note the NOTE block is left out and STEPS stands beside the picture. Without steps: "No steps yet. Add them in the web app." The body scrolls, a 2 px thumb at its right as on the exercise editor. |
| Board, exercise editor | A **How to** row under Note, marked with the session screen's how-to icon (not ›: it opens a look, not a choice); its value counts the steps (non-empty lines), "5 steps", or "None". A tap opens the same how-to layer. Not edited on the board (the web app is the full editor; 600 bytes on the board's keyboard is not worth it). |
| Web, Exercises | NOTE (placeholder "Your own reminder, e.g. seat at 4"), then a STEPS text area (10 rows, one step per line) with its limit; SAVE refuses over 600 bytes and says so. |
| Web, routine editor | The selected exercise's panel (wide) and the phone's exercise sub-view edit STEPS as they edit NOTE: the same field, in the routine's draft, written on the routine's SAVE. |

The 232 px picture of the first how-to layer shrinks to 120 px (the web editor's size), so the note fits beside it.

Mockups: `SessionHowTo.dc.html`, `SessionHowToSteps.dc.html` (no note), `ExerciseEdit.dc.html`,
`WebExercises.dc.html`, `WebExercisesEditPhone.dc.html`, `WebRoutineEditor.dc.html`,
`WebRoutineEditorExercisePhone.dc.html`.

### Review rulings (2026-12-25)

A UX review of the mockups ran before the build; the controller ruled on its findings: STEPS as the field's one label
(1); note and steps say different things, and the mockups' examples do not repeat each other (2); the routine
editor's panel edits STEPS, not read only (3); no NOTE block without a note (4); NOTE before STEPS everywhere (5); the
How to row's icon and count (6); the 2 px thumb (7); the phone sub-view mocked (8); a 10-row STEPS area (9); the
layer's header names the exercise (10).

### Review of the built screens (2026-12-25)

`caw-ux-review` on the board's sim shots (dark, light) and the web walk's screens at 1280 and 390. Fixed:

- The layer's steps were one block of text: each step is now its own line, 8 px apart, its number (as written:
  `split_steps` reads "1." or "1)" off the line's start, nothing is renumbered) hanging left of its wrapped lines.
- The layer's title cut a long name's end ("SHOULDE…"): it now takes two lines before it is cut.
- The web's "up to 600 characters" hid that the limit counts bytes: under STEPS a live count, "One step per line ·
  331 of 600 bytes", counted as the server counts it (`HOW_BYTES`); over it, "Steps: too long, 600 bytes at most".
- Characters the board cannot draw: the board's body font draws Latin-1, Latin Extended-A and a few symbols; anything
  else (an emoji, CJK) it leaves out. `firmware/tools/check_glyphs.py` writes the font's ranges to
  `server/web/src/model/boardGlyphs.ts` (and fails while it is stale), and the STEPS field names those characters
  under it, without blocking SAVE.

Dismissed, with reasons:

- Number the steps by their place instead of typing "1.": the field is shown as written (above); the owner may write
  a line without a number, and a renumbering board would show numbers the web text area does not. The count is of
  lines, and the board hangs the typed number, so a stale number shows as typed, not hidden.
- Label the editor's row "Steps": ruling 1 keeps "How to" for the controls that open the layer; the value ("5 steps")
  says what is in it.
- STEPS always under the picture: ruling 4 puts it beside the picture when there is no note, so the layer has no
  empty half.

## Not here

Editing `how` on the board; pictures or video per step; the web session's how-to layer (plan 5b builds the web
session).
