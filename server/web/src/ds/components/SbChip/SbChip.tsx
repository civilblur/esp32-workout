import type { ButtonHTMLAttributes, Ref } from 'react';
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
  /** The `button` element. @default undefined */
  ref?: Ref<HTMLButtonElement>;
}

export function SbChip({ label, pressed, onPressedChange, className, ...rest }: SbChipProps) {
  return (
    <button
      {...rest}
      type="button"
      onClick={() => onPressedChange(!pressed)}
      aria-pressed={pressed}
      data-component="SbChip"
      data-pressed={pressed || undefined}
      data-disabled={rest.disabled || undefined}
      className={cx('sb-state-layer', className)}
    >
      <SbText variant="body" tone="inherit">
        {label}
      </SbText>
    </button>
  );
}
