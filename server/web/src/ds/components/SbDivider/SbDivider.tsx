import type { HTMLAttributes, Ref } from 'react';
import '../../foundation/motion.css';
import './SbDivider.css';

export type SbDividerOrientation = 'horizontal' | 'vertical';

export interface SbDividerProps extends HTMLAttributes<HTMLHRElement> {
  /** The line's own axis; a vertical one stretches to its row's height. @default 'horizontal' */
  orientation?: SbDividerOrientation;
  /** The `hr` element. @default undefined */
  ref?: Ref<HTMLHRElement>;
}

/** A hairline. When it appears it draws in from its start (with motion on). */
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
