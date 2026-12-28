import type { ButtonHTMLAttributes, ReactNode, Ref } from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { SbText } from '../SbText';
import './SbChip.css';

export interface SbChipProps extends Omit<
  ButtonHTMLAttributes<HTMLButtonElement>,
  'children' | 'type' | 'onClick' | 'aria-pressed'
> {
  /** The chip's text. */
  label: string;
  /** On or off. */
  pressed: boolean;
  /** Asks for the other state. */
  onPressedChange: (pressed: boolean) => void;
  /** Unavailable. @default false */
  disabled?: boolean;
  /** Before the label: a picture of what it names (a muscle group's figure); decoration, the label names it.
   * @default undefined */
  start?: ReactNode;
  /** The `button` element. @default undefined */
  ref?: Ref<HTMLButtonElement>;
}

export function SbChip({ label, pressed, onPressedChange, start, className, ...rest }: SbChipProps) {
  return (
    <button
      {...rest}
      type="button"
      onClick={() => onPressedChange(!pressed)}
      aria-pressed={pressed}
      data-component="SbChip"
      data-pressed={pressed || undefined}
      data-disabled={rest.disabled || undefined}
      data-start={start ? true : undefined}
      className={cx('sb-state-layer', className)}
    >
      {start && (
        <span data-part="start" aria-hidden="true">
          {start}
        </span>
      )}
      <SbText variant="body" tone="inherit">
        {label}
      </SbText>
    </button>
  );
}
