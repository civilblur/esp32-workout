import type { ButtonHTMLAttributes, Ref } from 'react';
import { cx } from '../../foundation/cx';
import type { SbTone } from '../../foundation/types';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import type { SbButtonVariant } from '../SbButton';
import { SbIcon, type SbIconName, type SbIconSize } from '../SbIcon';
import './SbIconButton.css';

export type SbIconButtonVariant = Extract<SbButtonVariant, 'secondary' | 'ghost'>;

export type SbIconButtonTone = Extract<SbTone, 'default' | 'description'>;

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
  /** The icon's colour: `description` is the dim one, for remove and drag. @default 'default' */
  tone?: SbIconButtonTone;
  /** 16, 20 or 24 px; the button stays 44. @default 'sm' */
  iconSize?: SbIconSize;
  /** Unavailable. `aria-disabled` does the same and keeps the focus. @default false */
  disabled?: boolean;
  /** A click, or Enter or Space. @default undefined */
  onClick?: () => void;
  /** The `button` element. @default undefined */
  ref?: Ref<HTMLButtonElement>;
}

export function SbIconButton({
  icon,
  label,
  variant = 'ghost',
  tone = 'default',
  iconSize = 'sm',
  onClick,
  className,
  ...rest
}: SbIconButtonProps) {
  const ariaDisabled = rest['aria-disabled'] === true || rest['aria-disabled'] === 'true';
  return (
    <button
      {...rest}
      type="button"
      onClick={() => {
        if (!ariaDisabled) onClick?.();
      }}
      aria-label={label}
      data-component="SbIconButton"
      data-variant={variant}
      data-tone={tone}
      data-disabled={rest.disabled || ariaDisabled || undefined}
      className={cx('sb-state-layer', className)}
    >
      <SbIcon name={icon} size={iconSize} />
    </button>
  );
}
