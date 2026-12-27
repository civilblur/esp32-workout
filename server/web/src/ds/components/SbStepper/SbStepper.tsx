import { useId, type HTMLAttributes, type KeyboardEvent, type Ref } from 'react';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { SbBox } from '../SbBox';
import { SbIconButton } from '../SbIconButton';
import { SbText } from '../SbText';
import './SbStepper.css';

export interface SbStepperProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children' | 'onChange'> {
  /** The value's name, read out; no text is shown. `aria-labelledby` (a visible label's id) wins over it. */
  label: string;
  /** The number. */
  value: number;
  /** A button or a key asks for this number. */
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
  /** A small word or sign after the value. @default undefined */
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

export function SbStepper({
  label,
  value,
  onValueChange,
  min,
  max,
  step = 1,
  stepTo,
  format = String,
  unit,
  lessLabel,
  moreLabel,
  size = 'md',
  disabled = false,
  'aria-labelledby': labelledBy,
  ...rest
}: SbStepperProps) {
  const valueId = useId();
  const text = format(value);

  const change = (next: number) => {
    // Rounded: 0.1 steps would otherwise drift.
    const bounded = Math.min(max, Math.max(min, Math.round(next * 1e6) / 1e6));
    if (!disabled && bounded !== value) onValueChange(bounded);
  };
  // With `stepTo`, the numbers one press reaches; none: that way is at its end.
  const lower = stepTo ? stepTo(value, -1) : value - step;
  const higher = stepTo ? stepTo(value, 1) : value + step;
  const handleKeyDown = (event: KeyboardEvent) => {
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
  // At a bound a button is `aria-disabled`, not `disabled`: the one just pressed keeps the focus.
  const button = (name: string, icon: 'remove' | 'plus', next: number | null, bound: number) => (
    <SbIconButton
      icon={icon}
      label={name}
      aria-controls={valueId}
      disabled={disabled}
      aria-disabled={next === null || (icon === 'remove' ? value <= bound : value >= bound) || undefined}
      onClick={() => next !== null && change(next)}
    />
  );

  return (
    <SbBox {...rest} data-component="SbStepper" data-size={size} data-disabled={disabled || undefined}>
      {button(lessLabel, 'remove', lower, min)}
      <div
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
      >
        <SbBox as="span" data-part="text" direction="row" gap="2xs" align="baseline">
          <SbText {...(size === 'xl' ? readout : plain)} tone="inherit">
            {text}
          </SbText>
          {unit && (
            <SbText variant="body" tone={disabled ? 'inherit' : 'description'}>
              {unit}
            </SbText>
          )}
        </SbBox>
      </div>
      {button(moreLabel, 'plus', higher, max)}
    </SbBox>
  );
}
