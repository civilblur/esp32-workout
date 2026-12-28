/** What goes beside the song in `SbMediaBar`, and what into More music controls (RESPONSIVE.md "Media bar"). */
import { useEffect, useLayoutEffect, useState, type RefObject } from 'react';

interface Placed {
  label: string;
  workoutMusic?: boolean;
}

/**
 * What fits beside the song on a wide bar, with the mockup's sizes (`WebSession.dc.html`): the parts that are always
 * there take their room, a trigger button its glyph, padding and label. A label's width is estimated by its characters
 * (14 px, 0.12em tracking, upper case: 11 px is the widest of the sample's); where the drawn bar is still too wide,
 * `useBarLayout` moves one more into ⋯ until it fits.
 */
const FIT = {
  transport: 140,
  songMin: 128,
  volume: 188,
  gap: 16,
  more: 44,
  triggerFixed: 58,
  character: 11,
};

const triggerWidth = (label: string) => FIT.triggerFixed + [...label].length * FIT.character;

export interface BarLayout<T> {
  /** The triggers beside the song (they keep their own order where they are drawn). */
  shown: Set<T>;
  volumeInBar: boolean;
}

/**
 * WORKOUT MUSIC first, then volume, then the others in their order. Under 900 px volume does not fit, so neither does
 * anything after it. `dropped`: how many of the fitted ones still go into ⋯, the last fitted first.
 */
export function layOut<T extends Placed>(triggers: T[], wide: boolean, contentPx: number, dropped = 0): BarLayout<T> {
  const ranked = [...triggers.filter((t) => t.workoutMusic), ...triggers.filter((t) => !t.workoutMusic)];
  let fitted: T[];
  if (!wide) {
    fitted = ranked.slice(0, 1).filter((t) => t.workoutMusic);
  } else {
    let room = contentPx - FIT.transport - FIT.songMin - FIT.volume - 2 * FIT.gap;
    fitted = [];
    for (const [index, trigger] of ranked.entries()) {
      const width = FIT.gap + triggerWidth(trigger.label);
      const last = index === ranked.length - 1;
      // The ⋯ needs its room as long as one is left out.
      const moreNeeded = last ? 0 : FIT.gap + FIT.more;
      if (width + moreNeeded > room) break;
      fitted.push(trigger);
      room -= width;
    }
  }
  return { shown: new Set(fitted.slice(0, Math.max(0, fitted.length - dropped))), volumeInBar: wide };
}

/** The element's content box: its border box less its padding. */
function contentWidth(element: HTMLElement): number {
  const style = getComputedStyle(element);
  const padding = (parseFloat(style.paddingLeft) || 0) + (parseFloat(style.paddingRight) || 0);
  return element.getBoundingClientRect().width - padding;
}

/**
 * `layOut` for the bar `root`, measured before the first paint (as `useSbFits`) and on every resize. Once drawn, a bar
 * still wider than its room (a label wider than its estimate) moves one more trigger into ⋯ in the next frame, again
 * until it fits.
 */
export function useBarLayout<T extends Placed>(
  root: RefObject<HTMLElement | null>,
  triggers: T[],
  wide: boolean,
): BarLayout<T> {
  const [contentPx, setContentPx] = useState(0);
  const [dropped, setDropped] = useState(0);
  // A new width or other triggers: measured afresh.
  const key = `${wide}|${contentPx}|${triggers.map((t) => `${t.workoutMusic ? '*' : ''}${t.label}`).join('\n')}`;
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

  const layout = layOut(triggers, wide, contentPx, dropped);
  const shownCount = layout.shown.size;
  // Looked at in the next frame, once drawn; each drop draws anew and looks again.
  useEffect(() => {
    const element = root.current;
    if (!element || shownCount === 0) return;
    const frame = requestAnimationFrame(() => {
      if (element.scrollWidth > element.clientWidth) setDropped((n) => n + 1);
    });
    return () => cancelAnimationFrame(frame);
  }, [root, shownCount, key]);
  return layout;
}
