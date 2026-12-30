# SbMediaBar

The web media bar (GLOSSARY "Web media bar"): previous, play/pause ringed by the track position (GLOSSARY "Play
ring"), next, the song and artist, then the trigger buttons and volume as far as they fit beside the song; the rest
go into More music controls (⋯), a menu above the bar. Layer: composites (it holds the menu's open state and focus).
It shows what it is told: the app wires it to Home Assistant (`src/app/MediaBar.tsx`) and places it in the shell
(`SbAppShell`'s `mediaBar`).

```tsx
<SbMediaBar
  label={copy.mediaBar.label}
  title="Midnight City"
  artist="M83"
  isPlaying
  positionS={134}
  durationS={243}
  volumePct={45}
  isAvailable
  onPrevious={previous}
  onPlayPause={playPause}
  onNext={next}
  onVolume={setVolume}
  previousLabel={copy.mediaBar.previous}
  nextLabel={copy.mediaBar.next}
  playLabel={copy.mediaBar.pauseAt('2:14', '4:03')}
  volumeLabel={copy.mediaBar.volume}
  volumeUnit={copy.homeAssistant.percent}
  menuLabel={copy.mediaBar.more}
  triggers={[{ key: id, label: 'Workout music', workoutMusic: true }]}
  onTriggerClick={run}
/>
```

- What goes beside the song, in this order (RESPONSIVE.md "Media bar"): the workout music trigger button
  (`workoutMusic`), volume, the other trigger buttons; shown ones keep their order. Every trigger button that fits is
  in the bar at every width (owner 2026-12-29: the triggers as icons in the bar, as the board's); only the ones that
  do not fit go into ⋯. Wide (from 900 px of the shell): volume in the bar, and as many trigger buttons as fit, the
  song keeping room for the widest of `statusTexts` on one line (at least 8rem); of those, as many keep their labels
  as leave every one its room (all where all fit so), the bolts first and the workout music one (its own glyph) last,
  so no two glyphs look alike where the room allows; the others as their glyphs alone (named by their labels, and a
  hover `title`). Medium: volume in ⋯, the glyphs as many as
  leave the song its room. Phone: the same with 4 px gaps and 6rem for the song (390 px: one glyph; 430 px: two).
  Until the bar is measured, the workout music one alone. Each labelled button's and status line's width is measured
  as drawn, hidden (the `measure` part, again once the font has loaded), before the first paint; until then it is
  estimated from its characters (`FIT` in `layOut.ts`). A drawn bar still wider than its room first turns the last
  labelled one into its glyph, then moves one more into ⋯, until it fits.
- `isAvailable` false (no media player, or it can't be driven): the transport and volume are off and play has no
  ring. `disabled` (Home Assistant away): every control is off and ⋯ too; the trigger buttons leave the bar, so
  `notice` takes their room on one line, and on a phone the transport's room too.
- `notice` and `noticeHref`: why the bar is off, in the song's place, as an accent link (through the shell's
  `onNavigate`). `status`: what stands in the song's two lines for a while, a trigger tap's outcome (`tone`
  `warning` for the "not run" line); it goes before `notice`, as the trigger buttons still run with no media player.
- A trigger's `busy`: pressed, no second tap. `failed`: the warn outline, its glyph kept.
- Volume: 16 rising segments with a range input over them; `onVolume` comes once the value is let go, and the set
  shows until Home Assistant says another value (4 s at most).
- More music controls (DESIGN-LANGUAGE "Menus"), a `menu` as SbSplitButton's: opening focuses its first trigger (else
  volume); the arrow keys, Home and End move between its triggers (on volume they are the slider's). A press anywhere
  outside it (the rest of the bar too), Escape (the focus back on ⋯), ⋯ again or any trigger run (from it or the bar)
  closes it; Tab out of it too.
- 64 px with a line over it; 44 px controls (a glyph-only trigger button 48). Hover, pressed and focus:
  `foundation/stateLayer.css`.
- Types: `SbMediaBarProps`, `SbMediaBarTrigger`, `SbMediaBarStatus` (`SbMediaBar.tsx`).
