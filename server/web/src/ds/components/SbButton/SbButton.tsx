import type { ButtonHTMLAttributes, MouseEvent, Ref } from 'react';
import { cx } from '../../foundation/cx';
import { resolveDimension, type SbDimensionProps } from '../../foundation/props';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { SbIcon, type SbIconName } from '../SbIcon';
import { SbText } from '../SbText';
import './SbButton.css';

export type SbButtonVariant = 'primary' | 'secondary' | 'ghost';
export type SbButtonSize = 'md' | 'lg';

export interface SbButtonProps
  extends
    Omit<ButtonHTMLAttributes<HTMLButtonElement>, 'children' | 'type' | 'onClick' | 'aria-label'>,
    Pick<SbDimensionProps, 'width'> {
  /** The button's text. */
  label: string;
  /** Emphasis. @default 'secondary' */
  variant?: SbButtonVariant;
  /** 44 or 48 px high. @default 'md' */
  size?: SbButtonSize;
  /** As wide as its text, or its row. @default 'auto' */
  width?: SbDimensionProps['width'];
  /** An icon before the text. @default undefined */
  iconStart?: SbIconName;
  /** Unavailable. @default false */
  disabled?: boolean;
  /** Busy: it ignores clicks and keeps the focus. @default false */
  loading?: boolean;
  /** `submit` sends the form around it. @default 'button' */
  type?: 'button' | 'submit';
  /** A click, or Enter or Space. @default undefined */
  onClick?: () => void;
  /** The name read out, where the label alone does not say enough. @default undefined */
  ariaLabel?: string;
  /** The `button` element. @default undefined */
  ref?: Ref<HTMLButtonElement>;
}

export function SbButton({
  label,
  variant = 'secondary',
  size = 'md',
  width = 'auto',
  iconStart,
  loading = false,
  type = 'button',
  onClick,
  ariaLabel,
  className,
  ...rest
}: SbButtonProps) {
  // Not `disabled` while loading: that would drop the focus. Preventing the default also stops a submit.
  const handleClick = (event: MouseEvent) => {
    if (loading) event.preventDefault();
    else onClick?.();
  };
  return (
    <button
      {...rest}
      type={type}
      onClick={handleClick}
      aria-label={ariaLabel}
      aria-busy={loading || undefined}
      aria-disabled={loading || undefined}
      data-component="SbButton"
      data-variant={variant}
      data-size={size}
      data-disabled={rest.disabled || undefined}
      data-loading={loading || undefined}
      className={cx('sb-state-layer', resolveDimension({ width }), className)}
    >
      {iconStart && <SbIcon name={iconStart} size="sm" />}
      <SbText variant="label" size="sm" tone="inherit">
        {label}
      </SbText>
    </button>
  );
}
