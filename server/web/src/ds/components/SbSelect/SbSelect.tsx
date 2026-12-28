import {
  useEffect,
  useId,
  useLayoutEffect,
  useRef,
  useState,
  type ButtonHTMLAttributes,
  type FocusEvent,
  type KeyboardEvent,
  type ReactNode,
  type Ref,
} from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/modal.css';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { useSbMessages } from '../../foundation/SbProvider';
import { useModalDialog } from '../../foundation/useModalDialog';
import { useSbWidth } from '../../foundation/width';
import { SbBox } from '../SbBox';
import { SbDivider } from '../SbDivider';
import type { SbOptionItem } from '../SbField';
import { useSbField, useSbFieldControl } from '../SbField/fieldContext';
import { SbHeading } from '../SbHeading';
import { SbIcon } from '../SbIcon';
import { SbIconButton } from '../SbIconButton';
import { SbButton } from '../SbButton';
import { SbScroll } from '../SbScroll';
import { SbSegmented } from '../SbSegmented';
import { SbSurface } from '../SbSurface';
import { SbText } from '../SbText';
import type { SbTone } from '../../foundation/types';
import { placePopover, type SbPopoverPlace } from './place';
import './SbSelect.css';

export interface SbSelectProps extends Omit<
  ButtonHTMLAttributes<HTMLButtonElement>,
  'children' | 'id' | 'value' | 'defaultValue' | 'onChange' | 'type' | 'name'
> {
  /** The chosen option's value. */
  value: string;
  /** Another option was chosen. */
  onValueChange: (value: string) => void;
  /** The choices, in order; an option's `start` (an icon) goes before its label. */
  options: SbOptionItem[];
  /** Unavailable: it opens nothing. @default false */
  disabled?: boolean;
  /** The form field's name: with it, a form sends the value. @default undefined */
  name?: string;
  /** The focus left the select: its field and its list (a move into the list is no blur). @default undefined */
  onBlur?: (event: FocusEvent<HTMLElement>) => void;
  /** The field's `button`. @default undefined */
  ref?: Ref<HTMLButtonElement>;
  /** A search field heads the list: typing narrows the rows to those whose label or description holds it. @default false */
  filterable?: boolean;
  /** A segmented switch between the search field and the rows; the app narrows `options` by it. @default undefined */
  segmentOptions?: SbOptionItem[];
  /** The chosen segment. @default undefined */
  segmentValue?: string;
  /** Another segment was chosen. @default undefined */
  onSegmentValueChange?: (value: string) => void;
  /** The segments' name, read out. @default undefined */
  segmentLabel?: string;
  /** The rows are on their way: "Loading…" in their place. @default false */
  loading?: boolean;
  /** A line in place of the rows (nothing to choose, a failed load). @default undefined */
  notice?: string;
  /** The notice's colour role. @default 'description' */
  noticeTone?: Extract<SbTone, 'description' | 'warning'>;
  /** A button under the notice, with `onNoticeAction`. @default undefined */
  noticeActionLabel?: string;
  /** The notice's button was pressed. @default undefined */
  onNoticeAction?: () => void;
}

/** A browser without the top layer's popovers (jsdom) shows it in place. */
const topLayer = () => typeof HTMLElement.prototype.showPopover === 'function';

/** Letters typed this close together search as one word. */
const TYPE_AHEAD_MS = 500;

/** The next option that can be picked from `from`, going `step` (the end it reaches stays). */
function nextEnabled(options: SbOptionItem[], from: number, step: 1 | -1): number {
  for (let at = from + step; at >= 0 && at < options.length; at += step) {
    if (!options[at]!.disabled) return at;
  }
  return from;
}

const firstEnabled = (options: SbOptionItem[]) => options.findIndex((option) => !option.disabled);
const lastEnabled = (options: SbOptionItem[]) => options.findLastIndex((option) => !option.disabled);

/** The options whose label or description holds the text, case and outer spaces ignored. */
function narrowed(options: SbOptionItem[], query: string): SbOptionItem[] {
  const text = query.trim().toLowerCase();
  if (text === '') return options;
  return options.filter((option) =>
    [option.label, option.description ?? ''].some((part) => part.toLowerCase().includes(text)),
  );
}

/**
 * A select in the design language: the field shows the chosen option; it opens a list of the options as a popover
 * under the field (over it where there is more room above), or on a phone as a sheet over the page (DESIGN-LANGUAGE
 * "Close or back", look or quick choice). The list box pattern: the focus goes into the list, the arrows, Home, End and
 * typed letters move in it, Enter or Space picks, Escape closes; the focus comes back to the field.
 */
export function SbSelect({
  value,
  onValueChange,
  options,
  disabled = false,
  name,
  className,
  ref,
  onKeyDown,
  onClick,
  onBlur,
  filterable = false,
  segmentOptions,
  segmentValue,
  onSegmentValueChange,
  segmentLabel,
  loading = false,
  notice,
  noticeTone = 'description',
  noticeActionLabel,
  onNoticeAction,
  ...rest
}: SbSelectProps) {
  const field = useSbField();
  const control = useSbFieldControl(rest);
  const phone = useSbWidth() === 'phone';
  const listId = useId();
  const [open, setOpen] = useState(false);
  const [active, setActive] = useState(0);
  const trigger = useRef<HTMLButtonElement | null>(null);
  const typed = useRef({ text: '', at: 0 });
  const search = useRef<HTMLInputElement | null>(null);
  const messages = useSbMessages();
  const [query, setQuery] = useState('');
  const chosen = options.find((option) => option.value === value);
  // The rows the list shows: all of them, or what the search field leaves; none while a notice takes their place.
  const shown = loading || notice !== undefined ? [] : filterable ? narrowed(options, query) : options;
  const chosenAt = shown.findIndex((option) => option.value === value);

  const setTrigger = (element: HTMLButtonElement | null) => {
    trigger.current = element;
    if (typeof ref === 'function') ref(element);
    else if (ref) ref.current = element;
  };

  const show = (at: number, text = '') => {
    const rows = filterable ? narrowed(shown, text) : shown;
    setQuery(text);
    setActive(text === '' && at >= 0 ? at : firstEnabled(rows));
    setOpen(true);
  };
  const narrow = (text: string) => {
    setQuery(text);
    setActive(firstEnabled(narrowed(loading || notice !== undefined ? [] : options, text)));
  };
  const close = (focusField: boolean) => {
    setOpen(false);
    setQuery('');
    if (focusField) trigger.current?.focus();
  };
  const pick = (at: number) => {
    const option = shown[at];
    if (!option || option.disabled) return;
    close(true);
    if (option.value !== value) onValueChange(option.value);
  };

  /** The option whose label starts with what was typed: a letter again goes on to the next one with it. */
  const typeAhead = (key: string, from: number): number => {
    const now = Date.now();
    const text = now - typed.current.at < TYPE_AHEAD_MS ? typed.current.text + key.toLowerCase() : key.toLowerCase();
    typed.current = { text, at: now };
    const again = text.length > 1 && [...text].every((letter) => letter === text[0]);
    const word = again ? text[0]! : text;
    const start = again || text.length === 1 ? from + 1 : from;
    for (let n = 0; n < shown.length; n++) {
      const at = (start + n) % shown.length;
      const option = shown[at]!;
      if (!option.disabled && option.label.toLowerCase().startsWith(word)) return at;
    }
    return from;
  };

  /** While typing, a space that some option's label goes on with ("long" + " h…"); else Space picks. */
  const spaceGoesOn = () => {
    if (Date.now() - typed.current.at >= TYPE_AHEAD_MS) return false;
    const word = `${typed.current.text} `;
    return shown.some((option) => !option.disabled && option.label.toLowerCase().startsWith(word));
  };

  const handleFieldKey = (event: KeyboardEvent<HTMLButtonElement>) => {
    onKeyDown?.(event);
    if (event.defaultPrevented || disabled || open) return;
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
      event.preventDefault();
      show(chosenAt);
    } else if (event.key.length === 1 && event.key !== ' ' && !event.metaKey && !event.ctrlKey && !event.altKey) {
      event.preventDefault();
      // With a search field the letter starts the search; else it goes to the option it starts.
      if (filterable) show(-1, event.key);
      else show(typeAhead(event.key, chosenAt));
    }
  };

  const handleListKey = (event: KeyboardEvent<HTMLElement>) => {
    const moves: Record<string, () => number> = {
      ArrowDown: () => nextEnabled(shown, active, 1),
      ArrowUp: () => nextEnabled(shown, active, -1),
      Home: () => firstEnabled(shown),
      End: () => lastEnabled(shown),
    };
    const move = moves[event.key];
    if (move) {
      event.preventDefault();
      setActive(move());
    } else if (event.key === ' ' && spaceGoesOn()) {
      // A space while typing is part of the word ("Long h…"), not a pick.
      event.preventDefault();
      setActive(typeAhead(event.key, active));
    } else if (event.key === 'Enter' || event.key === ' ') {
      event.preventDefault();
      pick(active);
    } else if (event.key === 'Escape') {
      // Only the list closes, not a layer the field is in.
      event.preventDefault();
      event.stopPropagation();
      close(true);
    } else if (event.key === 'Tab') {
      if (phone) return;
      // From the field, so the browser's Tab goes on to what comes after it (the list is not in the tab order).
      trigger.current?.focus();
      setOpen(false);
    } else if (event.key.length === 1 && !event.metaKey && !event.ctrlKey && !event.altKey) {
      event.preventDefault();
      setActive(typeAhead(event.key, active));
    }
  };

  /** The search field's keys: the arrows move in the rows, Enter picks, Escape closes; the rest types. */
  const handleSearchKey = (event: KeyboardEvent<HTMLInputElement>) => {
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
      event.preventDefault();
      setActive(nextEnabled(shown, active, event.key === 'ArrowDown' ? 1 : -1));
    } else if (event.key === 'Enter') {
      event.preventDefault();
      pick(active);
    } else if (event.key === 'Escape') {
      event.preventDefault();
      event.stopPropagation();
      close(true);
    }
  };

  const optionId = (at: number) => `${listId}-${at}`;
  const activeId = open && shown[active] ? optionId(active) : undefined;
  const listProps = {
    id: listId,
    role: 'listbox',
    tabIndex: -1,
    'aria-labelledby': field.labelId,
    'aria-activedescendant': filterable ? undefined : activeId,
    onKeyDown: handleListKey,
  } as const;
  const head = (filterable || segmentOptions) && (
    <SbBox direction="column" gap="xs" p="xs" data-part="head">
      {filterable && (
        <label data-part="search">
          <SbIcon name="search" size="sm" />
          <input
            ref={search}
            type="search"
            role="combobox"
            aria-label={messages.select.search}
            placeholder={messages.select.search}
            aria-expanded="true"
            aria-controls={listId}
            aria-autocomplete="list"
            aria-activedescendant={activeId}
            autoComplete="off"
            value={query}
            onChange={(event) => narrow(event.target.value)}
            onKeyDown={handleSearchKey}
          />
        </label>
      )}
      {segmentOptions && segmentValue !== undefined && onSegmentValueChange && (
        <SbSegmented
          label={segmentLabel ?? ''}
          width="full"
          value={segmentValue}
          options={segmentOptions}
          onValueChange={onSegmentValueChange}
        />
      )}
    </SbBox>
  );
  const noticeText = loading
    ? messages.select.loading
    : (notice ?? (shown.length === 0 && options.length > 0 ? messages.select.noMatch : undefined));
  const foot = noticeText !== undefined && (
    <SbBox direction="column" gap="xs" align="start" p="sm" data-part="notice">
      <SbText variant="body" tone={loading || notice === undefined ? 'description' : noticeTone}>
        {noticeText}
      </SbText>
      {!loading && notice !== undefined && noticeActionLabel && onNoticeAction && (
        <SbButton label={noticeActionLabel} onClick={onNoticeAction} />
      )}
    </SbBox>
  );
  const rows = (
    <Rows
      options={shown}
      value={value}
      active={active}
      optionId={optionId}
      size={phone ? 'lg' : 'md'}
      onActive={setActive}
      onPick={pick}
    />
  );

  return (
    <span
      data-component="SbSelect"
      data-filterable={filterable || undefined}
      className={cx('block', className)}
      onBlur={(event) => {
        if (!event.currentTarget.contains(event.relatedTarget)) onBlur?.(event);
      }}
    >
      <button
        {...rest}
        {...control}
        ref={setTrigger}
        type="button"
        role="combobox"
        data-part="control"
        disabled={disabled}
        aria-haspopup="listbox"
        aria-expanded={open}
        aria-controls={open ? listId : undefined}
        onKeyDown={handleFieldKey}
        onClick={(event) => {
          onClick?.(event);
          if (event.defaultPrevented) return;
          if (open) close(false);
          else show(chosenAt);
        }}
      >
        {chosen?.start && (
          <span data-part="start" aria-hidden="true">
            {chosen.start}
          </span>
        )}
        <SbText variant="body" tone="inherit" truncate data-part="value" className="grow">
          {chosen?.label ?? ''}
        </SbText>
        <SbIcon name="chevronDown" size="sm" data-part="chevron" />
      </button>
      {name !== undefined && <input type="hidden" name={name} value={value} />}
      {open &&
        (phone ? (
          <Sheet
            title={field.label}
            onClose={() => close(false)}
            listProps={listProps}
            head={head}
            foot={foot}
            focus={filterable ? search : undefined}
          >
            {rows}
          </Sheet>
        ) : (
          <Popover
            trigger={trigger}
            listProps={listProps}
            active={optionId(active)}
            onClose={close}
            head={head}
            foot={foot}
            focus={filterable ? search : undefined}
          >
            {rows}
          </Popover>
        ))}
    </span>
  );
}

interface RowsProps {
  options: SbOptionItem[];
  value: string;
  active: number;
  optionId: (at: number) => string;
  /** `md`: a popover's 44 px rows; `lg`: a sheet's 56 px, the label a list row's title. */
  size: 'md' | 'lg';
  onActive: (at: number) => void;
  onPick: (at: number) => void;
}

function Rows({ options, value, active, optionId, size, onActive, onPick }: RowsProps) {
  return options.map((option, at) => {
    const selected = option.value === value;
    return (
      <div
        key={option.value}
        id={optionId(at)}
        role="option"
        aria-selected={selected}
        aria-disabled={option.disabled || undefined}
        data-part="option"
        data-size={size}
        data-active={at === active || undefined}
        data-disabled={option.disabled || undefined}
        className="sb-state-layer"
        onPointerMove={() => {
          if (!option.disabled && at !== active) onActive(at);
        }}
        onClick={() => onPick(at)}
      >
        {option.start && (
          <span data-part="start" aria-hidden="true">
            {option.start}
          </span>
        )}
        {option.description === undefined ? (
          <SbText
            variant={size === 'lg' ? 'title' : 'body'}
            tone="inherit"
            data-part="label"
            className="min-w-0 grow wrap-anywhere"
          >
            {option.label}
          </SbText>
        ) : (
          <SbBox direction="column" className="min-w-0 grow">
            <SbText variant="body" tone="inherit" truncate data-part="label">
              {option.label}
            </SbText>
            <SbText variant="body" tone="description" truncate data-part="description">
              {option.description}
            </SbText>
          </SbBox>
        )}
        {option.end && (
          <SbText variant="body" tone="description" data-part="end" className="shrink-0">
            {option.end}
          </SbText>
        )}
        {selected && <SbIcon name="check" size={size === 'lg' ? 'lg' : 'md'} />}
      </div>
    );
  });
}

type ListProps = Record<string, unknown> & { onKeyDown: (event: KeyboardEvent<HTMLElement>) => void };

/** What the popover and the sheet share: the search and segments above the rows, the notice under them. */
interface ListFrame {
  head: ReactNode;
  foot: ReactNode;
  /** Takes the focus when it opens, in place of the list (the search field). */
  focus: { current: HTMLElement | null } | undefined;
}

interface PopoverProps extends ListFrame {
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

/** Under the field in the top layer (so no scroller or layer cuts it), placed by the field, kept there while open. */
function Popover({ trigger, listProps, active, onClose, head, foot, focus, children }: PopoverProps) {
  const root = useRef<HTMLDivElement>(null);
  const list = useRef<HTMLDivElement>(null);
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
      setPlace(placePopover(box, view, list.current?.scrollHeight ?? 0, natural));
    };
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

  useEffect(() => {
    document.getElementById(active)?.scrollIntoView?.({ block: 'nearest' });
  }, [active]);

  return (
    <div
      ref={root}
      popover={topLayer() ? 'manual' : undefined}
      data-part="popover"
      // The place is measured from the field each time it moves: no class can say it.
      style={place ? { top: place.top, bottom: place.bottom, left: place.left, width: place.width } : undefined}
    >
      {head}
      <SbScroll
        {...listProps}
        viewportRef={list}
        // Measured too: the room above or below the field.
        style={place ? { maxHeight: place.maxHeight } : undefined}
      >
        {children}
      </SbScroll>
      {foot}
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
function Sheet({ title, onClose, listProps, head, foot, focus, children }: SheetProps) {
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
