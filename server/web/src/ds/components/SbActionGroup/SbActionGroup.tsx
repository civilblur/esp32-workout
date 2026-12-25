import type { HTMLAttributes, ReactNode, Ref } from 'react';
import type { SbJustify } from '../../foundation/types';
import { SbBox } from '../SbBox';

export interface SbActionGroupProps extends HTMLAttributes<HTMLDivElement> {
  /** Where the actions sit along the row. @default 'start' */
  align?: Extract<SbJustify, 'start' | 'end' | 'between'>;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
  /** The actions, and a status text beside them. */
  children: ReactNode;
}

export function SbActionGroup({ align = 'start', ...rest }: SbActionGroupProps) {
  return (
    <SbBox {...rest} data-component="SbActionGroup" direction="row" gap="sm" align="center" justify={align} wrap />
  );
}
