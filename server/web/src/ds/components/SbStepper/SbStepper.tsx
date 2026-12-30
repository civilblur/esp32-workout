import {
  useEffect,
  useId,
  useLayoutEffect,
  useRef,
  useState,
  type HTMLAttributes,
  type KeyboardEvent,
  type PointerEvent,
  type Ref,
} from 'react';
import { flushSync } from 'react-dom';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { SbBox } from '../SbBox';
import { SbIconButton } from '../SbIconButton';
import { SbText } from '../SbText';
import './SbStepper.css';

/** A button held this long starts to repeat (the board's stepper: LVGL's long press, 400 ms). */
export const SB_STEPPER_HOLD_MS = 400;
/** Then one step every this long, as the board's stepper (`kRepeatMs`). */
export const SB_STEPPER_REPEAT_MS = 150;

export interface SbStepperProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children' | 'onChange'> {
  /** The value's name, read out; no text is shown. `aria-labelledby` (a visible label's id) wins over it. */
  label: string;
  /** The number. */
  value: number;
  /** A button, a key or a typed number asks for this number. */
  onValueChange: (value: number) => void;
  /** The lowest number. */
  min: number;
  /** The highest number. */
  max: number;
  /** How far one press goes. @default 1 */
  step?: number;
  /**
   * Where one press goes, in place of `step` apart: the number after `value`, lower (`-1`) or higher (`1`), or `null`
   * where there is none (that button is grey). The arrow keys follow it. @default undefined
   */
  stepTo?: (value: number, direction: -1 | 1) => number | null;
  /** The number as text. @default String */
  format?: (value: number) => string;
  /**
   * A typed text as the number (`format`'s other way: `"80"` → `80000` for a weight in grams), or `null` when it is no
   * number. @default a plain number, point or comma
   */
  parse?: (text: string) => number | null;
  /** The phone's keyboard for a typed number. @default 'numeric' with whole steps and no `parse`, else 'decimal' */
  inputMode?: 'numeric' | 'decimal';
  /**
   * A line under the field while a number is typed, as long as what is typed is no number yet: how to type it ("Plain
   * digits are seconds"). Once it is one, the line says what it will be stored as when it differs ("130 → 2:15"), so a
   * value the bounds or the steps change is seen before it is taken. @default undefined
   */
  entryHint?: string;
  /** The value's unit, read out after it ("8.25 kg"); not shown: the visible label carries it ("WEIGHT (KG)"), so the
   * number has the room and keeps one size. @default undefined */
  unit?: string;
  /** The name of the − button. */
  lessLabel: string;
  /** The name of the + button. */
  moreLabel: string;
  /** The buttons: `md` 44 px; `lg` 56 px wide and 48 px high (the phone's exercise editor); `xl` 56 px square with a
   * 40 px value (the dumbbell calculator's readout). @default 'md' */
  size?: 'md' | 'lg' | 'xl';
  /** Unavailable. @default false */
  disabled?: boolean;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

const plain = { variant: 'title' } as const;
const readout = { variant: 'display', size: '2xl' } as const;
const readoutLong = { variant: 'headline' } as const;

/**
 * The value's type: `xl` steps down for a long figure so it stays between the buttons (the board's `get_value_role`):
 * 40 px up to 4 characters ("80.5"), 32 px for 5 ("142.5"), then the plain title ("142.75"). A typed text is sized by
 * its own length, so no digit is cut while it is typed.
 */
function typeOf(size: 'md' | 'lg' | 'xl', text: string) {
  if (size !== 'xl') return plain;
  return text.length <= 4 ? readout : text.length === 5 ? readoutLong : plain;
}

/** A plain number, point or comma; `null` for anything else. */
function parseNumber(text: string): number | null {
  const match = /^-?\d+(?:[.,]\d+)?$/.exec(text.trim());
  return match === null ? null : Number(match[0].replace(',', '.'));
}

export function SbStepper({
  label,
  value,
  onValueChange,
  min,
  max,
  step = 1,
  stepTo,
  format = String,
  parse,
  inputMode,
  entryHint,
  unit,
  lessLabel,
  moreLabel,
  size = 'md',
  disabled = false,
  'aria-labelledby': labelledBy,
  ...rest
}: SbStepperProps) {
  const valueId = useId();
  const noteId = useId();
  const text = format(value);
  /** The typed text while the number is typed. */
  const [entry, setEntry] = useState<string | null>(null);
  const valueRef = useRef<HTMLDivElement>(null);
  const entryRef = useRef<HTMLInputElement>(null);

  const bound = (next: number) => Math.min(max, Math.max(min, Math.round(next * 1e6) / 1e6));
  const change = (next: number) => {
    // Rounded: 0.1 steps would otherwise drift.
    const bounded = bound(next);
    if (!disabled && bounded !== value) onValueChange(bounded);
  };
  // With `stepTo`, the numbers one press reaches; none: that way is at its end.
  const towards = (from: number, direction: -1 | 1) => (stepTo ? stepTo(from, direction) : from + direction * step);
  const lower = towards(value, -1);
  const higher = towards(value, 1);

  // A held button steps from the value as drawn last, which the steps before it have changed.
  const latest = useRef({ value, towards, change });
  useLayoutEffect(() => {
    latest.current = { value, towards, change };
  });
  const hold = useRef<{ timer: ReturnType<typeof setTimeout> | undefined; repeated: boolean }>({
    timer: undefined,
    repeated: false,
  });
  const stopHold = () => {
    clearTimeout(hold.current.timer);
    clearInterval(hold.current.timer);
    hold.current.timer = undefined;
  };
  useEffect(() => stopHold, []);
  // Made unavailable mid-hold: the button may never see its release.
  useEffect(() => {
    if (disabled) stopHold();
  }, [disabled]);
  /** One step of a held button; at the end of its way the repeat stops. */
  const stepHeld = (direction: -1 | 1) => {
    const { value: from, towards: to, change: go } = latest.current;
    const next = to(from, direction);
    if (next === null || (direction < 0 ? from <= min : from >= max)) return stopHold();
    go(next);
    // Until the page draws it: the next step goes on from there.
    latest.current = { ...latest.current, value: bound(next) };
  };
  const startHold = (direction: -1 | 1) => (event: PointerEvent<HTMLButtonElement>) => {
    if (disabled || event.button !== 0) return;
    stopHold();
    hold.current.repeated = false;
    hold.current.timer = setTimeout(() => {
      hold.current.repeated = true;
      stepHeld(direction);
      hold.current.timer = setInterval(() => stepHeld(direction), SB_STEPPER_REPEAT_MS);
    }, SB_STEPPER_HOLD_MS);
  };

  const handleKeyDown = (event: KeyboardEvent) => {
    if (event.key === 'Enter') {
      event.preventDefault();
      return openEntry();
    }
    const targets: Record<string, number | null> = stepTo
      ? { ArrowUp: higher, ArrowDown: lower }
      : {
          ArrowUp: value + step,
          ArrowDown: value - step,
          Home: min,
          End: max,
          PageUp: value + 10 * step,
          PageDown: value - 10 * step,
        };
    const next = targets[event.key];
    if (next === undefined) return;
    event.preventDefault();
    if (next !== null) change(next);
  };

  /** In the same tap: a phone opens its keyboard only for a field focused there. */
  const openEntry = () => {
    if (disabled) return;
    flushSync(() => setEntry(text));
    entryRef.current?.focus();
    entryRef.current?.select();
  };
  /** Within the bounds, and on the steps' grid where the steps are even. */
  const fit = (typed: number) => {
    const bounded = bound(typed);
    return stepTo ? bounded : bound(min + Math.round((bounded - min) / step) * step);
  };
  const read = (typed: string) => {
    const parsed = (parse ?? parseNumber)(typed);
    return parsed !== null && Number.isFinite(parsed) ? parsed : null;
  };
  /** Enter on text that is no number: the field stays, the text selected and marked, so it can be typed again. */
  const refuse = () => {
    entryRef.current?.setAttribute('aria-invalid', 'true');
    entryRef.current?.select();
  };
  const closeEntry = (typed: string | null, refocus: boolean) => {
    // Once: the field's blur as it goes must not take the text a second time.
    if (entryRef.current === null || entryRef.current.dataset.closed !== undefined) return;
    entryRef.current.dataset.closed = '';
    setEntry(null);
    const parsed = typed === null ? null : read(typed);
    if (parsed !== null) change(fit(parsed));
    if (refocus) queueMicrotask(() => valueRef.current?.focus());
  };
  /** What the typed text will be stored as, where that is not what it reads; else the hint, if any. */
  const noteOf = (typed: string) => {
    const parsed = read(typed);
    if (parsed === null) return entryHint ?? null;
    const stored = format(fit(parsed));
    return stored === typed.trim() ? null : `${typed.trim()} → ${stored}`;
  };
  const note = entry === null ? null : noteOf(entry);
  const keyboard = inputMode ?? (parse === undefined && Number.isInteger(step) ? 'numeric' : 'decimal');

  // At a bound a button is `aria-disabled`, not `disabled`: the one just pressed keeps the focus.
  const button = (name: string, icon: 'remove' | 'plus', next: number | null, end: number) => {
    const direction = icon === 'remove' ? -1 : 1;
    return (
      <SbIconButton
        icon={icon}
        label={name}
        aria-controls={valueId}
        disabled={disabled}
        aria-disabled={next === null || (icon === 'remove' ? value <= end : value >= end) || undefined}
        onPointerDown={startHold(direction)}
        onPointerUp={stopHold}
        onPointerCancel={stopHold}
        onPointerLeave={stopHold}
        onContextMenu={(event) => event.preventDefault()}
        onKeyDown={(event) => {
          // A click from a key always steps, also after a hold that the pointer left or cancelled (no click cleared it).
          if (event.key === 'Enter' || event.key === ' ') hold.current.repeated = false;
        }}
        onClick={() => {
          // The release of a held button steps no more (the board's: a short click steps, a long press repeats).
          if (hold.current.repeated) {
            hold.current.repeated = false;
            return;
          }
          if (next !== null) change(next);
        }}
      />
    );
  };

  return (
    <SbBox {...rest} data-component="SbStepper" data-size={size} data-disabled={disabled || undefined}>
      {button(lessLabel, 'remove', lower, min)}
      {entry === null ? (
        <div
          ref={valueRef}
          id={valueId}
          data-part="value"
          className="sb-state-layer"
          role="spinbutton"
          tabIndex={disabled ? -1 : 0}
          aria-label={label}
          aria-labelledby={labelledBy}
          aria-valuenow={value}
          aria-valuemin={min}
          aria-valuemax={max}
          aria-valuetext={unit ? `${text} ${unit}` : text}
          aria-disabled={disabled || undefined}
          onKeyDown={handleKeyDown}
          onClick={openEntry}
        >
          <span data-part="text">
            <SbText {...typeOf(size, text)} tone="inherit">
              {text}
            </SbText>
          </span>
        </div>
      ) : (
        <div id={valueId} data-part="value" data-entry="">
          <SbText {...typeOf(size, entry)} tone="inherit" className="block w-full">
            <input
              ref={entryRef}
              data-part="entry"
              type="text"
              inputMode={keyboard}
              enterKeyHint="done"
              autoComplete="off"
              aria-label={label}
              aria-labelledby={labelledBy}
              aria-describedby={note === null ? undefined : noteId}
              value={entry}
              onChange={(event) => {
                event.target.removeAttribute('aria-invalid');
                setEntry(event.target.value);
              }}
              onKeyDown={(event) => {
                if (event.key === 'Enter') {
                  event.preventDefault();
                  if (read(entry) === null && entry.trim() !== '') refuse();
                  else closeEntry(entry, true);
                } else if (event.key === 'Escape') {
                  event.preventDefault();
                  event.stopPropagation();
                  closeEntry(null, true);
                }
              }}
              onBlur={() => closeEntry(entry, false)}
            />
          </SbText>
        </div>
      )}
      {button(moreLabel, 'plus', higher, max)}
      {note !== null && (
        <span id={noteId} data-part="entry-note" aria-live="polite">
          <SbText variant="label" tone="description">
            {note}
          </SbText>
        </span>
      )}
    </SbBox>
  );
}
