// What a field tells the control inside it.
import { createContext, useContext, type AriaAttributes } from 'react';
import { cx } from '../../foundation/cx';

export interface SbFieldState {
  /** The control's id; the label names it. */
  id: string;
  /** The ids of the description and the error. */
  describedBy?: string;
  invalid: boolean;
}

export const SbFieldContext = createContext<SbFieldState | null>(null);

/** The caller's own attributes that the field adds to, not replaces. */
type SbControlAria = Pick<AriaAttributes, 'aria-describedby' | 'aria-invalid'>;

/** The attributes a control takes from its field. */
export function useSbFieldControl(own: SbControlAria) {
  const field = useContext(SbFieldContext);
  if (!field) throw new Error('SbField.Input, Select and TextArea go inside SbField');
  return {
    id: field.id,
    'aria-describedby': cx(field.describedBy, own['aria-describedby']) || undefined,
    'aria-invalid': field.invalid || own['aria-invalid'],
  };
}
