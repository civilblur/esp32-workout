// The one table of type and tone classes, for SbText and SbHeading.
import { cx } from '../../foundation/cx';
import type { SbTextSize, SbTone } from '../../foundation/types';

export type SbTextVariant = 'label' | 'body' | 'title' | 'headline' | 'display';

/** A role and the sizes it comes in; only `display` has no default. */
export type SbTextType =
  | { variant: 'label'; size?: 'xs' | 'sm' }
  | { variant: 'body'; size?: 'md' }
  | { variant: 'title'; size?: 'lg' }
  | { variant: 'headline'; size?: 'xl' }
  | { variant: 'display'; size: '2xl' | '3xl' };

const defaultSizes: Record<SbTextVariant, SbTextSize> = {
  label: 'xs',
  body: 'md',
  title: 'lg',
  headline: 'xl',
  display: '2xl',
};

const typeClasses: Record<SbTextVariant, Partial<Record<SbTextSize, string>>> = {
  label: { xs: 'text-sb-label-xs', sm: 'text-sb-label-sm' },
  body: { md: 'text-sb-body-md' },
  title: { lg: 'text-sb-title-lg' },
  headline: { xl: 'text-sb-headline-xl' },
  display: { '2xl': 'text-sb-display-2xl', '3xl': 'text-sb-display-3xl' },
};

// `accent` is the text-safe accent; `inherit` leaves the colour to the control around the text.
const toneClasses: Record<SbTone, string> = {
  default: 'text-sb-on-surface',
  description: 'text-sb-description',
  accent: 'text-sb-accent-strong',
  warning: 'text-sb-warning',
  inherit: 'text-inherit',
};

export function resolveText(variant: SbTextVariant, size: SbTextSize | undefined, tone: SbTone) {
  const resolved = size ?? defaultSizes[variant];
  return { size: resolved, className: cx(typeClasses[variant][resolved], toneClasses[tone]) };
}
