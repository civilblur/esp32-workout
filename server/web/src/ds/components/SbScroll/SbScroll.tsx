import type { HTMLAttributes, ReactNode, Ref } from 'react';
import { cx } from '../../foundation/cx';
import './SbScroll.css';

export type SbScrollAxis = 'y' | 'x' | 'both';

export interface SbScrollProps extends HTMLAttributes<HTMLDivElement> {
  /** Which way the content scrolls. @default 'y' */
  axis?: SbScrollAxis;
  /** Structural classes (a height, say), applied last. @default undefined */
  className?: string;
  /** The scrolling element, for scroll-to and sticky work. @default undefined */
  viewportRef?: Ref<HTMLDivElement>;
  /** The content. @default undefined */
  children?: ReactNode;
}

const axisClasses: Record<SbScrollAxis, string> = {
  y: 'overflow-y-auto',
  x: 'overflow-x-auto',
  both: 'overflow-auto',
};

export function SbScroll({ axis = 'y', className, viewportRef, ...rest }: SbScrollProps) {
  return (
    <div
      {...rest}
      ref={viewportRef}
      data-component="SbScroll"
      data-axis={axis}
      // `min-*-0`: a flex child would otherwise grow to its content and never scroll.
      className={cx(axisClasses[axis], 'min-h-0 min-w-0', className)}
    />
  );
}
