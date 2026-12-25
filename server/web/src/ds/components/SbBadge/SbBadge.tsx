import type { HTMLAttributes, Ref } from 'react';
import type { SbTone } from '../../foundation/types';
import { SbText } from '../SbText';
import './SbBadge.css';

export type SbBadgeVariant = 'accent' | 'neutral' | 'warning';

export interface SbBadgeProps extends Omit<HTMLAttributes<HTMLSpanElement>, 'children'> {
  /** The tag's text. */
  label: string;
  /** What it signals. @default 'neutral' */
  variant?: SbBadgeVariant;
  /** The root element. @default undefined */
  ref?: Ref<HTMLSpanElement>;
}

const tones: Record<SbBadgeVariant, SbTone> = { accent: 'accent', neutral: 'description', warning: 'warning' };

export function SbBadge({ label, variant = 'neutral', ...rest }: SbBadgeProps) {
  return (
    <span {...rest} data-component="SbBadge" data-variant={variant}>
      <SbText variant="label" tone={tones[variant]}>
        {label}
      </SbText>
    </span>
  );
}
