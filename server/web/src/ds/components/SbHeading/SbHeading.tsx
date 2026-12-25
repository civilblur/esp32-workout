import type { HTMLAttributes, ReactNode, Ref } from 'react';
import { cx } from '../../foundation/cx';
import type { SbTone } from '../../foundation/types';
import { resolveText } from '../SbText/resolveText';

export type SbHeadingLevel = 1 | 2 | 3;
export type SbHeadingVariant = 'headline' | 'title' | 'label';

export interface SbHeadingProps extends HTMLAttributes<HTMLHeadingElement> {
  /** The rank in the page's outline: `h1`, `h2` or `h3`. */
  level: SbHeadingLevel;
  /** The look. @default 'headline' at level 1, 'label' below it */
  variant?: SbHeadingVariant;
  /** The colour role. @default 'description' for a label, else 'default' */
  tone?: SbTone;
  /** The root element. @default undefined */
  ref?: Ref<HTMLHeadingElement>;
  /** The heading's text. */
  children: ReactNode;
}

const elements = { 1: 'h1', 2: 'h2', 3: 'h3' } as const;

export function SbHeading({ level, variant, tone, className, ...rest }: SbHeadingProps) {
  const Root = elements[level];
  const look = variant ?? (level === 1 ? 'headline' : 'label');
  const text = resolveText(look, undefined, tone ?? (look === 'label' ? 'description' : 'default'));
  return <Root {...rest} data-component="SbHeading" data-variant={look} className={cx(text.className, className)} />;
}
