# Design language

Owner, 2026-12-24: simple, elegant sci-fi, with the vibe of the devices and computers in the anime *Psycho-Pass*: a
near-future Japan look, but far calmer in colour than esp32-music-display's NERV style. Dark and light mode.
Inspiration only: no logos, names or art from the show.

## What Psycho-Pass's interfaces look like (the reference)

- **Holographic panels:** flat, translucent rectangles floating over the scene, thin 1 px outlines, corners cut at
  45°, small bracket marks at the corners instead of full borders.
- **Cool, low-saturation palette:** cyan / aqua and pale blue on dark navy or near-black; white text; colour is used
  sparingly, as a signal, never as decoration.
- **Readouts:** big thin numbers (the Dominator's "crime coefficient" readout style), small uppercase labels above
  them, monospaced digits, units small and dim.
- **Bilingual labels:** a tiny Japanese or katakana tag beside an English label (e.g. `ROUTINE ルーティン`), as on the
  show's office screens and scanners.
- **Scales and hues:** the "hue check" bar, a smooth gradient scale with a marker, for a value within a range.
- **Data density, calm motion:** many small readouts in a grid, thin dividers, slow fades and line-draw-in
  animations; no flashing, no glitch effects.

## Our rules

| Element | Dark mode | Light mode (owner) |
| --- | --- | --- |
| Background | near-black navy `#0B1016` | white `#FFFFFF` |
| Primary text | white `#F2F5F7` | black `#0A0A0A` |
| Accent | cyan `#5FD4E6` | the same cyan hue (191°) at full saturation, darkened only as far as contrast needs: marks `#009DBF` (3.2:1), text `#00809C` (4.6:1). Owner 2026-12-24: keep it close to the dark accent, and vivid: small elements must not look grey. |
| Lines, dividers | cyan at 30 % | `#009DBF` at 50 % |
| Dim text | 62 % white, opaque `#9A9EA2` | 62 % black, opaque `#676767` |
| Warning (reminder, refusal) | soft amber `#E6B35F` | amber `#9A6417` |
| accent_text | cyan `#5FD4E6` | `#00809C` |
| accent_fill | cyan at 12 %, opaque `#15282F` | `#E0F3F7` |
| off (scroll thumb, tracks, disabled marks) | `#3E4248` | `#C9C9C9` |

Opaque values: the panel has no alpha, so every blend is precomputed on the background. Lines are `#244B54` (dark) and
`#80CEDF` (light). No red, green or blue: an error uses the warning colour. No shadows, no gradients, radius 0. (One exception: the
boot screen, below.)
Pressed (button, row, key, tab): `accent_fill`.

Hex values are a first proposal; contrast is checked on the board (the panel shows colours differently from a Mac).

- Primary colours are black and white; the accent marks only what matters now (the suggestion, the active set, the
  sync state).
- Thin outlines (1–2 px), cut corners, corner brackets; filled panels only at low opacity.
- One display font, thin and geometric, with tabular digits for numbers. Japanese tags are a small fixed set of
  glyphs pre-rendered, not a full CJK font. The media metadata (song title and artist) also draws CJK, from GNU
  Unifont (GLOSSARY "CJK fallback"; the type rule under "Type scale and spacing").
- Big numbers for what you read from across the room: days since the last session, the current set's weight and reps.
- Motion: fades and line draws, 150–300 ms; nothing loops while idle (saves redraws, see
  `docs/foundations/rendering.md`). The boot screen's rings are the one exception (below). One named exception for
  moving rows: while a row is dragged (below, "Reorder by drag"), the other rows slide to open its gap and the dropped
  row settles into it, 150 ms ease-out, whole pixels, only while the finger is down or settling. A second named
  exception, the dumbbell view's plates (owner 2026-12-26: "Add animation to when adjusting the dumbbell weight";
  mockup `docs/mockups/dumbbell-motion.html`): when the load changes, the plates both loads share from the grip stay
  and move to their new places; the rest slide off at the sleeve's outer end and fade (gone before they are dropped)
  in the first 150 ms, then the new ones slide on there and fade in during the last 150 ms. One run of 300 ms,
  ease-out, once. The end collar never stands over a plate drawn: it steps out ahead of plates going on and comes back
  in after the ones coming off. A change while they move starts from what is shown: nothing jumps or queues, and the
  end is exact. Figures and words change at once (no counting). Only the drawing redraws. The board has no
  reduced-motion setting. The web app's richer motion is below ("Motion (web app)").

## Home screen (owner 2026-12-25: "a lot more tidy … caring about the full picture")

One composed screen, top to bottom (mockup `Home.dc.html`):

- **THIS WEEK** is HOME's `hero` (96 px, accent, the target `/ 2` as its unit): the number the screen exists for.
- **LAST SESSION** beside it in `readout` (a figure; the words "Today" and "None yet" in `item`, so only figures read
  big, on the figure's baseline in its 44 px line, so the notice under them stands where it does under a figure). Its
  column starts on the first heat-map month at least 32 px right of the hero (SEP with the demo), so LAST SESSION's
  label lines up with that month's; with no month that far, 32 px after the hero. Under it, 8 px apart, the one
  notice: a storage problem first, else the reminder or its heads-up (label over a one-line text, warn). The column
  stays within the hero's height, so the heat map never moves. A due reminder turns LAST SESSION's figure warn (its
  unit stays dim) and its notice says what to do, REMINDER / "Train today", never the days again.
- **Heat map** across the width, 24 px under the readouts: as many weeks as reach the right margin (21 with the demo
  on 24 December), squares stay 10 px; a first month left narrower than its name is left out whole.
- **Split bar** (GLOSSARY) at the foot, full width with its line over it, 72 px, 8 px above the tab bar: the label
  (NEXT, IN PROGRESS) with the reason or the running session's sets at that line's end (label style, dim; a reason
  too long for the line gives its one-group form, else none: our words are never cut), over the routine in `item` and
  its variant tag in accent. No chevron on the main part: the whole part is the target. After a divider, a 56 px part
  with the down chevron (STATS' picker glyph: a choice opens) opens OTHER ROUTINE, which lists the other startable
  routines, never the bar's own; without one the part isn't there. A journal that can't take a set dims the name and
  the main part takes no tap; the chevron part still opens OTHER ROUTINE (to look at the session screen). No muscle
  figures, no button words.

## Reminder takeover (owner 2026-12-28: "take over the screen at large, so that it requires a manual tap to dismiss it")

The day's reminder or heads-up over the whole board (mockup `ReminderTakeover.dc.html`; GLOSSARY "Reminder
takeover"), over the status and tab bars too, on the background colour. One block, centred in the room above the
button: LAST SESSION over its days at the hero's size (`numeral`, warn when the reminder is due, the unit dim as on
HOME), then HOME's notice grown: its label (REMINDER, HEADS-UP) over its line in `title`, both warn for either kind,
as on HOME. Its one action, DISMISS (filled), full width at the foot, 20 px from the edges; a row tall (56 px), not the
48 px button: one deliberate target for a screen tapped from across the room. No header band, no ×, no tap anywhere
else: a press beside DISMISS does nothing. It appears and goes at once (no motion), and HOME's quiet notice under LAST
SESSION stays after it. UX review 2026-12-28 (no header band; the whole notice warn; the block centred).

## Reorder by drag (owner 2026-12-25: "can you make reorder drag and drop instead? for exercises")

The routine editor's REORDER (mockup `RoutineEdit.dc.html`, states `order` and `drag`):

- REORDER reads DONE (a check icon) while on; DONE leaves the mode. Both are plain buttons (separator outline, label
  words, no fill), so SAVE stays the one filled button (ruling 2026-12-25, after the UX review). In the mode the rows
  take no edit tap; each keeps its value (`3 × 8`, `B1 or B2`) and shows the drag handle (GLOSSARY)
  where the chevron was: Material's six-dot `drag_indicator` in `dim`, right-aligned in a 48 px target. A list of one
  row (a variant of one exercise) gets no handle: it has nowhere to go; an empty 48 px slot keeps its value on the
  other rows' edge.
- A press on the handle lifts the row at once; a long press anywhere on the row too; a plain swipe still scrolls. One
  row at a time per list: a press in another variant does nothing until the dropped row has settled (150 ms).
- The lifted row: `accent_fill` (opaque, so the rows sliding under it don't show) with a 2 px `accent` outline on its
  box's edges, drawn over its contents (nothing inside it moves), its handle in `accent_text`, drawn over the others. No
  shadow, no growing, no gradient. It follows the finger 1:1 and stops at its own list's first or last slot (the main
  list with the variant block, or its variant); the others slide to open the gap where it would land, an empty ruled
  row.
- Near the page's top or bottom edge (one row, 56 px) the page scrolls by itself, faster nearer the edge, only toward
  the edge the finger moved to, and no further than shows the end of the row's own list (its variant, not the next).
- Release drops the row into the gap; the order goes into the draft, so "Unsaved changes" shows beside SAVE. The dropped
  row looks like every other one: its new place is the feedback. An input reset (LVGL's `INDEV_RESET`) or a lost press
  (`PRESS_LOST`, which LVGL 9.2 practically never sends to a held, non-scrolling row) cancels: the row slides back and
  nothing changes. A screen change does not end the press (`lv_screen_load` leaves the input device alone): the row
  drops on release as usual. A page rebuilt or deleted mid-drag ends it with nothing reported.

## Boot screen exception

The boot screen (GLOSSARY "Boot screen", mockup `Boot.dc.html`) is the one place that may break the rules above, for
the Psycho-Pass scan look the owner asked for; nothing else in the app may copy these:

- its own background, darker than bg (`#060A0F` dark), so the glow reads;
- red-magenta (`#FF4F7B` dark, `#C8104A` light), only for the safe start's state;
- shadows: the one blurred circle behind the coefficient (dark only) and START AGAIN's glow;
- one gradient: the scan band's 2 stops (transparent to 12 % cyan);
- motion that loops: the rings turn and the band runs only while a boot line is pending, then stop for good.

The colours are `BootRgb` in `ui_kit/palette.h`. Not yet confirmed by the owner (docs/RESUME.md).

## Home screen sketch (first proposal; superseded by the heat map home in the design spec, "Home screen: heat map")

```
┌──────────────────────────────────────┐
│ 12:40                   ◦ SYNCED  ☾  │
│                                      │
│  NEXT  次                            │
│  ╱ ROUTINE B · B1                    │
│    Deadlift + shoulder push/pull     │
│    back, legs rested 3 days          │
│                          [ START ▸ ] │
│ ──────────────────────────────────── │
│  WEEK 週        LAST 前回            │
│  ◔ 1 / 2        2 DAYS               │
│ ──────────────────────────────────── │
│  ◀◀   ▶❚❚   ▶▶     media player     │
└──────────────────────────────────────┘
```

## Type scale and spacing (owner review, 2026-12-24)

The owner: the font and colours are fine; the sizes, the spacing and how text is put together were not. The first
mockups used 16 sizes from 9 to 96 px. From now on only these:

### Device (480 × 480)

| Style | Size / weight | Case, tracking | For |
| --- | --- | --- | --- |
| `label` | 12 px / 500 | UPPERCASE, 0.14em, `c.dim` | Section labels and the label above a value. Never below 12 px. |
| `body` | 16 px / 400 | Sentence case, 0 | Details, reasons, list sublines |
| `item` | 20 px / 400 | Sentence case, 0 | List row titles, exercise names in lists |
| `button` | 15 px / 500 | UPPERCASE, 0.12em | Button text; buttons 48 px tall |
| `title` | 28 px / 300 | UPPERCASE, 0.04em | One per screen: the routine or exercise name |
| `readout` | 44 px / 300 | Tabular digits | Key numbers (this week, last session, reps) |
| `hero` | 96 px / 300 | Tabular digits | The one number a screen exists for (the set's weight, the rest countdown, HOME's THIS WEEK). At most one per screen. |

Units sit on the number's baseline in `body` size, `c.dim` (`8 KG`, `2 DAYS AGO`).

CJK in the media metadata (owner 2026-12-29: "the music metadata needs to support displaying CJK too"; GLOSSARY "CJK
fallback"): Chinese, Japanese and Korean characters draw from GNU Unifont's 16 px glyphs, in the line's colour,
centred between the Latin line's accented capitals and its descenders on the same baseline. Sizes: beside `body`
16 px (Unifont's own grid, crisp), beside `title` 24 px (1.5×, each Unifont pixel 2 × 2 px, so every stroke has one
even weight; UX review 2026-12-29: a box filter drew strokes half full, half grey). The title's upper-casing leaves
them as they are. An emoji draws nothing; any other character in no font (rare Han, anything beyond Unicode's first
plane) shows U+FFFD as a dotted square in a full-width cell (a solid one reads as the kanji 口), never LVGL's box. Only the song's title and artist have the fallback (`ui_kit::use_cjk_fallback`); every
other text is the copy table's English.

### Web app

`label` 12, `body` 15, `item` 18, `button` 14, `title` 32, `readout` 40, `hero` 72; same weights and cases.

A stepper's unit stands in its label, not beside its number (owner 2026-12-27: "you can move the kg out to
'weight (kg)' instead, and you won't have to change the font size of the inner number"): `WEIGHT (KG)`,
`ENTERED (KG)`, `WEEKLY TARGET (DAYS)`; the value shows only the number, at one size, and is read out with its unit
("8.25 kg"). Readouts keep their unit on the number's baseline, except a readout right under a stepper of the same
quantity, which follows it (DUMBBELL LOAD's `LOADED (KG)` under `ENTERED (KG)`).
On the board too for weight (owner 2026-12-29: "The adjustment for placing "kg" in "weight (kg)" label should also
reach the board"): the session's `WEIGHT (KG)`, a handle's `Weight (kg)` (Settings → Equipment) and the dumbbell
layer's `ENTERED (KG)` and `LOADED (KG)` (UX review 2026-12-29), showing the numbers only. Beside the session's stepper the label has 88 px, so it wraps at its space onto a second line
(`WEIGHT` / `(KG)`, the dumbbell glyph after it).

### Spacing

- Spacing steps only: 4, 8, 12, 16, 24, 32 px.
- Device screen margin 20 px left and right; every text block starts on that 20 px line (one left edge per column).
- Label → its value: 4 px. Between groups: 16 px. Between sections: 24 px or a 1 px divider with 12 px each side.
- List rows at least 56 px tall, text vertically centred; numbers in a row right-aligned on the right margin.
- Status bar 32 px; nav or session bar 56 px; that leaves 392 px for content.

### Putting text together

- A value always has its label **above** it, left-aligned with it; never label and value side by side in one line
  of the same size.
- One line says one thing. No `·`-chains of three or more facts; split them into label/value pairs or drop one.
- Hierarchy reads top-down: title → hero/readout → body → label-level details.
- Numbers in a column share a right edge and tabular digits.

### Cut corners

Drawn as two layers so the diagonal has its line: an outer box filled with the line colour and clipped
(`clip-path: polygon(0 0, calc(100% - 16px) 0, 100% 16px, 100% 100%, 0 100%)`), and an inner box 1 px inset, filled
with the background and clipped the same way (corner 15 px). Never `border` + `clip-path` (that cuts the line).

## Muscle group icons (owner, 2026-12-24)

A body map in the same thin-line style: an angular figure, front or back view (36 × 36 units). The exercise's
primary group is filled solid in its group colour (below), secondary groups in the same colour at 50 % with a solid
outline, the rest outlined. One exercise: the view that holds its primary group. A routine: front and back side
by side. Mockup component: `docs/mockups/project/MuscleIcon.dc.html`; sheet: `MuscleIcons.dc.html`.

Where a muscle group is picked (the web's PRIMARY options and SECONDARY chips, owner 2026-12-27: "use the icons we
have to highlight the muscle group"), each option shows its group alone on the body map, solid in its colour, the view
that holds it: 32 px in a select's row, 24 px in a chip. There it names the group (the label beside it says which), so a
chip that is off still draws it solid: the chip's fill and line are the only "selected" sign.

## Equipment icons (owner, 2026-12-27: "Equipment option can also get their own icons in the menu")

One line icon per kind of equipment, in the web's icon style (24 × 24 field, 1.5 line, straight strokes, no fill;
`SbIcon`; mockup `docs/mockups/web-followups-2.html`):

- **Dumbbell**: a short grip between two plates a side, big inside, small outside (the session form's dumbbell).
- **Barbell**: a long bar running past thin plates near its ends: the long grip and the sleeves tell it from the
  dumbbell.
- **Bodyweight**: a standing figure, arms out, with the exercise pictures' hexagon head.
- **Machine**: a frame with a cable from its top down to a weight stack.

They stand before the equipment's name where it is picked or listed (EQUIPMENT's options and field, the exercise list's
equipment column), in the text's colour; every dumbbell option (each handle) takes the dumbbell.

## Muscle group colours (owner, 2026-12-24: "set a different color for the chest, back, etc")

Each muscle group has its own colour, the same in the body map, the Stats rows and the web charts. Six hues, checked
with the dataviz validator (adjacent pairs pass for colour-blind readers in both modes, in this order); each hue serves
a front-view group and its back-view partner, which takes the hue's second step.

| Hue | Front view (step 1) | Back view (step 2) | Dark | Light |
|---|---|---|---|---|
| Blue | Shoulders | Traps | `#3D9BFF` | `#0066E6` |
| Orange | Chest | Back | `#FF6F1F` | `#E85500` |
| Violet | Abs / core | Glutes | `#A58CFF` | `#5B2EE6` |
| Yellow | Forearms | Calves | `#FFBF1A` | `#C98500` |
| Magenta | Biceps | Triceps | `#FF4D9A` | `#C8006A` |
| Green | Quads | Hamstrings | `#26D158` | `#00A832` |

- Harsh on purpose (owner): the colours sit in small areas (6 px bars, 28 px icons), so they are full-strength
  hues, brighter than the validator's even-weight band in dark mode; light mode passes every check, all ≥ 3:1 on white.
- Step 2: the hue mixed 30 % toward `#F2F5F7` (dark) or `#0A0A0A` (light).
- Main sets: the solid colour (web charts may run it top-down to 70 %). Helping sets: the colour at 50 %; in the body
  map a helping group is filled at 50 % with a solid outline.
- Text stays in the text colours, never the group colour; the group name always sits beside its bar, so colour is
  never the only label . Legends (MAIN / HELPING) stay neutral.
- The accent cyan is never a group colour: it stays "this week / selected".
- Device: no alpha blending is needed on the panel; the 50 % steps are precomputed RGB565 colours.

## Exercise pictures (owner, 2026-12-24: picked the wireframe style, approved the feet-end view)

- One skeleton for every exercise, 120 × 120 units, floor at 113. Frame: a faint grid (10 units), accent corner
  brackets, a floor line with ticks.
- Start pose: dashed (`3 2`), the text colour at 55 %. End pose: the accent: a tapered torso outline with a faint fill,
  2.5-unit limbs, a hexagon head, diamond joints. Motion: a dotted accent arc with an arrowhead.
- The weight is a target in the text colour (ring, centre dot, crosshair ticks); its start position a dashed ring.
- Side view (facing right) for moves that go up, down or forward. **Sideways moves** (flies, lateral raises, reverse
  raises, Russian twists) and shrugs are drawn **from the front or the feet end**, so the movement shows; the side
  view hides it.
- Sizes: 120 px everywhere: the device's HOW TO layer (beside the note), the web editor and the web session layer.
- Where it shows: the session's HOW TO layer (the how-to button next to the set count opens it: picture, note and
  steps; a look layer, × only exit), also opened read only from the exercise editor's How to row. Where it's set: the
  web routine editor's SELECTED EXERCISE (built-in, or UPLOAD IMAGE); the device can't upload, so its exercise editor
  has no picture row.
- Mockups: `ExercisePicture.dc.html` (component), board `ExercisePictures.dc.html`.

## A running session (owner, 2026-12-24)

While a session runs, the status bar on every screen shows a tappable `● ROUTINE B · B1` in the accent colour that
returns to the session, and the home card reads `IN PROGRESS` with `BACK TO SESSION`. The session screen's top bar
has `‹ HOME`; leaving never ends the session (it ends 2 h after the last logged set).

## Settings rows (owner, 2026-12-24: tiles were "forced to focus on aesthetic instead of function")

- Settings are short lists, read top to bottom: setting name left (body 16), current value right. No tiles. The
  board's tab is a list of groups (owner 2026-12-29: "using drill downs instead of having everything flat"; GLOSSARY
  "Settings group"): each row names a group and sums it up in words that say what each part is (`Rings 10 s ·
  Speaker`, `75 % · Off after 10 min`), and opens the group's page. A group with two or more kinds of setting puts
  them under section labels (esp32-music-display's "Sub-menu sections"); a section of one row needs no label.
- A small number or a two-way choice changes in the row: `− 2 days +` on the 44 px button grid, or a segmented
  `DARK | LIGHT`. Anything that needs a list or a page ends with `›` and opens it.
- No hint lines that only point elsewhere ("Full editor in the web app": owner, bloat).
- Rare actions (pairing a device: once or twice ever) never get a permanent panel: a list of what exists plus one
  button that opens the action in a layer when needed (owner, 2026-12-24).

## Media controls (owner picked, 2026-12-24)

- Music screen: previous and next are bare glyphs; play/pause is a round button inside a ring of ticks, and the lit
  ticks are the track position (02:14 left, 04:03 right).
- Small places (the session media bar): no ticks, too detailed at that size; a plain 2 px stroke round play/pause
  shows the track position instead.

## Keyboard (owner, 2026-12-24)

- iOS layout, as esp32-commute-simple's keyboard: letters 10 / 9 / ⇧ 7 ⌫, bottom row `123`, space, return key named
  for the field's action (`DONE`); `123` and `#+=` pages as iOS; shift lasts one letter. No separate done button.
- Copy is a plain sentence, never a menu path ("Find it in the web app under Settings").

## Saving edits (owner, 2026-12-24)

- Edits save with a `SAVE` button everywhere (device, web wide, web phone); no autosave. Until saved, the page says
  "Unsaved changes" next to `SAVE`. One save point per page (the routine, not each exercise).

## Gradients (owner, 2026-12-24)

- **Device: no gradients**, ever (limited resolution and colours on the 480×480 panel: they band).
- **Web app only:** charts and stats may use a light gradient: an area under a line fading from the accent at about
  20 % to transparent; a bar fading slightly toward its base. Elements that already use the accent in transparency
  (accent fill: selected segment, primary button, selected row) may use a light gradient of that fill, **angled**:
  a smooth 45° fade from the top-left corner, measured in pixels so it looks the same on every size:
  `linear-gradient(135deg, A 0.32 at 0px, 0.24 at 24px, 0.16 at 64px, 0.10 at 120px, 0.06 at 200px and after)`.
  A percentage fade spreads over the whole width and reads as horizontal; a hard two-tone band is not a fade
  (owner, twice). Never top-down.
  Charts may stay top-down. Never on text, lines, the heat map's squares or anything that carries a state.

## Page header (web app) (owner 2026-12-25: "save button should be sticky too when editing routines")

A page's actions (SAVE and the unsaved-changes status beside it, NEW ROUTINE, the range switch) are in its header,
and the header stays at the top of the content while the page scrolls: wide, the whole header with its line under it
(opaque, the page's surface); on a phone, the 56 px top bar. One scroll per page: the content scrolls, never the
document, and no panel inside it has a scrollbar of its own (RESPONSIVE.md). The one exception (owner 2026-12-27: "make the exercise
list and the editor on the right independently scrolled while limiting the content to the max height of the page"):
wide, with a list and its editor side by side, the page holds still under its header and the two are panes, each
scrolling on its own to the window's bottom edge, so picking a row far down moves nothing. A list's own head (count,
search, NEW) stays at its pane's top.

## Motion (web app) (owner asked for "more animations … so that it feels more futuristic", 2026-12-25)

Calm machine precision: things arrive, lines draw, numbers settle. Each motion is a fade or a line draw of 150–300 ms,
played once when a part appears; nothing loops while idle, nothing flashes, no glitch. The device keeps its own rules
(above): this is the web app only.

- **Tokens, one source** (`server/web/src/ds/tokens/source.ts`): durations `short` 150 ms, `medium` 300 ms, `long`
  600 ms (the scan line only); delays `stagger` 40 ms (between a page's sections), `wave` 6 ms (between a chart's
  columns); easings `enter` (slows into place), `exit` (speeds away), `move` (from one place to another).
- **Page entry**, once per navigation: the sections come in one after another (fade and a rise of 8 px, `medium`, 40 ms
  apart, at most 8 steps), and the header's line draws in from the left. A section that appears while they come in (data
  that comes soon) plays its whole entrance: the entrance lasts until it has. One that appears after it (data that comes
  late) comes at once, though its lines, figures and charts still draw in as they appear. Nothing is cut off halfway.
- **Lines**: dividers and the cut cards' and layers' lines draw in from the left when they appear, after their
  section's stagger.
- **Numbers**: the stats' consistency figures count up from 0 once, when they first show (`medium`); a later value
  just shows. The figure keeps its width meanwhile. Only figures big enough to read as counting: not THIS WEEK (a
  count from 0 would show a false figure beside its line, "1 more training day"), and not values that are not counts
  (pairing code, days ago).
- **Charts**: a line draws from its first point to its last at an even pace across the plot, the area under it is
  uncovered with it (its edge stays at the line's head), and each point shows as the line reaches it. Bars grow from
  the baseline in a quick wave, the heat map's squares fill in one, oldest first, top to bottom. A chart starts a
  short step (`short`) into its section's fade, so its draw is seen. The grid and the axes stand still.
- **Interaction**: a hovered or focused menu item, row or link draws a 1 px accent line along its bottom edge from the
  left (`short`), but not the current page's item (it leads nowhere new); the focus ring settles onto its control from a
  little further out; a button gives a little (to 97 %) while pressed. The side menu's and the tab bar's current mark is
  one marker that slides to the item opened (`medium`, `move`): in the side menu the whole mark, its fill and its line;
  the item's text turns accent as the marker arrives, so no frame shows two current items. On a resize (a window, a
  rotation) it moves with the items at once.
- **Layers**: only the scrim fades in (`short`); the box is opaque from the first frame and grows into place (from 97 %,
  `medium`), so no frame shows the box's words over the page's. Closing, the box is gone at once and only the scrim
  fades out (`short`, a closed copy of the dialog over the page), so the page takes input at once. A layer that fills
  the screen (phone) is there at once, its body comes in as a page's section does, and it goes at once.
- **Dumbbell plates** (the named exception to "played once when a part appears"; owner 2026-12-26: "Add animation
  to when adjusting the dumbbell weight"): the dumbbell drawing's plates move as on the device (above, "Motion"),
  each time the load changes: off at the sleeve's end in the first `short`, on there in the last `short`, one
  `medium` run, `settle` (the device's cubic ease-out); the shaft's end steps out ahead of plates going on and comes
  back in after the ones coming off. A change while they move starts from what is shown; the end is exact. Opening
  the drawing moves nothing, and the figures and words beside it (ENTERED, LOADED, EACH SIDE, the bracket over the
  plates, what is short, the other load) change at once. Only transform and opacity, played by the Web Animations
  API. On a phone the slide is shorter where a full sleeve leaves less room in the view, and the view never narrows
  while the drawing is shown (a heavier load can widen it once, at the tap).
  The handle has its own bracket (owner 2026-12-27: "the handle has brackets to show total weight of the sides, but it
  doesn't have a bracket to say the size of the handle"): under the grip, from inner collar to inner collar, its ticks
  pointing up at it as the side brackets' point at their plates, the same line and label style, labelled
  `HANDLE 1.25 KG`. It stands still (the plates stay outside the collars) and shows on a bare handle too. The board
  has it too (2026-12-28): the line in its words' colour (the secondary label: the separator, at 2:1, was too faint),
  its words in the label role without tracking (as the drawing's weights: with it `HANDLE 12.75 KG` would not fit
  between the plates), above the plates' weights. The board's drawing has no side brackets: its EACH SIDE line above
  the drawing says the side's weight.
- **No scan line** (owner, 2026-12-27: removed from the app's first load). No grid backdrop: the page's only
  gradients are those above ("Gradients"), and the charts have grids of their own.
- **Never**: a layout that moves (only opacity, transforms and paint change: no layout shift), a motion that blocks
  input, a motion played again on a later render, a loop.
- **Reduced motion** (`prefers-reduced-motion: reduce`, or no answer): nothing moves; every part is where it ends.
  Every motion rule is inside `prefers-reduced-motion: no-preference` (checked by `scripts/check-styles.ts`).

## Heat map (owner, 2026-12-24)

- One design everywhere, device and web: squares 10–12 px, 4 px gaps, 24 px between months, M/W/F row labels,
  two states (past training day: 50 % white dark, 78 % black light; empty: faint), this week in the accent, future
  blank. Never scale the squares up to fill space (owner: "looks really ugly scaled up"): more room shows more weeks.

## Close or back (owner asked, 2026-12-24)

- **‹ Back** leaves a page for the page it was opened from, in a chain of pages (Settings → Screen → Relative brightness). Top left.
- **Layers** (owner asked to check every case, 2026-12-24). Three kinds, chosen by what closing would lose:
  - **Look or quick choice** (dumbbell load, variant or handle picker, Home Assistant entity list): one frame for all,
    12 px from every screen edge, so the × is always at the same spot. A fixed 56 px header bar: title left, × right
    in a 56×56 square (glyph only, no box, clear of the cut corner). Only the area under the header scrolls. Tapping
    a row picks it and closes. No tap outside: the 12 px strip round the frame is not a real target. A layer covers
    the status and session bars, so its × is its only exit.
    **Several of a list** (the Alarm speakers, owner 2026-12-29: "multi-select checkbox in the dropdown"): the same
    layer with search but no segments (a segment could hide a ticked row), and a checkbox at each row's right (20 px
    square, 1 px separator line; ticked: the accent box with its check, the row in `accent_fill`, its name in
    `accent_text`). A tap ticks or unticks the row at once; the layer stays open, and its × closes it and saves the
    ticks once, if they changed (one record for one choice, code review 2026-12-29; also when the screen takes it). A pinned row that means "none of them" (Same as media player) is ticked while nothing else is,
    and a tap on it unticks all. At the most a list holds, the rows not ticked are dim and take no tick, and a line
    under the pinned row says why; the pinned row stays at full strength.
  - **Edit** (keyboard for the Wi-Fi password or server token, number entry): a full page with `‹ BACK` and a button
    that says its effect (`JOIN`, `SAVE`). No ×, so typed input is never thrown away by accident.
  - **Confirm** (end session, unpair, reset): a small box with `CANCEL` and the action named (`UNPAIR`). No ×.
  - **Web: an editor panel or the menu** (owner 2026-12-26, RESPONSIVE.md "Tablet"): a layer at the window's edge, full
    height. It has a × (and Escape, and a press on the scrim beside it), because an editor panel's ×, like leaving
    the page, asks first through the unsaved-changes guard: typed input is not thrown away by accident. Its SAVE is
    in its foot. The menu layer closes when an item is picked.
- **Header rule.** A page with a title has the Pairing header: a `‹` chevron in a 48 px target, then the title in
  `item`. A page without a title has the Keyboard header: `‹ BACK`, no title. The first-run Wi-Fi list has no back:
  its title starts at x = 20.
- **Select (web)** (owner 2026-12-27: "make them a custom popover instead. For mobile, they would show up almost like
  a dialog that take up bigger part of the screen"): the field shows the chosen option (its icon first, where options
  have one) and the down chevron. From 600 px it opens a popover under the field (over it where there is more room
  above): as wide as the field, at least 14rem, or as its longest label needs on one line, 4 px from it, a 1 px line,
  opaque, no shadow; 44 px rows, a check on the chosen one in the accent, the row under the keyboard or pointer in
  `accent_fill`; past eight rows it scrolls. A press outside, Escape or Tab closes it. On a phone it is a look or
  quick choice layer (above): a frame 12 px from every edge with the field's name and ×, 56 px rows; a tap on a row
  picks it and closes.
- **Several of a select (web)** (the ALARM SPEAKERS): the field reads as the board's row (the one name, else `2
  speakers`, read out with every name); its list has SbCheckbox's 18 px box before each row's name in place of the
  check, search but no segments, and a press, Enter or Space ticks or unticks the row with the list left open;
  Escape, a press outside or Tab closes it (phone: the sheet's ×). The pinned "none of them" row unticks all. At the
  most, the rows not ticked are off and a line at the list's top says why.
- **Menus** (the split log button's menu): small, opened from a button, they leave the page visible; tapping outside
  or the button again closes them.
- **Split button**: the main part does the main action (`LOG SET 3`); the narrow part (chevron) opens a menu of the
  rarer actions for the same thing (undo the last set). Rare actions stay one tap away without taking room. The menu
  always opens (owner 2026-12-27): an action that cannot be done now is there, greyed (`off`), with a line under it
  that says why ("No set of this exercise logged yet"); it takes the focus, so it is read out, and does nothing. An
  action that can be done has no such line.
- **‹ HOME** in a session is the way out of the session screen to home; the session keeps running.
- Controls in a row share one grid, so their buttons line up (weight and reps: label, 44 px, 64 px, 44 px).
