// The shared prop mixins, each with one resolver. Every class is written out in full: Tailwind reads the source as text.
// A side beats an axis and an axis beats all: Tailwind orders the shorthand before the longhand, so all are emitted.
import { cx } from './cx';
import type { SbAlign, SbDirection, SbJustify, SbSpacing } from './types';

export interface SbPaddingProps {
  p?: SbSpacing;
  px?: SbSpacing;
  py?: SbSpacing;
  pt?: SbSpacing;
  pb?: SbSpacing;
  ps?: SbSpacing;
  pe?: SbSpacing;
}

export interface SbMarginProps {
  m?: SbSpacing;
  mx?: SbSpacing;
  my?: SbSpacing;
  mt?: SbSpacing;
  mb?: SbSpacing;
}

export interface SbLayoutProps {
  direction?: SbDirection;
  gap?: SbSpacing;
  align?: SbAlign;
  justify?: SbJustify;
  wrap?: boolean;
}

export interface SbDimensionProps {
  width?: 'auto' | 'full';
  grow?: boolean;
  /** `page` is 1200 px, `layer` 26rem. */
  maxWidth?: 'none' | 'page' | 'layer';
}

const paddingClasses: Record<keyof SbPaddingProps, Record<SbSpacing, string>> = {
  p: {
    none: 'p-0',
    '2xs': 'p-sb-2xs',
    xs: 'p-sb-xs',
    sm: 'p-sb-sm',
    md: 'p-sb-md',
    lg: 'p-sb-lg',
    xl: 'p-sb-xl',
  },
  px: {
    none: 'px-0',
    '2xs': 'px-sb-2xs',
    xs: 'px-sb-xs',
    sm: 'px-sb-sm',
    md: 'px-sb-md',
    lg: 'px-sb-lg',
    xl: 'px-sb-xl',
  },
  py: {
    none: 'py-0',
    '2xs': 'py-sb-2xs',
    xs: 'py-sb-xs',
    sm: 'py-sb-sm',
    md: 'py-sb-md',
    lg: 'py-sb-lg',
    xl: 'py-sb-xl',
  },
  pt: {
    none: 'pt-0',
    '2xs': 'pt-sb-2xs',
    xs: 'pt-sb-xs',
    sm: 'pt-sb-sm',
    md: 'pt-sb-md',
    lg: 'pt-sb-lg',
    xl: 'pt-sb-xl',
  },
  pb: {
    none: 'pb-0',
    '2xs': 'pb-sb-2xs',
    xs: 'pb-sb-xs',
    sm: 'pb-sb-sm',
    md: 'pb-sb-md',
    lg: 'pb-sb-lg',
    xl: 'pb-sb-xl',
  },
  ps: {
    none: 'ps-0',
    '2xs': 'ps-sb-2xs',
    xs: 'ps-sb-xs',
    sm: 'ps-sb-sm',
    md: 'ps-sb-md',
    lg: 'ps-sb-lg',
    xl: 'ps-sb-xl',
  },
  pe: {
    none: 'pe-0',
    '2xs': 'pe-sb-2xs',
    xs: 'pe-sb-xs',
    sm: 'pe-sb-sm',
    md: 'pe-sb-md',
    lg: 'pe-sb-lg',
    xl: 'pe-sb-xl',
  },
};

const marginClasses: Record<keyof SbMarginProps, Record<SbSpacing, string>> = {
  m: {
    none: 'm-0',
    '2xs': 'm-sb-2xs',
    xs: 'm-sb-xs',
    sm: 'm-sb-sm',
    md: 'm-sb-md',
    lg: 'm-sb-lg',
    xl: 'm-sb-xl',
  },
  mx: {
    none: 'mx-0',
    '2xs': 'mx-sb-2xs',
    xs: 'mx-sb-xs',
    sm: 'mx-sb-sm',
    md: 'mx-sb-md',
    lg: 'mx-sb-lg',
    xl: 'mx-sb-xl',
  },
  my: {
    none: 'my-0',
    '2xs': 'my-sb-2xs',
    xs: 'my-sb-xs',
    sm: 'my-sb-sm',
    md: 'my-sb-md',
    lg: 'my-sb-lg',
    xl: 'my-sb-xl',
  },
  mt: {
    none: 'mt-0',
    '2xs': 'mt-sb-2xs',
    xs: 'mt-sb-xs',
    sm: 'mt-sb-sm',
    md: 'mt-sb-md',
    lg: 'mt-sb-lg',
    xl: 'mt-sb-xl',
  },
  mb: {
    none: 'mb-0',
    '2xs': 'mb-sb-2xs',
    xs: 'mb-sb-xs',
    sm: 'mb-sb-sm',
    md: 'mb-sb-md',
    lg: 'mb-sb-lg',
    xl: 'mb-sb-xl',
  },
};

const gapClasses: Record<SbSpacing, string> = {
  none: 'gap-0',
  '2xs': 'gap-sb-2xs',
  xs: 'gap-sb-xs',
  sm: 'gap-sb-sm',
  md: 'gap-sb-md',
  lg: 'gap-sb-lg',
  xl: 'gap-sb-xl',
};

const directionClasses: Record<SbDirection, string> = { row: 'flex-row', column: 'flex-col' };

const alignClasses: Record<SbAlign, string> = {
  start: 'items-start',
  center: 'items-center',
  end: 'items-end',
  stretch: 'items-stretch',
  baseline: 'items-baseline',
};

const justifyClasses: Record<SbJustify, string> = {
  start: 'justify-start',
  center: 'justify-center',
  end: 'justify-end',
  between: 'justify-between',
};

const widthClasses: Record<NonNullable<SbDimensionProps['width']>, string> = { auto: 'w-auto', full: 'w-full' };

const maxWidthClasses: Record<NonNullable<SbDimensionProps['maxWidth']>, string> = {
  none: 'max-w-none',
  page: 'max-w-sb-page',
  layer: 'max-w-sb-layer',
};

/** The classes of one spacing mixin, in the table's order. Other props of the component are ignored. */
function resolveSpacing<Prop extends string>(
  tables: Record<Prop, Record<SbSpacing, string>>,
  props: Partial<Record<Prop, SbSpacing>>,
): string {
  const names = Object.keys(tables) as Prop[];
  return cx(...names.map((name) => props[name] && tables[name][props[name]]));
}

export function resolvePadding(props: SbPaddingProps): string {
  return resolveSpacing(paddingClasses, props);
}

export function resolveMargin(props: SbMarginProps): string {
  return resolveSpacing(marginClasses, props);
}

/** A flex container as soon as one layout prop is set. */
export function resolveLayout({ direction, gap, align, justify, wrap }: SbLayoutProps): string {
  const classes = cx(
    direction && directionClasses[direction],
    gap && gapClasses[gap],
    align && alignClasses[align],
    justify && justifyClasses[justify],
    wrap && 'flex-wrap',
  );
  return classes && `flex ${classes}`;
}

export function resolveDimension({ width, grow, maxWidth }: SbDimensionProps): string {
  return cx(width && widthClasses[width], grow && 'grow', maxWidth && maxWidthClasses[maxWidth]);
}
