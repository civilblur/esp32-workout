// Picks an option of an `SbSelect` as a user does: opens the field, then clicks the option by its name.
import { screen } from '@testing-library/react';
import type { UserEvent } from '@testing-library/user-event';

export async function pick(user: UserEvent, field: HTMLElement, name: string): Promise<void> {
  await user.click(field);
  await user.click(screen.getByRole('option', { name }));
}

/** The options' names, the field opened and closed again. */
export async function optionNames(user: UserEvent, field: HTMLElement): Promise<string[]> {
  await user.click(field);
  const names = screen.getAllByRole('option').map((option) => option.textContent ?? '');
  await user.keyboard('{Escape}');
  return names;
}
