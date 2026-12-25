import { act, fireEvent, screen, within } from '@testing-library/react';

import { ApiError, type ApiClient } from '../../../api/client';
import type { WebWrite } from '../../../api/types';
import { copy } from '../../copy';
import { idOf, open } from './pageTest';

const words = copy.routines;
const A = idOf('routine', 'Routine A');
const B = idOf('routine', 'Routine B');
const exercise = (name: string) => idOf('exercise', name);

const openB = (width = 1280, overrides: Partial<ApiClient> = {}) => open(`/routines/${B}`, width, overrides);

const field = (name: string) => screen.getByRole('textbox', { name });
const sets = (name: string) => field(words.setsLabel(name));
const rest = (name: string) => field(words.restLabel(name));
const save = () => screen.getByRole('button', { name: /^Save / });
const handle = (name: string) => screen.getByRole('button', { name: words.moveLabel(name) });
const backLink = () => within(screen.getByRole('main')).getByRole('link', { name: words.title });
const written = (api: ApiClient) => vi.mocked(api.writeRecords).mock.calls.map(([writes]) => writes);
/** The exercises' names in the order the table shows them. */
const names = () =>
  within(screen.getByRole('list', { name: words.inOrder }))
    .getAllByRole('button', { name: /^Remove / })
    .map((button) => button.getAttribute('aria-label')!.slice('Remove '.length));
const variantNames = () =>
  within(screen.getByRole('list', { name: /^Variant [A-Z0-9]+$/ }))
    .getAllByRole('button', { name: /^Remove / })
    .map((button) => button.getAttribute('aria-label')!.slice('Remove '.length));
const tab = (name: string) => screen.getByRole('radio', { name });
const data = (writes: WebWrite[], id: string) => writes.find((w) => w.id === id)!.data;
const itemIds = (writes: WebWrite[]) =>
  (data(writes, B).items as { exercise_id?: string }[]).map((i) => i.exercise_id ?? 'block');

const SESSION_B1 = [
  'Deadlifts',
  'Shoulder press',
  'Skull crushers',
  'Biceps curls',
  'Russian twists',
  'Dumbbell reverse raises',
  'Standing calf raises',
];

test('shows the routine in session order, the variant at its place', async () => {
  await openB();
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
  expect(field(words.name)).toHaveValue('Routine B');
  expect(field(words.short)).toHaveValue('B');
  expect(tab('Full body')).toBeChecked();
  expect(names()).toEqual(SESSION_B1);
  expect(sets('Deadlifts')).toHaveValue('3');
  expect(field(words.repsLabel('Deadlifts'))).toHaveValue('8');
  expect(rest('Deadlifts')).toHaveValue('90');
  expect(save()).toBeDisabled();
  // The title's icon comes first and names everything this session trains.
  expect(screen.getAllByRole('img', { name: /^Trains / })[0]).toHaveAccessibleName(/^Trains Back, Shoulders, /);
});

test('changing sets marks the page unsaved and SAVE writes it', async () => {
  const { user, api, replica } = await openB();
  const before = replica.snapshot().routines.find((r) => r.id === B)!;
  await user.clear(sets('Deadlifts'));
  await user.type(sets('Deadlifts'), '4');
  await user.tab();
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(save());
  expect(written(api)).toEqual([
    [expect.objectContaining({ id: B, kind: 'routine', hidden: false, base_change_no: before.changeNo })],
  ]);
  expect((data(written(api)[0]!, B).items as object[])[0]).toEqual(expect.objectContaining({ sets: 4 }));
  expect(screen.getByRole('status')).toBeEmptyDOMElement();
  expect(save()).toBeDisabled();
});

test('SAVE takes a number still being typed, and Enter commits one', async () => {
  const { user, api } = await openB();
  await user.clear(sets('Deadlifts'));
  await user.type(sets('Deadlifts'), '5');
  await user.click(save());
  expect((data(written(api)[0]!, B).items as object[])[0]).toEqual(expect.objectContaining({ sets: 5 }));
  await user.clear(rest('Deadlifts'));
  await user.type(rest('Deadlifts'), '120{Enter}');
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
});

test('a typed number clamps; text restores', async () => {
  const { user } = await openB();
  await user.clear(rest('Deadlifts'));
  await user.type(rest('Deadlifts'), '607{Enter}');
  expect(rest('Deadlifts')).toHaveValue('600');
  await user.clear(sets('Deadlifts'));
  await user.type(sets('Deadlifts'), 'x');
  await user.tab();
  expect(sets('Deadlifts')).toHaveValue('3');
});

test('adding an exercise through the picker', async () => {
  const { user, api } = await openB();
  await user.click(screen.getByRole('button', { name: words.addExercise }));
  const dialog = screen.getByRole('dialog', { name: words.pickExercise });
  await user.click(within(dialog).getByRole('button', { name: /^Bench press/ }));
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(names()).toEqual([...SESSION_B1, 'Bench press']);
  await user.click(save());
  expect(itemIds(written(api)[0]!).at(-1)).toBe(exercise('Bench press'));
});

test('variant tabs switch the variant rows', async () => {
  const { user } = await openB();
  expect(screen.getByRole('radiogroup', { name: words.variantsOf('Routine B') })).toBeInTheDocument();
  expect(variantNames()).toEqual(['Skull crushers', 'Biceps curls', 'Russian twists']);
  await user.click(tab('B2'));
  expect(variantNames()).toEqual(['Decline press', 'Bent-over rows', 'Sit-ups']);
});

test('ADD EXERCISE TO the shown variant, and ADD VARIANT', async () => {
  const { user, api } = await openB();
  await user.click(tab('B2'));
  await user.click(screen.getByRole('button', { name: words.addTo('B2') }));
  const dialog = screen.getByRole('dialog', { name: words.pickExerciseFor('B2') });
  await user.click(within(dialog).getByRole('button', { name: /^Bench press/ }));
  expect(variantNames().at(-1)).toBe('Bench press');
  await user.click(screen.getByRole('button', { name: words.addVariantNamed('B3') }));
  expect(tab('B3')).toBeChecked();
  expect(screen.getByRole('button', { name: words.addTo('B3') })).toBeInTheDocument();
  await user.click(save());
  // The empty variant is not stored (W23).
  expect(data(written(api)[0]!, B).variants).toHaveLength(2);
});

test('a routine without variants gets them with ADD VARIANT', async () => {
  const { user } = await open('/routines/new');
  expect(screen.queryByRole('radiogroup', { name: /^Variants of/ })).toBeNull();
  await user.click(screen.getByRole('button', { name: words.addVariant }));
  expect(screen.getByRole('radiogroup', { name: /^Variants of/ })).toBeInTheDocument();
});

test('the handle moves an exercise with the arrow keys and keeps the focus', async () => {
  const { user, api } = await openB();
  act(() => handle('Deadlifts').focus());
  await user.keyboard('{ArrowDown}');
  expect(names().slice(0, 2)).toEqual(['Shoulder press', 'Deadlifts']);
  expect(handle('Deadlifts')).toHaveFocus();
  // Past the variant block, which is one entry of the list.
  await user.keyboard('{ArrowDown}');
  expect(names()).toEqual(['Shoulder press', ...SESSION_B1.slice(2, 5), 'Deadlifts', ...SESSION_B1.slice(5)]);
  expect(handle('Deadlifts')).toHaveFocus();
  await user.keyboard('{ArrowUp}');
  act(() => screen.getByRole('button', { name: words.moveBlock }).focus());
  await user.keyboard('{ArrowUp}{ArrowUp}');
  expect(names().slice(0, 3)).toEqual(SESSION_B1.slice(2, 5));
  await user.click(save());
  expect(itemIds(written(api)[0]!).slice(0, 3)).toEqual(['block', exercise('Shoulder press'), exercise('Deadlifts')]);
});

test('the handle moves a variant’s exercise within its variant', async () => {
  const { user } = await openB();
  act(() => handle('Russian twists').focus());
  await user.keyboard('{ArrowDown}{ArrowUp}');
  expect(variantNames()).toEqual(['Skull crushers', 'Russian twists', 'Biceps curls']);
});

test('dragging a row drops it at another of the same list', async () => {
  await openB();
  const row = (name: string) => handle(name).closest('li')!;
  fireEvent.dragStart(handle('Standing calf raises'));
  fireEvent.dragOver(row('Deadlifts'));
  fireEvent.drop(row('Deadlifts'));
  expect(names()[0]).toBe('Standing calf raises');
  // A variant's exercise stays in its variant.
  const before = names();
  fireEvent.dragStart(handle('Skull crushers'));
  fireEvent.drop(row('Deadlifts'));
  expect(names()).toEqual(before);
  fireEvent.drop(row('Russian twists'));
  expect(variantNames()).toEqual(['Biceps curls', 'Russian twists', 'Skull crushers']);
});

test('removing an exercise', async () => {
  const { user, api } = await openB();
  await user.click(screen.getByRole('button', { name: words.removeLabel('Shoulder press') }));
  expect(names()).not.toContain('Shoulder press');
  await user.click(save());
  expect(itemIds(written(api)[0]!)).not.toContain(exercise('Shoulder press'));
});

test('the selected exercise is edited for every routine, saved with the routine', async () => {
  const { user, api } = await openB();
  const panel = () => screen.getByRole('region', { name: words.selected });
  expect(panel()).toHaveTextContent('Deadlifts');
  await user.click(screen.getByRole('button', { name: /^Shoulder press/ }));
  expect(panel()).toHaveTextContent('Shoulder press');
  expect(panel()).toHaveTextContent(words.appliesEverywhere);
  const equipment = within(panel()).getByRole('combobox', { name: copy.exercises.equipment });
  expect(within(equipment).getAllByRole('option').map((o) => o.textContent)).toEqual([
    'Dumbbell, default handle',
    'Barbell',
    'Bodyweight',
    'Machine',
  ]);
  await user.selectOptions(equipment, 'Barbell');
  await user.click(within(panel()).getByRole('button', { name: 'Chest' }));
  await user.type(within(panel()).getByRole('textbox', { name: copy.exercises.note }), ' Slow.');
  await user.click(save());
  const writes = written(api)[0]!;
  expect(writes.map((w) => w.id)).toEqual([B, exercise('Shoulder press')]);
  expect(data(writes, exercise('Shoulder press'))).toEqual(
    expect.objectContaining({ equipment: 'barbell', dumbbells: 1, secondary: expect.arrayContaining(['chest']) }),
  );
});

test('a note too long shows under its field, and nothing is written', async () => {
  const { user, api } = await openB();
  const note = () => screen.getByRole('textbox', { name: copy.exercises.note });
  await user.click(note());
  await user.paste('x'.repeat(20_000));
  // Another exercise selected: SAVE goes back to the one that is wrong.
  await user.click(screen.getByRole('button', { name: /^Shoulder press/ }));
  await user.click(save());
  expect(note()).toHaveAccessibleDescription(copy.exercises.noteError);
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('the name and the short name show their errors', async () => {
  const { user, api } = await openB();
  await user.clear(field(words.name));
  await user.clear(field(words.short));
  await user.type(field(words.short), 'ABCDEF');
  await user.click(save());
  expect(field(words.name)).toHaveAccessibleDescription(words.nameError);
  expect(field(words.short)).toHaveAccessibleDescription(words.shortError);
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('a blank short name is saved as the first letter', async () => {
  const { user, api } = await openB();
  await user.clear(field(words.short));
  await user.type(field(words.short), '  ');
  await user.click(save());
  expect(data(written(api)[0]!, B).short).toBe('R');
  expect(field(words.short)).toHaveValue('R');
});

test('a space typed at the end of the name stays', async () => {
  const { user } = await openB();
  await user.type(field(words.name), ' 2');
  expect(field(words.name)).toHaveValue('Routine B 2');
});

test('a new routine is saved and takes its own address', async () => {
  const { user, api } = await open('/routines/new');
  expect(screen.getByRole('status')).toHaveTextContent(words.newStatus);
  expect(screen.queryByRole('button', { name: words.deleteRoutine })).toBeNull();
  await user.type(field(words.name), 'legs');
  await user.click(tab('Legs'));
  await user.click(save());
  const [write] = written(api)[0]!;
  expect(write).toEqual(
    expect.objectContaining({
      base_change_no: 0,
      data: expect.objectContaining({ name: 'legs', short: 'L', type: 'legs' }),
    }),
  );
  expect(location.pathname).toBe(`/routines/${write!.id}`);
  expect(screen.getByRole('status')).toBeEmptyDOMElement();
});

test('a stale SAVE keeps the draft, and the second one replaces the other change', async () => {
  let stale = true;
  const { user, api, backend, replica } = await openB(1280, {
    writeRecords: (writes) => {
      if (!stale) return backend.writeRecords(writes);
      stale = false;
      const items = (backend.held.get(B)!.data.items as object[]).map((item) => ({ ...item, tempo: '3-1-1' }));
      backend.change(B, { name: 'From the device', colour: 'red', items });
      return Promise.reject(new ApiError(409, 'stale', '', 0));
    },
  });
  await user.type(field(words.name), '!');
  await user.click(save());
  expect(screen.getByText(copy.stale)).toBeInTheDocument();
  expect(field(words.name)).toHaveValue('Routine B!');
  await user.click(save());
  const second = data(written(api)[1]!, B);
  expect(written(api)[1]![0]!.base_change_no).toBe(replica.snapshot().routines.find((r) => r.id === B)!.changeNo - 1);
  expect(second).toEqual(expect.objectContaining({ name: 'Routine B!', colour: 'red' }));
  expect((second.items as object[])[0]).toEqual(expect.objectContaining({ tempo: '3-1-1' }));
});

test('a failed save says so', async () => {
  const { user } = await openB(1280, { writeRecords: () => Promise.reject(new ApiError(422, 'invalid_record', '')) });
  await user.type(field(words.name), '!');
  await user.click(save());
  expect(screen.getByText(words.saveFailed)).toBeInTheDocument();
  expect(field(words.name)).toHaveValue('Routine B!');
});

test('leaving with unsaved changes asks first', async () => {
  const { user } = await openB();
  await user.clear(sets('Deadlifts'));
  await user.type(sets('Deadlifts'), '4');
  // Still being typed: it counts already.
  await user.click(backLink());
  expect(screen.getByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
  await user.click(screen.getByRole('button', { name: 'LEAVE' }));
  expect(location.pathname).toBe('/routines');
});

test('delete asks first and hides the routine', async () => {
  const { user, api } = await openB();
  await user.click(screen.getByRole('button', { name: words.deleteRoutine }));
  const dialog = screen.getByRole('alertdialog', { name: words.deleteTitle('Routine B') });
  expect(dialog).toHaveAccessibleDescription(words.deleteBody);
  expect(api.writeRecords).not.toHaveBeenCalled();
  await user.click(within(dialog).getByRole('button', { name: words.deleteRoutine }));
  const [writes] = written(api);
  expect(writes![0]).toEqual(expect.objectContaining({ id: B, hidden: true }));
  expect(writes![1]).toEqual(expect.objectContaining({ kind: 'rotation', data: { routine_ids: [A] } }));
  expect(location.pathname).toBe('/routines');
  expect(screen.queryByText('Routine B')).toBeNull();
});

const rotation = () => within(screen.getByRole('list', { name: words.rotationOrder })).getAllByRole('listitem');

test('the rotation shows each session in turn, NEXT on the suggested one', async () => {
  await openB();
  expect(rotation().map((item) => item.textContent)).toEqual([
    `A1${words.nextTag}→`,
    'B1→',
    'A2→',
    'B2↺',
  ]);
});

test('rotation layer saves the new order at once', async () => {
  const { user, api } = await openB();
  await user.click(screen.getByRole('button', { name: words.editRotation }));
  const dialog = () => screen.getByRole('dialog', { name: words.editRotation });
  await user.click(within(dialog()).getByRole('button', { name: words.moveUpLabel('Routine B') }));
  await user.click(within(dialog()).getByRole('button', { name: words.rotationSave }));
  expect(written(api)).toEqual([
    [expect.objectContaining({ kind: 'rotation', data: { routine_ids: [B, A] } })],
  ]);
  expect(vi.mocked(api.writeRecords).mock.calls[0]![0][0]!.base_change_no).toBeGreaterThan(0);
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(rotation()[0]).toHaveTextContent('B1');
  // The routine itself has no change to save.
  expect(save()).toBeDisabled();
});

test('the rotation layer removes and adds routines', async () => {
  const { user, api } = await openB();
  await user.click(screen.getByRole('button', { name: words.editRotation }));
  const dialog = within(screen.getByRole('dialog'));
  await user.click(dialog.getByRole('button', { name: words.removeLabel('Routine A') }));
  await user.selectOptions(dialog.getByRole('combobox', { name: words.addToRotation }), 'Routine A');
  await user.click(dialog.getByRole('button', { name: words.removeLabel('Routine B') }));
  await user.click(dialog.getByRole('button', { name: words.rotationSave }));
  expect(written(api)[0]![0]!.data).toEqual({ routine_ids: [A] });
});

test('below 900 px the same form shows in one column', async () => {
  await openB(390);
  expect(field(words.name)).toHaveValue('Routine B');
  expect(backLink()).toBeInTheDocument();
  expect(names()).toEqual(SESSION_B1);
});

test('an unknown address goes to the list', async () => {
  await open('/routines/nope');
  await act(async () => {});
  expect(location.pathname).toBe('/routines');
});
