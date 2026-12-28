import type { InputHTMLAttributes, Ref } from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/stateLayer.css';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import './SbCheckbox.css';

export interface SbCheckboxProps extends Omit<
  InputHTMLAttributes<HTMLInputElement>,
  'children' | 'type' | 'checked' | 'defaultChecked' | 'onChange' | 'size'
> {
  /** The text beside the box, which names it. */
  label: string;
  /** Ticked. */
  checked: boolean;
  /** It was ticked or cleared. */
  onCheckedChange: (checked: boolean) => void;
  /** Unavailable. @default false */
  disabled?: boolean;
  /** Structural classes, applied to the root. @default undefined */
  className?: string;
  /** The `input` element. @default undefined */
  ref?: Ref<HTMLInputElement>;
}

/** One on/off choice with its text beside it: a native checkbox under the mockups' 18 px box and its check. */
export function SbCheckbox({ label, checked, onCheckedChange, disabled, className, ...rest }: SbCheckboxProps) {
  return (
    <label data-component="SbCheckbox" data-disabled={disabled || undefined} className={cx(className)}>
      {/* The state layer and its disabled mark on one element, as SbRadio: a disabled box takes no tint. */}
      <span data-part="box" data-disabled={disabled || undefined} className="sb-state-layer">
        <input
          {...rest}
          type="checkbox"
          checked={checked}
          disabled={disabled}
          onChange={(event) => onCheckedChange(event.currentTarget.checked)}
        />
        <span data-part="mark" aria-hidden="true">
          {checked && <SbIcon name="check" size="sm" />}
        </span>
      </span>
      <SbText variant="body" tone="inherit">
        {label}
      </SbText>
    </label>
  );
}
