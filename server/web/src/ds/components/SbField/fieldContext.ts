// What a field tells the control inside it.
import { createContext, useContext, type AriaAttributes } from 'react';
import { cx } from '../../foundation/cx';

export interface SbFieldState {
  /** The control's id; the label names it. */
  id: string;
  /** The label's own id and text: what names a list the control opens (`SbSelect`). */
  labelId: string;
  label: string;
  /** The ids of the description and the error. */
  describedBy?: string;
  invalid: boolean;
}

export const SbFieldContext = createContext<SbFieldState | null>(null);

/** The caller's own attributes that the field adds to, not replaces. */
type SbControlAria = Pick<AriaAttributes, 'aria-describedby' | 'aria-invalid'>;

/** The field around a control, for a control that needs more than its attributes (`SbSelect`). */
export function useSbField(): SbFieldState {
  const field = useContext(SbFieldContext);
  if (!field) throw new Error('A field control goes inside SbField');
  return field;
}

/** The attributes a control takes from its field. */
export function useSbFieldControl(own: SbControlAria) {
  const field = useSbField();
  return {
    id: field.id,
    'aria-describedby': cx(field.describedBy, own['aria-describedby']) || undefined,
    'aria-invalid': field.invalid || own['aria-invalid'],
  };
}
