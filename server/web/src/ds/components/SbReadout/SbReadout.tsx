import type { CSSProperties, HTMLAttributes, Ref } from 'react';
import '../../foundation/motion.css';
import type { SbTextSize, SbTone } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbText } from '../SbText';
import './SbReadout.css';

export interface SbReadoutProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children'> {
  /** What the number is, above it. */
  label: string;
  /** The number. */
  value: string;
  /** After the value, small and dim (`/ 2`, `DAYS AGO`). @default undefined */
  unit?: string;
  /** 40 or 72 px. @default '2xl' */
  size?: Extract<SbTextSize, '2xl' | '3xl'>;
  /** The value's colour role. @default 'default' */
  tone?: Extract<SbTone, 'default' | 'accent'>;
  /** A line under the value. @default undefined */
  description?: string;
  /** The line's colour role. @default 'description' */
  descriptionTone?: Extract<SbTone, 'default' | 'description'>;
  /** A whole-number value counts up from 0 when it first shows (with motion on); a later value shows as it is.
   * @default false */
  countUp?: boolean;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

const WHOLE = /^\d+$/;

export function SbReadout({
  label,
  value,
  unit,
  size = '2xl',
  tone = 'default',
  description,
  descriptionTone = 'description',
  countUp = false,
  ...rest
}: SbReadoutProps) {
  // The figure stays in the text, read out and holding its width; the counter is drawn over it while it counts.
  const figure =
    countUp && WHOLE.test(value) ? (
      <span data-part="count" style={{ '--sb-readout-count-end': Number(value) } as CSSProperties}>
        <span data-part="figure">{value}</span>
      </span>
    ) : (
      value
    );
  return (
    <SbBox {...rest} data-component="SbReadout" data-size={size} direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbText variant="display" size={size} tone={tone}>
        {figure}
        {unit && (
          <SbText variant="body" tone="description">
            {` ${unit}`}
          </SbText>
        )}
      </SbText>
      {description && (
        <SbText variant="body" tone={descriptionTone}>
          {description}
        </SbText>
      )}
    </SbBox>
  );
}
