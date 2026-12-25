// What a field tells the control inside it.
import { createContext, useContext } from 'react';

export interface SbFieldState {
  /** The control's id; the label names it. */
  id: string;
  /** The ids of the description and the error. */
  describedBy?: string;
  invalid: boolean;
}

export const SbFieldContext = createContext<SbFieldState | null>(null);

/** The attributes a control takes from its field. */
export function useSbFieldControl() {
  const field = useContext(SbFieldContext);
  if (!field) throw new Error('SbField.Input, Select and TextArea go inside SbField');
  return { id: field.id, 'aria-describedby': field.describedBy, 'aria-invalid': field.invalid || undefined };
}
