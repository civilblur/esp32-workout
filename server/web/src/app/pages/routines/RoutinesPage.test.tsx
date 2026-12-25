import { act, screen, within } from '@testing-library/react';

import { copy } from '../../copy';
import { open, idOf } from './pageTest';

const words = copy.routines;
const rows = () => within(screen.getByRole('list', { name: words.list })).getAllByRole('link');

test('the list shows the routines with NEXT on the suggested one', async () => {
  await open('/routines');
  expect(screen.getByRole('heading', { level: 1, name: words.title })).toBeInTheDocument();
  expect(rows().map((row) => row.textContent)).toEqual([
    `Routine A${words.nextTag}Full body · 7 exercises`,
    'Routine BFull body · 7 exercises',
  ]);
});

test('a row opens its routine, NEW ROUTINE a new one', async () => {
  const { user } = await open('/routines');
  await user.click(rows()[1]!);
  expect(location.pathname).toBe(`/routines/${idOf('routine', 'Routine B')}`);
  await user.click(within(screen.getByRole('main')).getByRole('link', { name: words.title }));
  await user.click(screen.getByRole('button', { name: words.newRoutine }));
  expect(location.pathname).toBe('/routines/new');
  expect(screen.getByRole('textbox', { name: words.name })).toHaveValue('');
});

test('a type the web does not know shows as its own text', async () => {
  const { backend, replica } = await open('/routines');
  backend.change(idOf('routine', 'Routine A'), { type: 'conditioning' });
  await act(() => replica.refresh());
  expect(rows()[0]).toHaveTextContent('conditioning · 7 exercises');
});

test('wide, the rows run to the card\'s own lines', async () => {
  await open('/routines');
  expect(screen.getByRole('list', { name: words.list }).closest('[data-component="SbCard"]')).toHaveAttribute(
    'data-body-py',
    'none',
  );
});
