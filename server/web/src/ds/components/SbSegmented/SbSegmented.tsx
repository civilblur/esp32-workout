import { useId, type HTMLAttributes, type Ref } from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { SbBox } from '../SbBox';
import type { SbOptionItem } from '../SbField';
import { SbText } from '../SbText';
import './SbSegmented.css';

export interface SbSegmentedProps<T extends string> extends Omit<
  HTMLAttributes<HTMLDivElement>,
  'children' | 'onChange'
> {
  /** The group's name, read out; no text is shown. */
  label: string;
  /** The chosen option's value. */
  value: T;
  /** Another one was chosen. */
  onValueChange: (value: T) => void;
  /** The segments, in order. */
  options: (SbOptionItem & { value: T })[];
  /** As wide as its segments, or its row in equal parts. @default 'auto' */
  width?: 'auto' | 'full';
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

export function SbSegmented<T extends string>({
  label,
  value,
  onValueChange,
  options,
  width = 'auto',
  className,
  ...rest
}: SbSegmentedProps<T>) {
  const name = useId();
  return (
    <SbBox
      {...rest}
      role="radiogroup"
      aria-label={label}
      data-component="SbSegmented"
      data-width={width}
      className={cx(width === 'full' ? 'w-full' : 'w-fit', className)}
    >
      {options.map((option) => (
        <label
          key={option.value}
          data-part="segment"
          data-selected={option.value === value || undefined}
          data-disabled={option.disabled || undefined}
          className="sb-state-layer"
        >
          <input
            type="radio"
            name={name}
            value={option.value}
            checked={option.value === value}
            disabled={option.disabled}
            onChange={() => onValueChange(option.value)}
          />
          <SbText variant="label" size="sm" tone="inherit">
            {option.label}
          </SbText>
        </label>
      ))}
    </SbBox>
  );
}
