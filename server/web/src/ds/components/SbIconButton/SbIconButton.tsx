import type { ButtonHTMLAttributes, Ref } from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/stateLayer.css';
import type { SbButtonVariant } from '../SbButton';
import { SbIcon, type SbIconName } from '../SbIcon';
import './SbIconButton.css';

export type SbIconButtonVariant = Extract<SbButtonVariant, 'secondary' | 'ghost'>;

export interface SbIconButtonProps extends Omit<
  ButtonHTMLAttributes<HTMLButtonElement>,
  'children' | 'type' | 'onClick' | 'aria-label'
> {
  /** Which icon. */
  icon: SbIconName;
  /** The button's name; nothing else says what it does. */
  label: string;
  /** With the outline or bare. @default 'ghost' */
  variant?: SbIconButtonVariant;
  /** Unavailable. @default false */
  disabled?: boolean;
  /** A click, or Enter or Space. @default undefined */
  onClick?: () => void;
  /** The `button` element. @default undefined */
  ref?: Ref<HTMLButtonElement>;
}

export function SbIconButton({ icon, label, variant = 'ghost', onClick, className, ...rest }: SbIconButtonProps) {
  return (
    <button
      {...rest}
      type="button"
      onClick={() => onClick?.()}
      aria-label={label}
      data-component="SbIconButton"
      data-variant={variant}
      className={cx('sb-state-layer', className)}
    >
      <SbIcon name={icon} />
    </button>
  );
}
