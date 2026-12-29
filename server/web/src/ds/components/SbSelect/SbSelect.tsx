import {
  useId,
  useRef,
  useState,
  type ButtonHTMLAttributes,
  type FocusEvent,
  type KeyboardEvent,
  type Ref,
} from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { useSbMessages } from '../../foundation/SbProvider';
import { useSbWidth } from '../../foundation/width';
import { SbBox } from '../SbBox';
import type { SbOptionItem } from '../SbField';
import { useSbField, useSbFieldControl } from '../SbField/fieldContext';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import type { SbTone } from '../../foundation/types';
import { ListHead, ListNotice } from './listFrame';
import { Popover, Sheet } from './listLayers';
import './SbSelect.css';

interface SbSelectBase extends Omit<
  ButtonHTMLAttributes<HTMLButtonElement>,
  'children' | 'id' | 'value' | 'defaultValue' | 'onChange' | 'type' | 'name'
> {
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
  /** Shown dim in the field while no option is chosen. @default undefined */
  placeholder?: string;
  /** A line at the list's top, under the search field (why some rows are off). @default undefined */
  headNote?: string;
}

/** One of a list. */
export interface SbSelectOneProps extends SbSelectBase {
  /** The chosen option's value. */
  value: string;
  /** Another option was chosen. */
  onValueChange: (value: string) => void;
  values?: never;
  onValuesChange?: never;
  summary?: never;
  summaryLabel?: never;
}

/**
 * Several of a list (DESIGN-LANGUAGE "Several of a select"): a checkbox before each row's label; a pick ticks or unticks
 * the row and the list stays open. A pinned option whose value is `''` stands for none of them: ticked while none is,
 * a pick on it unticks all.
 */
export interface SbSelectSeveralProps extends SbSelectBase {
  /** The ticked options' values, in the order they were ticked. */
  values: string[];
  /** A row was ticked or unticked: every value ticked now. */
  onValuesChange: (values: string[]) => void;
  /** What the field shows: the app's words for what is ticked (one name, `2 speakers`). */
  summary: string;
  /** The field's text read out in place of `summary` (every name). @default summary */
  summaryLabel?: string;
  value?: never;
  onValueChange?: never;
}

export type SbSelectProps = SbSelectOneProps | SbSelectSeveralProps;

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

/** The rows a list shows: while a notice takes the rows' place, only the pinned ones (NONE) stay. */
const listed = (options: SbOptionItem[], noticed: boolean) => (noticed ? options.filter((o) => o.pinned) : options);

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
  values,
  onValuesChange,
  summary,
  summaryLabel,
  headNote,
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
  placeholder,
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
  const several = values !== undefined;
  const ticked = values ?? [];
  const isChosen = (option: SbOptionItem) =>
    several ? (option.value === '' ? ticked.length === 0 : ticked.includes(option.value)) : option.value === value;
  const chosen = several ? undefined : options.find(isChosen);
  // The rows the list shows: all of them, or what the search field leaves; none while a notice takes their place.
  const shown = narrowed(listed(options, loading || notice !== undefined), filterable ? query : '');
  const chosenAt = shown.findIndex(isChosen);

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
    setActive(firstEnabled(narrowed(listed(options, loading || notice !== undefined), text)));
  };
  const close = (focusField: boolean) => {
    setOpen(false);
    setQuery('');
    if (focusField) trigger.current?.focus();
  };
  const pick = (at: number) => {
    const option = shown[at];
    if (!option || option.disabled) return;
    if (several) {
      // The list stays open: the row is ticked or unticked; none of them unticks all.
      setActive(at);
      if (option.value === '') {
        if (ticked.length > 0) onValuesChange?.([]);
      } else {
        onValuesChange?.(
          ticked.includes(option.value) ? ticked.filter((v) => v !== option.value) : [...ticked, option.value],
        );
      }
      return;
    }
    close(true);
    if (option.value !== value) onValueChange?.(option.value);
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
    'aria-multiselectable': several || undefined,
    'aria-activedescendant': filterable ? undefined : activeId,
    onKeyDown: handleListKey,
  } as const;
  const head = (filterable || segmentOptions || headNote) && (
    <ListHead
      note={headNote}
      search={
        filterable
          ? { listId, activeId, value: query, onValueChange: narrow, onKeyDown: handleSearchKey }
          : undefined
      }
      searchRef={search}
      segments={
        segmentOptions && segmentValue !== undefined && onSegmentValueChange
          ? { label: segmentLabel ?? '', value: segmentValue, options: segmentOptions, onValueChange: onSegmentValueChange }
          : undefined
      }
    />
  );
  const noticeText = loading
    ? messages.select.loading
    : (notice ?? (shown.length === 0 && options.length > 0 ? messages.select.noMatch : undefined));
  const foot = noticeText !== undefined && (
    <ListNotice
      text={noticeText}
      tone={loading || notice === undefined ? 'description' : noticeTone}
      action={
        !loading && notice !== undefined && noticeActionLabel && onNoticeAction
          ? { label: noticeActionLabel, onClick: onNoticeAction }
          : undefined
      }
    />
  );
  const rows = (
    <Rows
      options={shown}
      isChosen={isChosen}
      several={several}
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
        {several ? (
          <SbText variant="body" tone="inherit" truncate data-part="value" className="grow">
            <span aria-hidden={summaryLabel !== undefined || undefined}>{summary}</span>
            {summaryLabel !== undefined && <span className="sr-only">{summaryLabel}</span>}
          </SbText>
        ) : chosen || placeholder === undefined ? (
          <SbText variant="body" tone="inherit" truncate data-part="value" className="grow">
            {chosen?.label ?? ''}
          </SbText>
        ) : (
          <SbText variant="body" tone="description" truncate data-part="placeholder" className="grow">
            {placeholder}
          </SbText>
        )}
        <SbIcon name="chevronDown" size="sm" data-part="chevron" />
      </button>
      {name !== undefined && <input type="hidden" name={name} value={several ? ticked.join(',') : value} />}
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
            measureKey={`${shown.length}:${noticeText ?? ''}:${headNote ?? ''}`}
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
  isChosen: (option: SbOptionItem) => boolean;
  /** Several of a list: a checkbox before each label, no check after it. */
  several: boolean;
  active: number;
  optionId: (at: number) => string;
  /** `md`: a popover's 44 px rows; `lg`: a sheet's 56 px, the label a list row's title. */
  size: 'md' | 'lg';
  onActive: (at: number) => void;
  onPick: (at: number) => void;
}

function Rows({ options, isChosen, several, active, optionId, size, onActive, onPick }: RowsProps) {
  return options.map((option, at) => {
    const selected = isChosen(option);
    const dim = option.disabled ? 'inherit' : 'description';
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
        {several && (
          <span data-part="box" data-checked={selected || undefined} aria-hidden="true">
            {selected && <SbIcon name="check" size="sm" />}
          </span>
        )}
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
            {/* A row that is off is off whole: its second line and its end too (UX review 2026-12-29). */}
            <SbText variant="body" tone={dim} truncate data-part="description">
              {option.description}
            </SbText>
          </SbBox>
        )}
        {option.end && (
          <SbText variant="body" tone={dim} data-part="end" className="shrink-0">
            {option.end}
          </SbText>
        )}
        {selected && !several && <SbIcon name="check" size={size === 'lg' ? 'lg' : 'md'} />}
      </div>
    );
  });
}
