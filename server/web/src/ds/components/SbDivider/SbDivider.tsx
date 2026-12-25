import type { HTMLAttributes, Ref } from 'react';
import './SbDivider.css';

export type SbDividerOrientation = 'horizontal' | 'vertical';

export interface SbDividerProps extends HTMLAttributes<HTMLHRElement> {
  /** The line's own axis; a vertical one stretches to its row's height. @default 'horizontal' */
  orientation?: SbDividerOrientation;
  /** The `hr` element. @default undefined */
  ref?: Ref<HTMLHRElement>;
}

export function SbDivider({ orientation = 'horizontal', ...rest }: SbDividerProps) {
  return (
    <hr
      {...rest}
      data-component="SbDivider"
      data-orientation={orientation}
      aria-orientation={orientation === 'vertical' ? 'vertical' : undefined}
    />
  );
}
