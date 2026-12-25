import type { ComponentPropsWithRef, ElementType, ReactNode } from 'react';
import { cx } from '../../foundation/cx';
import {
  resolveDimension,
  resolveLayout,
  resolveMargin,
  resolvePadding,
  type SbDimensionProps,
  type SbLayoutProps,
  type SbMarginProps,
  type SbPaddingProps,
} from '../../foundation/props';

export type SbBoxElement =
  | 'div'
  | 'section'
  | 'header'
  | 'footer'
  | 'nav'
  | 'main'
  | 'aside'
  | 'ul'
  | 'li'
  | 'form'
  | 'span';

interface SbBoxOwnProps extends SbPaddingProps, SbMarginProps, SbLayoutProps, SbDimensionProps {
  /** The element rendered. @default 'div' */
  as?: SbBoxElement;
  /** Structural classes no prop covers, applied last. @default undefined */
  className?: string;
  /** The content. @default undefined */
  children?: ReactNode;
}

/** The box's props and the attributes of its element, `ref` included. */
export type SbBoxProps<Element extends SbBoxElement = 'div'> = SbBoxOwnProps & { as?: Element } & Omit<
    ComponentPropsWithRef<Element>,
    keyof SbBoxOwnProps
  >;

export function SbBox<Element extends SbBoxElement = 'div'>(props: SbBoxProps<Element>) {
  const {
    as = 'div',
    className,
    p,
    px,
    py,
    pt,
    pb,
    ps,
    pe,
    m,
    mx,
    my,
    mt,
    mb,
    direction,
    gap,
    align,
    justify,
    wrap,
    width,
    grow,
    maxWidth,
    ...rest
  } = props as SbBoxOwnProps;
  const Root = as as ElementType;
  const classes = cx(
    resolveLayout({ direction, gap, align, justify, wrap }),
    resolvePadding({ p, px, py, pt, pb, ps, pe }),
    resolveMargin({ m, mx, my, mt, mb }),
    resolveDimension({ width, grow, maxWidth }),
    className,
  );
  return <Root data-component="SbBox" {...rest} className={classes || undefined} />;
}
