import { act, screen, within } from '@testing-library/react';

import { ApiError, type ApiClient } from '../../../api/client';
import type { WebWrite } from '../../../api/types';
import { copy } from '../../copy';
import { idOf, open } from './pageTest';

const words = copy.routines;
const B = idOf('routine', 'Routine B');
const exercise = (name: string) => idOf('exercise', name);

const openB = (overrides: Partial<ApiClient> = {}) => open(`/routines/${B}`, 390, overrides);

const save = () => screen.getByRole('button', { name: /^Save / });
const written = (api: ApiClient) => vi.mocked(api.writeRecords).mock.calls.map(([writes]) => writes);
const data = (writes: WebWrite[], id: string) => writes.find((w) => w.id === id)!.data;
const items = (writes: WebWrite[]) =>
  data(writes, B).items as { exercise_id?: string; sets?: number; reps?: number; rest_s?: number }[];
const main = () => screen.getByRole('list', { name: words.exercisesHeading });
const variantGroup = (name: string) => screen.getByRole('group', { name: words.variantList(name) });
/** The rows of a list, top down: the exercise's name, or `Variant`. */
const order = (list: HTMLElement) =>
  within(list)
    .getAllByRole('listitem')
    .map((li) => [...ALL, words.variant].find((name) => li.textContent!.startsWith(name)));
/** An exercise's row, which opens it. */
const row = (name: string) => screen.getByRole('button', { name: new RegExp(`^${name}, .* Edit$`) });
const backTo = (label: string) => within(screen.getByRole('main')).getByRole('link', { name: label });
const press = (name: string) => screen.getByRole('button', { name });

const ALL = [
  'Deadlifts',
  'Shoulder press',
  'Skull crushers',
  'Biceps curls',
  'Russian twists',
  'Decline press',
  'Bent-over rows',
  'Sit-ups',
  'Dumbbell reverse raises',
  'Standing calf raises',
  'Bench press',
];
const MAIN = ['Deadlifts', 'Shoulder press', words.variant, 'Dumbbell reverse raises', 'Standing calf raises'];

test('shows the routine, its exercises and both variants as rows', async () => {
  await openB();
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
  expect(backTo(words.title)).toHaveAttribute('href', '/routines');
  expect(press(words.changeName('Routine B'))).toBeInTheDocument();
  expect(press(words.changeShort('B'))).toBeInTheDocument();
  expect(press(words.changeType('Full body'))).toBeInTheDocument();
  expect(order(main())).toEqual(MAIN);
  expect(row('Deadlifts')).toHaveAccessibleName(words.planLabel('Deadlifts', 3, 8, 90));
  expect(row('Deadlifts')).toHaveTextContent('3 × 8 · rest 90 s');
  expect(main()).toHaveTextContent('B1 or B2, one per session');
  expect(order(variantGroup('B1'))).toEqual(['Skull crushers', 'Biceps curls', 'Russian twists']);
  expect(order(variantGroup('B2'))).toEqual(['Decline press', 'Bent-over rows', 'Sit-ups']);
  expect(screen.queryByRole('textbox')).toBeNull();
  expect(save()).toBeDisabled();
});

test('NEXT marks the suggested variant', async () => {
  await openB();
  expect(variantGroup('B1')).toHaveTextContent(words.nextTag);
  expect(variantGroup('B2')).not.toHaveTextContent(words.nextTag);
});

test('a row turns into its input in place, and back', async () => {
  const { user, api } = await openB();
  await user.click(press(words.changeName('Routine B')));
  const name = screen.getByRole('textbox', { name: words.rowName });
  expect(name).toHaveFocus();
  await user.type(name, ' 2{Enter}');
  expect(screen.queryByRole('textbox')).toBeNull();
  expect(press(words.changeName('Routine B 2'))).toHaveFocus();
  await user.click(press(words.changeShort('B')));
  await user.clear(screen.getByRole('textbox', { name: words.rowShort }));
  await user.tab();
  await user.click(press(words.changeType('Full body')));
  await user.selectOptions(screen.getByRole('combobox', { name: words.rowType }), 'Legs');
  await user.tab();
  expect(press(words.changeType('Legs'))).toBeInTheDocument();
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(save());
  // A blank short name is the first letter.
  expect(data(written(api)[0]!, B)).toEqual(expect.objectContaining({ name: 'Routine B 2', short: 'R', type: 'legs' }));
});

test('phone reorder moves a row', async () => {
  const { user, api } = await openB();
  expect(screen.queryByRole('button', { name: words.moveDownLabel('Deadlifts') })).toBeNull();
  await user.click(press(words.reorder));
  expect(screen.queryByRole('button', { name: / Edit$/ })).toBeNull();
  expect(press(words.moveUpLabel('Deadlifts'))).toHaveAttribute('aria-disabled', 'true');
  await user.click(press(words.moveDownLabel('Deadlifts')));
  expect(order(main()).slice(0, 2)).toEqual(['Shoulder press', 'Deadlifts']);
  expect(press(words.moveDownLabel('Deadlifts'))).toHaveFocus();
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  // Past the variant block, one entry of the list; then by keyboard.
  await user.keyboard('{Enter}');
  expect(order(main()).slice(1, 3)).toEqual([words.variant, 'Deadlifts']);
  await user.click(press(words.moveBlockUp));
  expect(order(main()).slice(0, 2)).toEqual([words.variant, 'Shoulder press']);
  await user.click(press(words.moveUpLabel('Russian twists')));
  expect(order(variantGroup('B1'))).toEqual(['Skull crushers', 'Russian twists', 'Biceps curls']);
  await user.click(press(words.done));
  expect(row('Deadlifts')).toBeInTheDocument();
  await user.click(save());
  expect(items(written(api)[0]!)[1]!.exercise_id).toBe(exercise('Shoulder press'));
});

test('the sub-view edits the item in the same draft', async () => {
  const { user, api } = await openB();
  await user.click(row('Deadlifts'));
  expect(screen.getByRole('heading', { level: 1, name: 'Deadlifts' })).toBeInTheDocument();
  await user.click(press(words.setsMore));
  expect(screen.getByRole('spinbutton', { name: words.sets })).toHaveAttribute('aria-valuenow', '4');
  await user.click(press(words.repsLess));
  await user.click(press(copy.exercises.restLonger));
  expect(screen.getByRole('spinbutton', { name: words.rest })).toHaveAttribute('aria-valuetext', '1:45');
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);

  await user.click(backTo('Routine B'));
  expect(screen.queryByRole('alertdialog')).toBeNull();
  expect(location.pathname).toBe(`/routines/${B}`);
  expect(row('Deadlifts')).toHaveTextContent('4 × 7 · rest 105 s');
  expect(row('Deadlifts')).toHaveFocus();
  await user.click(save());
  expect(items(written(api)[0]!)[0]).toEqual(expect.objectContaining({ sets: 4, reps: 7, rest_s: 105 }));
});

test('the sub-view edits the exercise itself too, and SAVE there writes both', async () => {
  const { user, api } = await openB();
  await user.click(row('Skull crushers'));
  expect(screen.getByText(words.appliesEverywhere)).toBeInTheDocument();
  await user.click(press(words.setsMore));
  await user.type(screen.getByRole('textbox', { name: copy.exercises.note }), 'Slow.');
  await user.click(save());
  const writes = written(api)[0]!;
  expect(writes.map((w) => w.id)).toEqual([B, exercise('Skull crushers')]);
  expect((data(writes, B).variants as { sets: number }[][])[0]![0]!.sets).toBe(4);
  // The sub-view stays open.
  expect(screen.getByRole('heading', { level: 1, name: 'Skull crushers' })).toBeInTheDocument();
});

test('the sub-view removes the exercise from the routine', async () => {
  const { user } = await openB();
  await user.click(row('Shoulder press'));
  await user.click(press(words.removeFromRoutine));
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
  expect(order(main())).not.toContain('Shoulder press');
});

test('SAVE goes to the exercise or the field that is wrong', async () => {
  const { user, api } = await openB();
  await user.click(row('Deadlifts'));
  await user.click(screen.getByRole('textbox', { name: copy.exercises.note }));
  await user.paste('x'.repeat(161));
  await user.click(backTo('Routine B'));
  await user.click(save());
  expect(screen.getByRole('textbox', { name: copy.exercises.note })).toHaveAccessibleDescription(
    copy.exercises.noteError,
  );
  await user.clear(screen.getByRole('textbox', { name: copy.exercises.note }));
  await user.click(backTo('Routine B'));
  await user.click(press(words.changeName('Routine B')));
  await user.clear(screen.getByRole('textbox', { name: words.rowName }));
  await user.tab();
  await user.click(row('Deadlifts'));
  await user.click(save());
  expect(screen.getByRole('textbox', { name: words.rowName })).toHaveAccessibleDescription(words.nameError);
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('a failed save says so in the sub-view', async () => {
  const { user } = await openB({ writeRecords: () => Promise.reject(new ApiError(422, 'invalid_record', '')) });
  await user.click(row('Deadlifts'));
  await user.click(press(words.setsMore));
  await user.click(save());
  expect(screen.getByText(words.saveFailed)).toBeInTheDocument();
});

test('ADD EXERCISE, ADD TO a variant and ADD VARIANT', async () => {
  const { user, api } = await openB();
  const pick = async (dialog: string) =>
    user.click(
      within(screen.getByRole('dialog', { name: dialog })).getByRole('button', { name: /^Bench press/ }),
    );
  await user.click(press(words.addExerciseTo('Routine B')));
  await pick(words.pickExercise);
  expect(order(main()).at(-1)).toBe('Bench press');
  await user.click(press(words.addToVariantLabel('B2')));
  await pick(words.pickExerciseFor('B2'));
  expect(order(variantGroup('B2')).at(-1)).toBe('Bench press');
  await user.click(press(words.addVariantNamed('B3')));
  expect(variantGroup('B3')).toBeInTheDocument();
  await user.click(save());
  expect(items(written(api)[0]!).at(-1)!.exercise_id).toBe(exercise('Bench press'));
});

test('the rotation and delete are there', async () => {
  const { user } = await openB();
  expect(within(screen.getByRole('list', { name: words.rotationOrder })).getAllByRole('listitem')).toHaveLength(4);
  await user.click(press(words.editRotation));
  await user.click(within(screen.getByRole('dialog')).getByRole('button', { name: 'Close' }));
  await user.click(press(words.deleteLabel('Routine B')));
  expect(screen.getByRole('alertdialog', { name: words.deleteTitle('Routine B') })).toBeInTheDocument();
});

test('a new routine starts with empty rows', async () => {
  const { user, api } = await open('/routines/new', 390);
  await user.click(press(words.changeName('')));
  await user.type(screen.getByRole('textbox', { name: words.rowName }), 'legs');
  await user.click(press(words.addVariantNamed('L1')));
  await user.click(save());
  expect(data(written(api)[0]!, written(api)[0]![0]!.id)).toEqual(expect.objectContaining({ name: 'legs', short: 'L' }));
});

test('leaving with unsaved changes asks first', async () => {
  const { user } = await openB();
  await user.click(row('Deadlifts'));
  await user.click(press(words.setsMore));
  await user.click(backTo('Routine B'));
  await user.click(backTo(words.title));
  expect(screen.getByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
  await act(async () => {});
});
