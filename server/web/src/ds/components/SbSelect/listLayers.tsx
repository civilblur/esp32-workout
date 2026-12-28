// The two places a select's list opens in: a popover under the field (from 600 px) and the phone's sheet.
import { useEffect, useId, useLayoutEffect, useRef, useState, type KeyboardEvent, type ReactNode } from 'react';
import '../../foundation/modal.css';
import { useSbMessages } from '../../foundation/SbProvider';
import { useModalDialog } from '../../foundation/useModalDialog';
import { SbBox } from '../SbBox';
import { SbDivider } from '../SbDivider';
import { SbHeading } from '../SbHeading';
import { SbIconButton } from '../SbIconButton';
import { SbScroll } from '../SbScroll';
import { SbSurface } from '../SbSurface';
import { placePopover, type SbPopoverBounds, type SbPopoverPlace } from './place';

/** A browser without the top layer's popovers (jsdom) shows it in place. */
const topLayer = () => typeof HTMLElement.prototype.showPopover === 'function';

export type ListProps = Record<string, unknown> & { onKeyDown: (event: KeyboardEvent<HTMLElement>) => void };

/** What the popover and the sheet share: the search and segments above the rows, the notice under them. */
interface ListFrame {
  head: ReactNode;
  foot: ReactNode;
  /** Takes the focus when it opens, in place of the list (the search field). */
  focus: { current: HTMLElement | null } | undefined;
}

interface PopoverProps extends ListFrame {
  /** Changes when the rows or the notice do: the popover is measured again. */
  measureKey: string;
  trigger: { current: HTMLButtonElement | null };
  listProps: ListProps;
  /** The active option's id: scrolled into view. */
  active: string;
  /** Closed by a press outside. */
  onClose: (focusField: boolean) => void;
  children: ReactNode;
}

/**
 * After a press outside, once the browser has moved the focus (a mouse's at its mousedown, a touch's at its click):
 * where the press took no focus and dropped it to the page, it goes back to the field. On the document, not in the
 * popover, which is gone by then.
 */
function refocusAfterPress(field: HTMLElement) {
  const check = () => {
    document.removeEventListener('click', onClick, true);
    clearTimeout(giveUp);
    const at = document.activeElement;
    if ((at === null || at === document.body) && field.isConnected) field.focus();
  };
  const onClick = () => setTimeout(check);
  document.addEventListener('click', onClick, true);
  // A press that never became a click (a drag): looked at once, a moment later.
  const giveUp = setTimeout(check, 1000);
}

/**
 * Across, the content box of the closest box marked `data-bounds` around the field (SbCard's body): a popover wider
 * than the field stays inside it. Up and down, the closest scroller around the field: the popover stays over it, not
 * over a bar beside it (the media bar under the page).
 */
function boundsOf(field: HTMLElement | null): SbPopoverBounds | undefined {
  if (!field) return undefined;
  const bounds: SbPopoverBounds = {};
  const panel = field.closest<HTMLElement>('[data-bounds]');
  const box = panel?.getBoundingClientRect();
  if (panel && box && box.width > 0) {
    const style = getComputedStyle(panel);
    const inset = (side: 'Left' | 'Right') =>
      (parseFloat(style[`padding${side}`]) || 0) + (parseFloat(style[`border${side}Width`]) || 0);
    bounds.left = box.left + inset('Left');
    bounds.right = box.right - inset('Right');
  }
  for (let at = field.parentElement; at; at = at.parentElement) {
    if (!/^(auto|scroll)$/.test(getComputedStyle(at).overflowY)) continue;
    const scroller = at.getBoundingClientRect();
    if (scroller.height > 0) {
      bounds.top = scroller.top;
      bounds.bottom = scroller.bottom;
    }
    break;
  }
  return bounds;
}

/** Under the field in the top layer (so no scroller or layer cuts it), placed by the field, kept there while open. */
export function Popover({ measureKey, trigger, listProps, active, onClose, head, foot, focus, children }: PopoverProps) {
  const root = useRef<HTMLDivElement>(null);
  const list = useRef<HTMLDivElement>(null);
  const headBox = useRef<HTMLDivElement>(null);
  const footBox = useRef<HTMLDivElement>(null);
  const measuring = useRef(() => {});
  const [place, setPlace] = useState<SbPopoverPlace | null>(null);
  // The latest, without opening it anew on each draw.
  const closing = useRef(onClose);
  useLayoutEffect(() => {
    closing.current = onClose;
  });

  useLayoutEffect(() => {
    const element = root.current!;
    element.showPopover?.();
    const measure = () => {
      const box = trigger.current?.getBoundingClientRect();
      if (!box) return;
      // Its width with every label on one line, before the place sets one.
      const held = element.style.width;
      element.style.width = 'max-content';
      const natural = Math.ceil(element.getBoundingClientRect().width);
      element.style.width = held;
      const view = { width: window.innerWidth, height: window.innerHeight };
      // The search field, the segments, the notice and its own top and bottom lines take room beside the rows.
      const lines = element.offsetHeight - element.clientHeight;
      const extra = (headBox.current?.offsetHeight ?? 0) + (footBox.current?.offsetHeight ?? 0) + lines;
      setPlace(placePopover(box, view, list.current?.scrollHeight ?? 0, natural, extra, boundsOf(trigger.current)));
    };
    measuring.current = measure;
    measure();
    (focus?.current ?? list.current)?.focus();
    // A scroll anywhere (a pane, the page) or a resize moves the field.
    // Not the list's own scrolling: that moves nothing, and a layout a pointer move is not worth.
    const onScroll = (event: Event) => {
      if (!element.contains(event.target as Node)) measure();
    };
    window.addEventListener('resize', measure);
    document.addEventListener('scroll', onScroll, true);
    const onPointerDown = (event: PointerEvent) => {
      const target = event.target as Node;
      if (element.contains(target) || trigger.current?.contains(target)) return;
      if (trigger.current) refocusAfterPress(trigger.current);
      closing.current(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    // With a search field Tab moves inside the popover; leaving it for the page closes it.
    const onFocusOut = (event: globalThis.FocusEvent) => {
      const to = event.relatedTarget as Node | null;
      if (focus && to && !element.contains(to) && !trigger.current?.contains(to)) closing.current(false);
    };
    element.addEventListener('focusout', onFocusOut);
    return () => {
      window.removeEventListener('resize', measure);
      document.removeEventListener('scroll', onScroll, true);
      document.removeEventListener('pointerdown', onPointerDown);
      element.removeEventListener('focusout', onFocusOut);
      if (element.isConnected) element.hidePopover?.();
    };
  }, [trigger, focus]);

  // New rows or a notice (a list that came) change its height.
  useLayoutEffect(() => measuring.current(), [measureKey]);

  useEffect(() => {
    document.getElementById(active)?.scrollIntoView?.({ block: 'nearest' });
  }, [active]);

  return (
    <div
      ref={root}
      popover={topLayer() ? 'manual' : undefined}
      data-part="popover"
      onKeyDown={(event) => {
        // From anywhere in it (the segments, TRY AGAIN): Escape closes it; the search field and the rows say it first.
        if (event.key !== 'Escape' || event.defaultPrevented) return;
        event.preventDefault();
        event.stopPropagation();
        closing.current(true);
      }}
      // The place is measured from the field each time it moves: no class can say it.
      style={place ? { top: place.top, bottom: place.bottom, left: place.left, width: place.width } : undefined}
    >
      <div ref={headBox}>{head}</div>
      <SbScroll
        {...listProps}
        viewportRef={list}
        // Measured too: the room above or below the field.
        style={place ? { maxHeight: place.maxHeight } : undefined}
      >
        {children}
      </SbScroll>
      <div ref={footBox}>{foot}</div>
    </div>
  );
}

interface SheetProps extends ListFrame {
  title: string;
  onClose: () => void;
  listProps: ListProps;
  children: ReactNode;
}

/** The phone's sheet: a look or quick choice layer, 12 px from every edge, × in its header, only the list scrolling. */
export function Sheet({ title, onClose, listProps, head, foot, focus, children }: SheetProps) {
  const dialog = useModalDialog(onClose);
  const messages = useSbMessages();
  const titleId = useId();
  const list = useRef<HTMLDivElement>(null);
  // After the dialog's own effect, which focuses its first control (×).
  useLayoutEffect(() => {
    (focus?.current ?? list.current)?.focus();
    list.current?.querySelector('[aria-selected="true"]')?.scrollIntoView?.({ block: 'nearest' });
  }, [focus]);
  return (
    <dialog {...dialog} aria-labelledby={titleId} data-part="sheet" className="sb-modal">
      <SbSurface cut>
        <SbBox as="header" data-part="header" direction="row" gap="sm" align="center" justify="between" ps="md">
          <SbHeading level={2} variant="title" id={titleId} className="line-clamp-2 min-w-0 wrap-anywhere">
            {title}
          </SbHeading>
          <SbIconButton icon="close" iconSize="md" label={messages.layer.close} onClick={onClose} />
        </SbBox>
        <SbDivider />
        {head}
        <SbScroll {...listProps} viewportRef={list} className="grow">
          {children}
        </SbScroll>
        {foot}
      </SbSurface>
    </dialog>
  );
}
