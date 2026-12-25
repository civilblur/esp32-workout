import type { InputHTMLAttributes, Ref } from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import './SbRadio.css';

export interface SbRadioProps extends Omit<
  InputHTMLAttributes<HTMLInputElement>,
  'children' | 'type' | 'name' | 'value' | 'checked' | 'defaultChecked' | 'onChange' | 'size' | 'aria-label'
> {
  /** The group: radios with one name are one choice. */
  name: string;
  /** What this one chooses. */
  value: string;
  /** Chosen. */
  checked: boolean;
  /** This one was chosen. */
  onCheckedChange: (checked: boolean) => void;
  /** The radio's name; no text is shown. */
  label: string;
  /** Unavailable. @default false */
  disabled?: boolean;
  /** Structural classes, applied to the root. @default undefined */
  className?: string;
  /** The `input` element. @default undefined */
  ref?: Ref<HTMLInputElement>;
}

export function SbRadio({ label, onCheckedChange, disabled, className, ...rest }: SbRadioProps) {
  return (
    <span
      data-component="SbRadio"
      data-disabled={disabled || undefined}
      className={cx('sb-state-layer', className)}
    >
      <input
        {...rest}
        type="radio"
        aria-label={label}
        disabled={disabled}
        onChange={(event) => onCheckedChange(event.currentTarget.checked)}
      />
      <span data-part="ring" aria-hidden="true" />
    </span>
  );
}
