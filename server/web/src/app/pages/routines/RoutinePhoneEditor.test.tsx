import { act, fireEvent, screen, waitFor, within } from '@testing-library/react';

import { ApiError, type ApiClient } from '../../../api/client';
import type { WebWrite } from '../../../api/types';
import { copy } from '../../copy';
import { dragBy, idOf, open } from './pageTest';
import { pick } from '../../../../test/select';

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
const heading = (name: string) => screen.findByRole('heading', { level: 1, name });
/** The browser's or the phone's own back. */
const back = () => act(() => history.back());
const marked = () => (history.state as { mark?: string } | null)?.mark;
/** Routine B reached from the list, so there is a page to go back to. */
async function fromList() {
  const opened = await open('/routines', 390);
  await opened.user.click(screen.getByRole('link', { name: /^Routine B/ }));
  return opened;
}
/** Closes the sub-view by its own link, and waits for history. */
async function close(user: Awaited<ReturnType<typeof openB>>['user']) {
  await user.click(backTo('Routine B'));
  await heading('Routine B');
}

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
  await pick(user, screen.getByRole('combobox', { name: words.rowType }), 'Legs');
  await user.tab();
  expect(press(words.changeType('Legs'))).toBeInTheDocument();
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(save());
  // A blank short name is the first letter.
  expect(data(written(api)[0]!, B)).toEqual(expect.objectContaining({ name: 'Routine B 2', short: 'R', type: 'legs' }));
});

test('phone REORDER shows a drag handle on each row, which the arrow keys move', async () => {
  const { user, api } = await openB();
  expect(screen.queryByRole('button', { name: words.moveLabel('Deadlifts') })).toBeNull();
  await user.click(press(words.reorder));
  expect(screen.queryByRole('button', { name: / Edit$/ })).toBeNull();
  expect(press(words.moveLabel('Deadlifts'))).toHaveAccessibleDescription(words.moveHint);
  act(() => press(words.moveLabel('Deadlifts')).focus());
  await user.keyboard('{ArrowUp}');
  expect(order(main())).toEqual(MAIN);
  await user.keyboard('{ArrowDown}');
  expect(order(main()).slice(0, 2)).toEqual(['Shoulder press', 'Deadlifts']);
  expect(press(words.moveLabel('Deadlifts'))).toHaveFocus();
  expect(document.querySelector('[aria-live="polite"]')).toHaveTextContent(words.movedTo('Deadlifts', 2, 5));
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  // Past the variant block, one entry of the list.
  await user.keyboard('{ArrowDown}');
  expect(order(main()).slice(1, 3)).toEqual([words.variant, 'Deadlifts']);
  act(() => press(words.moveBlock).focus());
  await user.keyboard('{ArrowUp}');
  expect(order(main()).slice(0, 2)).toEqual([words.variant, 'Shoulder press']);
  act(() => press(words.moveLabel('Russian twists')).focus());
  await user.keyboard('{ArrowUp}');
  expect(order(variantGroup('B1'))).toEqual(['Skull crushers', 'Russian twists', 'Biceps curls']);
  expect(document.querySelector('[aria-live="polite"]')).toHaveTextContent(words.movedTo('Russian twists', 2, 3));
  await user.click(press(words.done));
  expect(row('Deadlifts')).toBeInTheDocument();
  await user.click(save());
  expect(items(written(api)[0]!)[1]!.exercise_id).toBe(exercise('Shoulder press'));
  await user.click(row('Deadlifts'));
  expect(screen.getByRole('group', { name: 'Deadlifts' })).toHaveFocus();
});

test('DONE is a plain button and SAVE the only filled one', async () => {
  const { user } = await openB();
  await user.click(press(words.reorder));
  expect(press(words.done)).toHaveAttribute('data-variant', 'secondary');
  const filled = [...document.querySelectorAll('[data-variant="primary"]')];
  expect(filled).toEqual([save()]);
});

test('phone REORDER has Move up and Move down for a screen reader, hidden from sight', async () => {
  const { user, api } = await openB();
  expect(screen.queryByRole('button', { name: words.moveDownLabel('Deadlifts') })).toBeNull();
  await user.click(press(words.reorder));
  const down = press(words.moveDownLabel('Deadlifts'));
  expect(down).toHaveClass('sr-only');
  expect(press(words.moveUpLabel('Deadlifts'))).toHaveAttribute('aria-disabled', 'true');
  // A screen reader's swipe reaches them; Tab does not, so a sighted keyboard never lands on a hidden button. It has
  // the arrow keys on the drag handle.
  expect(down).toHaveAttribute('tabindex', '-1');
  const handles = screen.getAllByRole('button', { name: /^Move / }).filter((each) => !each.classList.contains('sr-only'));
  act(() => handles[0]!.focus());
  await user.tab();
  expect(handles[1]).toHaveFocus();
  await user.click(down);
  expect(order(main()).slice(0, 2)).toEqual(['Shoulder press', 'Deadlifts']);
  expect(press(words.moveDownLabel('Deadlifts'))).toHaveFocus();
  expect(document.querySelector('[aria-live="polite"]')).toHaveTextContent(words.movedTo('Deadlifts', 2, 5));
  await user.click(press(words.moveBlockUp));
  expect(order(main()).slice(0, 3)).toEqual(['Shoulder press', words.variant, 'Deadlifts']);
  expect(press(words.moveBlockUp)).toHaveFocus();
  await user.click(press(words.moveUpLabel('Russian twists')));
  expect(order(variantGroup('B1'))).toEqual(['Skull crushers', 'Russian twists', 'Biceps curls']);
  expect(press(words.moveDownLabel('Standing calf raises'))).toHaveAttribute('aria-disabled', 'true');
  await user.click(press(words.done));
  expect(screen.queryByRole('button', { name: words.moveUpLabel('Deadlifts') })).toBeNull();
  await user.click(save());
  expect(items(written(api)[0]!)[1]!.exercise_id).toBeUndefined();
});

test('phone REORDER moves a row dragged by its handle, within its own list', async () => {
  const { user, api } = await openB();
  await user.click(press(words.reorder));
  // The main list: Deadlifts, Shoulder press, Variant, Dumbbell reverse raises, Standing calf raises.
  expect(dragBy(press(words.moveLabel('Standing calf raises')), -4 * 64).lifted).toBe('lifted');
  expect(order(main())).toEqual(['Standing calf raises', ...MAIN.slice(0, 4)]);
  expect(press(words.moveLabel('Standing calf raises'))).toHaveFocus();
  dragBy(press(words.moveLabel('Sit-ups')), -500);
  expect(order(variantGroup('B2'))).toEqual(['Sit-ups', 'Decline press', 'Bent-over rows']);
  dragBy(press(words.moveLabel('Decline press')), 64, { escape: true });
  expect(order(variantGroup('B2'))).toEqual(['Sit-ups', 'Decline press', 'Bent-over rows']);
  await user.click(press(words.done));
  await user.click(save());
  expect(items(written(api)[0]!)[0]!.exercise_id).toBe(exercise('Standing calf raises'));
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

  await close(user);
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

test("the sub-view edits the exercise's steps, after its note", async () => {
  const { user, api } = await openB();
  await user.click(row('Skull crushers'));
  const note = screen.getByRole('textbox', { name: copy.exercises.note });
  const steps = screen.getByRole('textbox', { name: copy.exercises.steps });
  expect(note.compareDocumentPosition(steps) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  await user.clear(steps);
  await user.type(steps, '1. Lower to the forehead.');
  await user.click(save());
  expect(data(written(api)[0]!, exercise('Skull crushers')).how).toBe('1. Lower to the forehead.');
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
  await close(user);
  await user.click(save());
  expect(screen.getByRole('textbox', { name: copy.exercises.note })).toHaveAccessibleDescription(
    copy.exercises.noteError,
  );
  await user.clear(screen.getByRole('textbox', { name: copy.exercises.note }));
  await close(user);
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
  expect(screen.getByText(copy.saveFailed)).toBeInTheDocument();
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
  await close(user);
  await user.click(backTo(words.title));
  expect(screen.getByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
  await act(async () => {});
});

test('back closes the sub-view and keeps the draft; back again leaves the editor, asking', async () => {
  const { user } = await fromList();
  await user.click(row('Deadlifts'));
  await user.click(press(words.setsMore));
  back();
  await heading('Routine B');
  expect(screen.queryByRole('alertdialog')).toBeNull();
  expect(location.pathname).toBe(`/routines/${B}`);
  expect(row('Deadlifts')).toHaveTextContent('4 × 8');
  expect(row('Deadlifts')).toHaveFocus();
  back();
  expect(await screen.findByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
  await waitFor(() => expect(location.pathname).toBe(`/routines/${B}`));
  await user.click(press(copy.leave.leave));
  await waitFor(() => expect(location.pathname).toBe('/routines'));
});

test('a clean sub-view: back closes it, forward opens it, two backs leave', async () => {
  const { user } = await fromList();
  await user.click(row('Deadlifts'));
  back();
  await heading('Routine B');
  act(() => history.forward());
  await heading('Deadlifts');
  back();
  await heading('Routine B');
  back();
  await heading(words.title);
});

test('the sub-view’s own link goes back one entry, stacking none', async () => {
  const { user } = await fromList();
  const entries = history.length;
  await user.click(row('Deadlifts'));
  await close(user);
  await user.click(row('Shoulder press'));
  // A second tap before history has answered goes no further.
  const link = backTo('Routine B');
  fireEvent.click(link);
  fireEvent.click(link);
  await heading('Routine B');
  await act(() => new Promise((done) => setTimeout(done, 20)));
  expect(location.pathname).toBe(`/routines/${B}`);
  expect(history.length).toBe(entries + 1);
  back();
  await heading(words.title);
});

test('REMOVE FROM ROUTINE consumes the entry and gives the next row the focus', async () => {
  const { user } = await fromList();
  await user.click(row('Deadlifts'));
  await user.click(press(words.removeFromRoutine));
  await waitFor(() => expect(marked()).toBeUndefined());
  expect(row('Shoulder press')).toHaveFocus();
  // The last of its list: the one before.
  await user.click(row('Russian twists'));
  await user.click(press(words.removeFromRoutine));
  await waitFor(() => expect(marked()).toBeUndefined());
  expect(row('Biceps curls')).toHaveFocus();
  back();
  expect(await screen.findByRole('alertdialog')).toBeInTheDocument();
  // The blocked back is being undone: not left to the next test.
  await waitFor(() => expect(location.pathname).toBe(`/routines/${B}`));
});

test('SAVE jumping to a sub-view or out of one keeps history right', async () => {
  const { user } = await fromList();
  await user.click(row('Deadlifts'));
  await user.click(screen.getByRole('textbox', { name: copy.exercises.note }));
  await user.paste('x'.repeat(161));
  await close(user);
  await user.click(save());
  await heading('Deadlifts');
  back();
  await heading('Routine B');
  // A wrong name, said from a sub-view: its input gets the focus.
  await user.click(press(words.changeName('Routine B')));
  await user.clear(screen.getByRole('textbox', { name: words.rowName }));
  await user.tab();
  await user.click(row('Deadlifts'));
  await user.clear(screen.getByRole('textbox', { name: copy.exercises.note }));
  await user.click(save());
  await heading('Routine B');
  await waitFor(() => expect(marked()).toBeUndefined());
  expect(screen.getByRole('textbox', { name: words.rowName })).toHaveFocus();
});

test('a new routine saved from a sub-view shows its rows at its own address', async () => {
  const { user } = await open('/routines', 390);
  await user.click(screen.getByRole('button', { name: words.newRoutine }));
  await user.click(press(words.changeName('')));
  await user.type(screen.getByRole('textbox', { name: words.rowName }), 'Legs');
  await user.click(press(words.addExerciseTo('Legs')));
  await user.click(within(screen.getByRole('dialog')).getByRole('button', { name: /^Bench press/ }));
  await user.click(row('Bench press'));
  await user.click(save());
  await waitFor(() => expect(location.pathname).toMatch(/^\/routines\/[0-9a-f]{32}$/));
  await heading('Legs');
  expect(marked()).toBeUndefined();
  back();
  await heading(words.title);
});

test('the sub-view is a named group with the focus', async () => {
  const { user } = await openB();
  await user.click(row('Deadlifts'));
  expect(screen.getByRole('group', { name: 'Deadlifts' })).toHaveFocus();
});

test('a REORDER row says its name once', async () => {
  const { user } = await openB();
  await user.click(press(words.reorder));
  expect(within(main()).queryAllByRole('img')).toEqual([]);
});
