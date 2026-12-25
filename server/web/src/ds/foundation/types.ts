// The unions that are one design decision: changing one changes every consumer.
import type { ReactNode } from 'react';

export const SB_SPACINGS = ['none', '2xs', 'xs', 'sm', 'md', 'lg', 'xl'] as const;

export type SbSpacing = (typeof SB_SPACINGS)[number];
export type SbTextSize = 'xs' | 'sm' | 'md' | 'lg' | 'xl' | '2xl' | '3xl';
export type SbAlign = 'start' | 'center' | 'end' | 'stretch' | 'baseline';
export type SbJustify = 'start' | 'center' | 'end' | 'between';
export type SbDirection = 'row' | 'column';
export type SbTone = 'default' | 'description' | 'accent' | 'warning' | 'inherit';
/** The page widths of `docs/mockups/RESPONSIVE.md`: wide ≥ 900 px, medium 600–899, phone < 600. */
export type SbWidth = 'phone' | 'medium' | 'wide';

export type { SbTheme } from '../tokens/source';
export type { SbComponentLayer } from './layers';

/** One entry of a component's `SbX.examples.tsx`, rendered by the showcase and the tests. */
export interface SbExample {
  name: string;
  render: () => ReactNode;
}
