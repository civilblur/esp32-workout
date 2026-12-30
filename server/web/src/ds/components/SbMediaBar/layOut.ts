/** What goes beside the song in `SbMediaBar`, and what into More music controls (RESPONSIVE.md "Media bar"). */
import { useEffect, useLayoutEffect, useState, type RefObject } from 'react';

interface Placed {
  label: string;
  workoutMusic?: boolean;
}

/**
 * What fits beside the song, with the mockup's sizes (`WebSession.dc.html`): the parts that are always there take
 * their room, a labelled trigger button its drawn width (`useBarLayout` measures each one, drawn hidden), a glyph
 * button 48 px. Until it is measured, a labelled button's width is estimated by its characters (14 px, 0.12em
 * tracking, upper case: 11 px is the widest of the sample's); where the drawn bar is still too wide, `useBarLayout`
 * moves one more into ⋯ until it fits.
 */
const FIT = {
  transport: 140,
  songMin: 128,
  volume: 188,
  gap: 16,
  more: 44,
  /** A glyph-only trigger button (`data-glyph-only`). */
  glyph: 48,
  triggerFixed: 58,
  character: 11,
  /** The phone's bar: 4 px gaps, and the song keeps 6rem (the 390 px phone: the transport, the song, one glyph, ⋯). */
  phoneGap: 4,
  phoneSongMin: 96,
};

const estimate = (label: string) => FIT.triggerFixed + [...label].length * FIT.character;

/** Each trigger button's drawn width in px, by its label; a label missing (or 0, not laid out) is estimated. */
export type ButtonWidths = ReadonlyMap<string, number>;

export interface BarLayout<T> {
  /** The triggers beside the song (they keep their own order where they are drawn). */
  shown: Set<T>;
  volumeInBar: boolean;
  /** The trigger buttons show as their glyphs alone, named by their labels. */
  glyphOnly: boolean;
}

/** As many of `ranked` as fit in `room`, each `width` px with its gap; ⋯ takes its room while one is left out. */
function fit<T>(ranked: T[], room: number, width: (t: T) => number, gap: number, moreAlways: boolean): T[] {
  const fitted: T[] = [];
  for (const [index, trigger] of ranked.entries()) {
    const needed = gap + width(trigger);
    const moreNeeded = moreAlways || index < ranked.length - 1 ? gap + FIT.more : 0;
    if (needed + moreNeeded > room) break;
    fitted.push(trigger);
    room -= needed;
  }
  return fitted;
}

/**
 * Every trigger button beside the song where it fits (owner 2026-12-29: the triggers as icons in the bar, as the
 * board's media bar); the rest in ⋯. WORKOUT MUSIC first, then volume, then the others in their order. Wide (from 900
 * px): volume in the bar, and every trigger button with its label when all of them fit so, else every one as its
 * glyph alone, as many as fit. Under 900 px: volume in ⋯, the glyphs as many as fit; on a phone (`isPhone`) with its
 * tighter gaps and the song's 6rem (390 px: the first one). `widths`: the labelled buttons' drawn widths. `dropped`:
 * how many drawn ones were still too wide: on a wide bar with labels the first turns them into glyphs, every other
 * moves the last fitted into ⋯. `songPx`: the song's room, the widest status line on one line (at least 8rem); a
 * trigger that would leave it less goes into ⋯.
 */
export function layOut<T extends Placed>(
  triggers: T[],
  wide: boolean,
  contentPx: number,
  widths: ButtonWidths = new Map(),
  dropped = 0,
  songPx = 0,
  isPhone = false,
): BarLayout<T> {
  const triggerWidth = (t: T) => widths.get(t.label) || estimate(t.label);
  const glyph = () => FIT.glyph;
  const ranked = [...triggers.filter((t) => t.workoutMusic), ...triggers.filter((t) => !t.workoutMusic)];
  let fitted: T[];
  let glyphOnly = true;
  if (contentPx <= 0) {
    // Not measured yet: the workout music one alone until the bar's room is known.
    fitted = ranked.slice(0, 1).filter((t) => t.workoutMusic);
    glyphOnly = !wide;
  } else if (isPhone) {
    // ⋯ is always there (volume is in it).
    const room = contentPx - FIT.transport - FIT.phoneSongMin - FIT.phoneGap;
    fitted = fit(ranked, room, glyph, FIT.phoneGap, true);
  } else if (!wide) {
    const room = contentPx - FIT.transport - Math.max(FIT.songMin, songPx) - FIT.gap;
    fitted = fit(ranked, room, glyph, FIT.gap, true);
  } else {
    const room = contentPx - FIT.transport - Math.max(FIT.songMin, songPx) - FIT.volume - 2 * FIT.gap;
    const labelled = fit(ranked, room, triggerWidth, FIT.gap, false);
    if (labelled.length === ranked.length && dropped === 0) {
      return { shown: new Set(labelled), volumeInBar: true, glyphOnly: false };
    }
    // The first drop was the turn from labels to glyphs.
    if (labelled.length === ranked.length) dropped -= 1;
    fitted = fit(ranked, room, glyph, FIT.gap, false);
  }
  return { shown: new Set(fitted.slice(0, Math.max(0, fitted.length - dropped))), volumeInBar: wide, glyphOnly };
}

/** The element's content box: its border box less its padding. */
function contentWidth(element: HTMLElement): number {
  const style = getComputedStyle(element);
  const padding = (parseFloat(style.paddingLeft) || 0) + (parseFloat(style.paddingRight) || 0);
  return element.getBoundingClientRect().width - padding;
}

/** The drawn widths of the hidden buttons in `measure` (each with `data-label`); none when they are not laid out. */
function measureButtons(measure: HTMLElement | null): Map<string, number> {
  const widths = new Map<string, number>();
  for (const button of measure?.querySelectorAll<HTMLElement>('[data-label]') ?? []) {
    const px = button.getBoundingClientRect().width;
    if (px > 0) widths.set(button.dataset.label ?? '', Math.ceil(px));
  }
  return widths;
}

/** The widest of the hidden status lines in `measure` (`status-text`), on one line; 0 when not laid out. */
function measureSong(measure: HTMLElement | null): number {
  const lines = [...(measure?.querySelectorAll<HTMLElement>('[data-part="status-text"]') ?? [])];
  return Math.ceil(Math.max(0, ...lines.map((line) => line.getBoundingClientRect().width)));
}

/**
 * `layOut` for the bar `root`, measured before the first paint (as `useSbFits`) and on every resize: the bar's room,
 * and every trigger button and status line as drawn hidden in `measure` (again once the font has loaded). Once drawn, a bar still
 * wider than its room moves one more trigger into ⋯ in the next frame, again until it fits.
 */
export function useBarLayout<T extends Placed>(
  root: RefObject<HTMLElement | null>,
  measure: RefObject<HTMLElement | null>,
  triggers: T[],
  wide: boolean,
  statusTexts: string[] = [],
  isPhone = false,
): BarLayout<T> {
  const [contentPx, setContentPx] = useState(0);
  const [dropped, setDropped] = useState(0);
  const [widths, setWidths] = useState<ButtonWidths>(() => new Map());
  const [songPx, setSongPx] = useState(0);
  const labels = triggers.map((t) => `${t.workoutMusic ? '*' : ''}${t.label}`).join('\n');
  const lines = statusTexts.join('\n');
  const widthsKey = [...widths].join('\n');
  // A new width, other triggers or other drawn widths: measured afresh.
  const key = `${wide}|${isPhone}|${contentPx}|${labels}|${widthsKey}|${songPx}`;
  const [droppedFor, setDroppedFor] = useState(key);
  if (droppedFor !== key) {
    setDroppedFor(key);
    setDropped(0);
  }

  useLayoutEffect(() => {
    const element = root.current;
    if (!element) return;
    const take = (px: number) => {
      if (px > 0) setContentPx(px);
    };
    take(contentWidth(element));
    const observer = new ResizeObserver(([entry]) => entry && take(entry.contentRect.width));
    observer.observe(element);
    return () => observer.disconnect();
  }, [root]);

  useLayoutEffect(() => {
    const take = () => {
      const next = measureButtons(measure.current);
      setWidths((now) => ([...now].join('\n') === [...next].join('\n') ? now : next));
      setSongPx(measureSong(measure.current));
    };
    take();
    let gone = false;
    // The font may load after the first paint, and draws the labels wider or narrower.
    if ('fonts' in document) void document.fonts.ready.then(() => !gone && take());
    return () => {
      gone = true;
    };
  }, [measure, labels, lines, wide]);

  const layout = layOut(triggers, wide, contentPx, widths, dropped, songPx, isPhone);
  const shownCount = layout.shown.size;
  const { glyphOnly } = layout;
  // Looked at in the next frame, once drawn; each drop draws anew and looks again.
  useEffect(() => {
    const element = root.current;
    if (!element || shownCount === 0) return;
    const frame = requestAnimationFrame(() => {
      if (element.scrollWidth > element.clientWidth) setDropped((n) => n + 1);
    });
    return () => cancelAnimationFrame(frame);
  }, [root, shownCount, glyphOnly, key]);
  return layout;
}
