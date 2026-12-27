import {
  useEffect,
  useId,
  useLayoutEffect,
  useReducer,
  useRef,
  useState,
  type HTMLAttributes,
  type KeyboardEvent,
  type MouseEvent,
  type ReactNode,
  type Ref,
} from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import './SbSplitButton.css';

export interface SbSplitButtonProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children' | 'onClick'> {
  /** The main part's text: the main action (`LOG SET 3`). */
  label: string;
  /** The main part was pressed. */
  onClick: () => void;
  /** The read-out name of the chevron part and of the menu it opens. */
  menuLabel: string;
  /** The menu's items: elements with `role="menuitem"`. A click on one closes the menu, but on one that is
   * `aria-disabled` (it takes the focus, so it is read out, and does nothing). */
  menu: ReactNode;
  /** The main part is unavailable. @default false */
  disabled?: boolean;
  /** The chevron part opens nothing (nothing in the menu applies). @default false */
  menuDisabled?: boolean;
  /**
   * The row above the bar that the open menu must not cut: where the menu would reach only into it, the menu grows to
   * that row's top. With it, the menu is as wide as the bar. @default undefined
   */
  coverFrom?: () => Element | null;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

const ITEM = '[role="menuitem"]';

/**
 * DESIGN-LANGUAGE "Split button" and "Menus": the main part does the main action, the chevron part opens a small menu
 * of the rarer actions above it, leaving the page visible. A tap outside, Escape or the chevron again closes it.
 */
export function SbSplitButton({
  label,
  onClick,
  menuLabel,
  menu,
  disabled = false,
  menuDisabled = false,
  coverFrom,
  className,
  ref,
  ...rest
}: SbSplitButtonProps) {
  const [asked, setAsked] = useState(false);
  const open = asked && !menuDisabled;
  const [, redraw] = useReducer((n: number) => n + 1, 0);
  const root = useRef<HTMLDivElement | null>(null);
  const trigger = useRef<HTMLButtonElement>(null);
  const menuRef = useRef<HTMLDivElement>(null);
  const menuId = useId();

  // Turned off while open: it opens shut the next time it is allowed.
  if (asked && menuDisabled) setAsked(false);

  // Before the paint, and again with every draw: the rows above may have changed.
  useLayoutEffect(() => {
    const menuElement = menuRef.current;
    if (!menuElement) return;
    menuElement.style.removeProperty('--sb-split-cover');
    const row = coverFrom?.()?.getBoundingClientRect();
    if (!row || !root.current) return;
    const top = menuElement.getBoundingClientRect().top;
    if (row.top < top && row.bottom > top) {
      const height = root.current.getBoundingClientRect().top - row.top;
      menuElement.style.setProperty('--sb-split-cover', `${height}px`);
    }
  });

  useEffect(() => {
    if (!open) return;
    menuRef.current?.querySelector<HTMLElement>(ITEM)?.focus();
    const onPointerDown = (event: PointerEvent) => {
      if (!root.current?.contains(event.target as Node)) setAsked(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    // A resized window moves the rows the menu covers.
    window.addEventListener('resize', redraw);
    return () => {
      document.removeEventListener('pointerdown', onPointerDown);
      window.removeEventListener('resize', redraw);
    };
  }, [open]);

  const setRoot = (element: HTMLDivElement | null) => {
    root.current = element;
    if (typeof ref === 'function') ref(element);
    else if (ref) ref.current = element;
  };

  const close = (focusTrigger: boolean) => {
    setAsked(false);
    if (focusTrigger) trigger.current?.focus();
  };

  const handleKeyDown = (event: KeyboardEvent) => {
    if (!open) return;
    if (event.key === 'Escape') {
      event.preventDefault();
      close(true);
      return;
    }
    const items = Array.from(menuRef.current?.querySelectorAll<HTMLElement>(ITEM) ?? []);
    const at = items.indexOf(document.activeElement as HTMLElement);
    const targets: Record<string, number> = {
      ArrowDown: at + 1,
      ArrowUp: at - 1,
      Home: 0,
      End: items.length - 1,
    };
    const next = targets[event.key];
    if (next === undefined || items.length === 0) return;
    event.preventDefault();
    items[(next + items.length) % items.length]?.focus();
  };

  // After the item's own click: the menu has done its job. An unavailable item leaves it open.
  const handleMenuClick = (event: MouseEvent) => {
    const item = (event.target as Element).closest(ITEM);
    if (item && item.getAttribute('aria-disabled') !== 'true') close(true);
  };

  return (
    <div
      {...rest}
      ref={setRoot}
      data-component="SbSplitButton"
      data-open={open || undefined}
      className={cx(className)}
      onKeyDown={handleKeyDown}
      onBlur={(event) => {
        // The focus went elsewhere on the page (Tab): the menu is left.
        if (open && event.relatedTarget && !root.current?.contains(event.relatedTarget)) setAsked(false);
      }}
    >
      {open && (
        <div
          ref={menuRef}
          id={menuId}
          data-part="menu"
          data-cover={coverFrom ? true : undefined}
          role="menu"
          aria-label={menuLabel}
          onClick={handleMenuClick}
        >
          {menu}
        </div>
      )}
      <div data-part="bar" data-disabled={disabled || undefined}>
        <button type="button" data-part="action" className="sb-state-layer" disabled={disabled} onClick={onClick}>
          <SbText variant="label" size="sm" tone="inherit">
            {label}
          </SbText>
        </button>
        <span data-part="divider" aria-hidden="true" />
        <button
          ref={trigger}
          type="button"
          data-part="trigger"
          className="sb-state-layer"
          aria-label={menuLabel}
          aria-haspopup="menu"
          aria-expanded={open}
          aria-controls={open ? menuId : undefined}
          aria-disabled={menuDisabled || undefined}
          onClick={() => {
            if (!menuDisabled) setAsked(!open);
          }}
        >
          <SbIcon name={open ? 'chevronDown' : 'chevronUp'} />
        </button>
      </div>
    </div>
  );
}
