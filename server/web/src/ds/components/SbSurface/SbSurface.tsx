import type { ElementType, HTMLAttributes, ReactNode, Ref } from 'react';
import type { SbBoxElement } from '../SbBox';
import '../../foundation/motion.css';
import './SbSurface.css';

export type SbSurfaceFill = 'none' | 'accent-container' | 'accent-fade';

export interface SbSurfaceProps extends HTMLAttributes<HTMLElement> {
  /** The 1 px line around it. @default true */
  outline?: boolean;
  /** The 45° cut corner at the top end, drawn as two layers. @default false */
  cut?: boolean;
  /** The background. @default 'none' */
  fill?: SbSurfaceFill;
  /** The element rendered. @default 'div' */
  as?: SbBoxElement;
  /** Structural classes, applied to the root. @default undefined */
  className?: string;
  /** The root element. @default undefined */
  ref?: Ref<HTMLElement>;
  /** The content; inside the face when cut. @default undefined */
  children?: ReactNode;
}

export function SbSurface({ outline = true, cut = false, fill = 'none', as = 'div', children, ...rest }: SbSurfaceProps) {
  const Root = as as ElementType;
  return (
    <Root
      {...rest}
      data-component="SbSurface"
      data-part={cut ? 'frame' : undefined}
      data-outline={outline || undefined}
      data-cut={cut || undefined}
      data-fill={fill}
    >
      {cut ? <div data-part="face">{children}</div> : children}
    </Root>
  );
}
