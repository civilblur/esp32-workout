/**
 * Moving a row of a list by its drag handle, the same in both routine editors: dragged with a mouse, a finger or a
 * pen (pointer events, so touch works), or moved one place with the arrow keys. While dragged the row lifts and
 * follows the pointer, the rows between make room, and the page scrolls near its edge; letting go drops it,
 * Escape or a cancelled pointer puts it back. The order changes only on the drop, through `onMove`.
 */
import { useEffect, useRef, type KeyboardEvent, type PointerEvent } from 'react';

/** A row's place at the drag's start, in the scroller's content (so scrolling does not move it). */
export interface Slot {
  top: number;
  height: number;
}

/**
 * The position, from 0, that the row at `from` takes once it has moved `dy`: it passes a row when its leading edge
 * (the bottom going down, the top going up) passes that row's middle.
 */
export function dropPosition(slots: Slot[], from: number, dy: number): number {
  const own = slots[from]!;
  const middle = (slot: Slot) => slot.top + slot.height / 2;
  const passedDown = slots.filter((slot, i) => i > from && own.top + own.height + dy > middle(slot)).length;
  const passedUp = slots.filter((slot, i) => i < from && own.top + dy < middle(slot)).length;
  return from + passedDown - passedUp;
}

/** How far each row moves to show the gap at `to`: the rows between, by the dragged row's height. */
export function gapShifts(slots: Slot[], from: number, to: number): number[] {
  const height = slots[from]!.height;
  return slots.map((_, i) => {
    if (from < to && i > from && i <= to) return -height;
    if (to < from && i >= to && i < from) return height;
    return 0;
  });
}

/** The dragged row goes no further than the list's first and last place. */
export function clampDrag(slots: Slot[], from: number, dy: number): number {
  const own = slots[from]!;
  const first = slots[0]!;
  const last = slots.at(-1)!;
  return Math.min(Math.max(dy, first.top - own.top), last.top + last.height - (own.top + own.height));
}

/** How near an edge the scrolling starts, and its most per frame, in px. */
const EDGE = 56;
const FASTEST = 14;

/** The pixels to scroll this frame with the pointer at `y`: up near the top, down near the bottom. */
export function edgeScroll(y: number, view: { top: number; bottom: number }): number {
  const depth = (into: number) => Math.min(Math.max(into / EDGE, 0), 1);
  const up = depth(view.top + EDGE - y);
  const down = depth(y - (view.bottom - EDGE));
  return Math.round((down - up) * FASTEST);
}

/** The position an arrow key moves to; `null` for an arrow at an end, `undefined` for another key. */
export function keyPosition(key: string, at: number, count: number): number | null | undefined {
  const step = key === 'ArrowUp' ? -1 : key === 'ArrowDown' ? 1 : 0;
  if (step === 0) return undefined;
  const to = at + step;
  return to >= 0 && to < count ? to : null;
}

/** Marks a row the handle inside it moves; its list is its parent, whose marked children are its places. */
export const DRAG_ROW = 'data-drag-row';

/** The props that mark a row with `DRAG_ROW`. */
export const dragRowProps = { [DRAG_ROW]: '' } as const;

/** How far, in px, the pointer goes before a press is a drag. */
export const DRAG_THRESHOLD = 8;

/**
 * The classes of a row that can be dragged: lifted, it draws over the others in the accent's fill inside the accent's
 * line (no shadows), a mark nothing else wears; the others glide aside, unless less motion is asked for.
 */
export const DRAG_ROW_CLASS =
  'data-[drag=lifted]:relative data-[drag=lifted]:z-10 data-[drag=lifted]:bg-sb-accent-container ' +
  'data-[drag=lifted]:outline data-[drag=lifted]:outline-1 data-[drag=lifted]:-outline-offset-1 ' +
  'data-[drag=lifted]:outline-sb-accent data-[drag=aside]:transition-transform ' +
  'data-[drag=aside]:duration-[var(--sb-duration-short)] motion-reduce:transition-none';

export interface RowDragOptions {
  /** The list's indexes that show, in order: one per marked row. */
  places: number[];
  /** This row's index in the list. */
  at: number;
  /** The row goes to the list's index `to`, which is its `position` (from 0) among the rows that show. */
  onMove: (to: number, position: number) => void;
}

/** The page's own scroller. */
const pageScroller = (): HTMLElement =>
  (document.scrollingElement as HTMLElement | null) ?? document.documentElement;

/** The element that scrolls the list up and down: the nearest that scrolls on y, or the page. */
function scrollerOf(element: HTMLElement): HTMLElement {
  for (let at = element.parentElement; at; at = at.parentElement) {
    if (/auto|scroll/.test(getComputedStyle(at).overflowY) && at.scrollHeight > at.clientHeight) return at;
  }
  return pageScroller();
}

/** The scroller's visible band, under what sticks over its top (its scroll padding, as the top bar). */
function viewOf(scroller: HTMLElement): { top: number; bottom: number } {
  if (scroller === pageScroller()) return { top: 0, bottom: window.innerHeight };
  const box = scroller.getBoundingClientRect();
  const padding = Number.parseFloat(getComputedStyle(scroller).scrollPaddingTop) || 0;
  return { top: box.top + padding, bottom: box.bottom };
}

/**
 * The props of a drag handle, from `useRowDrag()`: put them on a button inside a row marked with `dragRowProps`.
 * While a drag runs the arrow keys do nothing, and another pointer (a second finger on DONE, say) puts the row back
 * first, so a drop never lands on an order that changed under it. A drag in progress is put back if the page goes.
 */
export function useRowDrag() {
  const active = useRef<((drop: boolean) => void) | null>(null);
  useEffect(() => () => active.current?.(false), []);

  return ({ places, at, onMove }: RowDragOptions) => ({
    className: 'touch-none cursor-grab active:cursor-grabbing',
    onKeyDown: (event: KeyboardEvent) => {
      const to = keyPosition(event.key, places.indexOf(at), places.length);
      if (to === undefined) return;
      event.preventDefault();
      if (to !== null && !active.current) onMove(places[to]!, to);
    },
    onPointerDown: (event: PointerEvent<HTMLElement>) => {
      if (!event.isPrimary || event.button !== 0 || active.current) return;
      const handle = event.currentTarget;
      const row = handle.closest<HTMLElement>(`[${DRAG_ROW}]`);
      const rows = [...(row?.parentElement?.children ?? [])].filter(
        (each): each is HTMLElement => each instanceof HTMLElement && each.hasAttribute(DRAG_ROW),
      );
      const from = row ? rows.indexOf(row) : -1;
      if (!row || from < 0 || rows.length !== places.length) return;
      // No text selection and no page scroll start from here; the handle keeps the focus for the arrow keys.
      event.preventDefault();
      handle.focus({ preventScroll: true });
      const pointer = event.pointerId;
      handle.setPointerCapture?.(pointer);

      const scroller = scrollerOf(row);
      // The page's scroll events come to the window.
      const scrolls: HTMLElement | Window = scroller === pageScroller() ? window : scroller;
      const scrolled0 = scroller.scrollTop;
      const slots = rows.map((each) => {
        const box = each.getBoundingClientRect();
        return { top: box.top + scrolled0, height: box.height };
      });
      const y0 = event.clientY;
      let y = y0;
      let to = from;
      /** Past the threshold: a press that stays put is a tap, which neither scrolls nor moves the row. */
      let armed = false;
      rows.forEach((each) => each.setAttribute('data-drag', each === row ? 'lifted' : 'aside'));

      const layout = () => {
        armed ||= Math.abs(y - y0) >= DRAG_THRESHOLD;
        const dy = clampDrag(slots, from, y - y0 + scroller.scrollTop - scrolled0);
        to = dropPosition(slots, from, dy);
        const shifts = gapShifts(slots, from, to);
        rows.forEach((each, i) => {
          const shift = i === from ? dy : shifts[i]!;
          each.style.transform = shift === 0 ? '' : `translateY(${shift}px)`;
        });
      };
      let frame = 0;
      const tick = () => {
        if (armed) {
          const before = scroller.scrollTop;
          scroller.scrollTop += edgeScroll(y, viewOf(scroller));
          // At once: the scroll event comes only with the next frame, which would show the row a step behind.
          if (scroller.scrollTop !== before) layout();
        }
        frame = requestAnimationFrame(tick);
      };
      frame = requestAnimationFrame(tick);

      const move = (e: globalThis.PointerEvent) => {
        if (e.pointerId !== pointer) return;
        y = e.clientY;
        layout();
      };
      // Where it is let go, which a quick flick can put past the last move.
      const up = (e: globalThis.PointerEvent) => {
        if (e.pointerId !== pointer) return;
        y = e.clientY;
        layout();
        end(true);
      };
      const cancel = (e: globalThis.PointerEvent) => e.pointerId === pointer && end(false);
      const other = (e: globalThis.PointerEvent) => e.pointerId !== pointer && end(false);
      const escape = (e: globalThis.KeyboardEvent) => {
        if (e.key !== 'Escape') return;
        e.preventDefault();
        e.stopPropagation();
        end(false);
      };
      // On the window, not the handle: they come even where the capture is not kept.
      window.addEventListener('pointermove', move);
      window.addEventListener('pointerup', up);
      window.addEventListener('pointercancel', cancel);
      window.addEventListener('pointerdown', other, true);
      window.addEventListener('keydown', escape, true);
      // A wheel, or the page scrolled another way: the row stays under the pointer and the gap follows.
      scrolls.addEventListener('scroll', layout, { passive: true });

      const end = (drop: boolean) => {
        active.current = null;
        cancelAnimationFrame(frame);
        window.removeEventListener('pointermove', move);
        window.removeEventListener('pointerup', up);
        window.removeEventListener('pointercancel', cancel);
        window.removeEventListener('pointerdown', other, true);
        window.removeEventListener('keydown', escape, true);
        scrolls.removeEventListener('scroll', layout);
        if (handle.hasPointerCapture?.(pointer)) handle.releasePointerCapture(pointer);
        // The glide goes first, so the rows do not glide back from where they were shown.
        rows.forEach((each) => {
          each.removeAttribute('data-drag');
          each.style.transform = '';
        });
        // A handle gone with its mode (DONE) leaves the order as it was.
        if (drop && armed && to !== from && handle.isConnected) onMove(places[to]!, to);
      };
      active.current = end;
    },
  });
}
