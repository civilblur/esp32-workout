# Mockup brief (for the workers)

Mockups for the owner to review, on a Design canvas. Every screen is one `.dc.html` file in
`/Users/caw/git/esp32-workout/docs/mockups/project/`. **Write only your own files there. Do not publish, do not edit
`canvas.json` or `Home.dc.html`, do not touch anything else in the repo.** The lead publishes.

**Never open any browser** (no `open`, Chrome, Safari, chrome-devtools, claude-in-chrome, Playwright). Check your
files by reading their source only.

## Read first

- `project/Home.dc.html`: the reference. Copy its `<head>`, `<helmet>` (fonts), colour object `c` (dark/light), the
  `theme` tweak, status bar, type sizes, cut-corner panel, buttons and bottom nav exactly.
- `docs/REQUIREMENTS.md`, `docs/GLOSSARY.md`, `docs/DESIGN-LANGUAGE.md`, `docs/OWNER-ROUTINE.md`,
  `docs/superpowers/specs/2026-12-24-workout-app-design.md` (sections for your screens).

## The format (rules that fail silently)

- File skeleton exactly as `Home.dc.html`: `<script src="./support.js"></script>` in `<head>` unchanged; content in
  `<x-dc>`; `<helmet>` only for the font `<link>` and page basics; logic in
  `<script type="text/x-dc" data-dc-script data-props='…'>` with `class Component extends DCLogic { renderVals() {…} }`
  (classic JS, no imports).
- `{{ path }}` is a dotted lookup only, never an expression. Compute in `renderVals()`.
- Loops `<sc-for list="{{items}}" as="item" hint-placeholder-count="N">`, branches
  `<sc-if value="{{cond}}" hint-placeholder-val="{{ true }}">`. Always the `hint-*` attrs.
- Close every element, quote every attribute. Inline `style="…"` for layout. Flex/grid with `gap`.
- Copy (words) as literal markup, not props. Tweaks (`data-props`): only `theme` (enum dark/light, default dark) plus
  at most one state switch per screen if it shows a real alternative state (e.g. `state`: enum). `data-props` is a
  single-quoted attribute with JSON inside.
- Real `<button type="button">`, `<input>`+`<label>`; `aria-label` on icon-only buttons; icons inline stroke SVG
  (`aria-hidden="true"`), never emoji. No `<iframe>`, no script-built DOM, no network except the Google Fonts link.
- Touch targets ≥ 44 px. Text contrast ≥ 4.5:1 (the `c.dim` colour passes; don't go fainter).
- **Device screens:** root fixed `width: 480px; height: 480px; overflow: hidden`, `$preview` 480×480. Nothing may be
  cut off: add up heights (status 32 + content + nav 54 or the session bar) before you finish.
- **Web pages:** fluid root (no px width; `max-width` container, rem/%/fr), works at phone width (menus stack,
  toolbars wrap, wide tables in an `overflow-x: auto` box). `$preview` width 1280, height = its height at 1280.

## Round 2 (owner review, 2026-12-24): type scale, spacing, cut corners

**Use only the type scale, spacing and text rules in `docs/DESIGN-LANGUAGE.md` → "Type scale and spacing"** (and
its "Cut corners" technique). Every font-size in your files must be one of the scale's sizes; every margin, padding
and gap one of the spacing steps. This overrides any size in `Home.dc.html`.

## Look

Psycho-Pass-like calm sci-fi (`docs/DESIGN-LANGUAGE.md`): thin 1 px lines, cut corners, uppercase small labels with
letter spacing, big thin numbers (Saira 300), tabular digits. Dark: navy-black, white text, cyan accent. Light: white,
black text, light blue accent (`c.accentText` for blue text). Copy the `c` object from `Home.dc.html` verbatim.

## UX rules (from a UX review, apply them)

1. **Accent = what matters now only:** the active set, the suggestion, the current week, the primary button. Past
   things, sync state and decoration are `c.fg` / `c.dim`. Warnings use `c.warn`.
2. Labels state the effect: `START B1`, `LOG SET`, `SKIP REST`, `+30 S`, `FINISH SESSION`.
3. Japanese tags only on section headers (`NEXT 次`), never on buttons or readouts. Keep them rare.
4. No flashing. Rest timer end = the `LOG SET` button turns accent and the screen stays awake.
5. Dumbbell load is shown as one plain line under the weight: `8.25 KG LOADED · 3.5 EACH SIDE: 2.5 + 0.5 + 0.5`;
   a small dumbbell icon button opens the drawing. Weight is edited with − / + buttons.
6. Variants: one model. In a routine's exercise list, a **Variant** row sits at its place (Routine B: after the
   shoulder press is B2's place… see the owner's notes); in a session only the chosen variant's exercises appear, each
   tagged `B1`.
7. Media: on session screens a fixed bottom bar (instead of the nav): previous, play/pause, next, and a
   `WORKOUT MUSIC` trigger button. On other device screens the nav bar from `Home.dc.html` (HOME, ROUTINES, HISTORY,
   MUSIC, SETTINGS), with the current tab marked.
8. Reminder copy: heads-up `Train by tomorrow to keep 2 this week`; reminder `3 days since your last session`.

## Example data (use it, so screens agree)

- Owner's routines: `docs/OWNER-ROUTINE.md`. Routine A (squat + horizontal push/pull), variants A1/A2. Routine B
  (deadlift + shoulder push/pull), variants B1/B2. Rotation A1 → B1 → A2 → B2. Next up: **Routine B · B1**.
- Weight plates: 2.5 kg × 4, 1.25 kg × 4, 0.5 kg × 8. Handles: "Dumbbell handle" 1.25 kg × 2 (default),
  "EZ bar" 4.5 kg × 1.
- Shoulder press (dumbbell): entered 8 kg; per side (8 − 1.25) / 2 = 3.375 → nearest makeable 3.5 (2.5 + 0.5 + 0.5)
  → loads 8.25 kg. Last time: 8 kg × 10, 10, 9. Sets 3 × 10. Rest 90 s.
- Deadlift (barbell): 60 kg × 8. Front squat 50 kg × 8. Bench press 55 kg × 8. Bent-over rows 22 kg × 10.
- Last session 2 days ago: Routine A · A2. This week 1 of 2. Weekly target 2. Reminder after 3 days.
- Home Assistant: media player "Living room speaker"; reference light "Living room lights" (a light group),
  reference max 70 %; presence "Living room presence"; triggers "Shuffle playlist" (script.shuffle_playlist),
  "Gym playlist" (script.workout_playlist, named "Workout playlist", marked workout music); notify `notify.mobile_app_phone`.
- Time 07:42, Wednesday.

## When done

Read each file you wrote top to bottom as a browser would: check every `{{hole}}` exists in `renderVals()`, heights
add up within 480 (device), nothing collides. Fix real faults. Then report: the files you wrote, each one's size
(w×h), and anything you had to decide that the owner should know (one line each). Under 200 words.
