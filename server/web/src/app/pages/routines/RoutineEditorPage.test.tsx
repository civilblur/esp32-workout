import { act, fireEvent, screen, within } from '@testing-library/react';

import { ApiError, type ApiClient } from '../../../api/client';
import type { WebWrite } from '../../../api/types';
import { copy } from '../../copy';
import { setTestWidth } from '../../../../test/setup';
import { dragBy, grab, idOf, open } from './pageTest';
import { seedRecords } from '../../../../test/snapshot';
import { optionNames, pick } from '../../../../test/select';

const words = copy.routines;
const A = idOf('routine', 'Routine A');
const B = idOf('routine', 'Routine B');
const exercise = (name: string) => idOf('exercise', name);

const openB = (overrides: Partial<ApiClient> = {}) => open(`/routines/${B}`, 1280, overrides);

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
/** What a screen reader is told after a move. */
const announced = () => document.querySelector<HTMLElement>('[aria-live="polite"]')!;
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

test('wide side by side, the routine and its selected exercise are panes; the page holds still', async () => {
  const { user } = await openB();
  expect(document.querySelector('[data-component="SbPage"]')).toHaveAttribute('data-height', 'full');
  const [start, end] = [...document.querySelectorAll<HTMLElement>('[data-pane]')];
  // The rotation and DELETE ROUTINE are the routine's: in its pane, under the rows.
  expect(start).toContainElement(screen.getByRole('region', { name: words.rotation }));
  expect(start).toContainElement(screen.getByRole('button', { name: words.deleteRoutine }));
  expect(end).toContainElement(screen.getByRole('region', { name: words.selected }));
  let top = 300;
  Object.defineProperty(end!, 'scrollTop', { get: () => top, set: (value: number) => (top = value) });
  await user.click(screen.getByRole('button', { name: /^Shoulder press/ }));
  expect(top).toBe(0);
});

test('at 920 px, a panel: no panes, and the rotation still under the rows', async () => {
  await open(`/routines/${B}`, 920);
  expect(document.querySelector('[data-pane]')).toBeNull();
  expect(screen.getByRole('region', { name: words.rotation })).toBeInTheDocument();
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
  expect(announced()).toHaveTextContent(words.movedTo('Deadlifts', 2, 5));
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

test('dragging a row by its handle drops it at another place of the same list', async () => {
  const { user, api } = await openB();
  // Shoulder press chosen: focus in its row selects it.
  act(() => sets('Shoulder press').focus());
  // The main list: Deadlifts, Shoulder press, the variant block, Dumbbell reverse raises, Standing calf raises.
  const shown = dragBy(handle('Standing calf raises'), -4 * 64);
  expect(shown).toEqual({ lifted: 'lifted', shown: 'translateY(-256px)' });
  expect(names()[0]).toBe('Standing calf raises');
  expect(handle('Standing calf raises')).toHaveFocus();
  expect(announced()).toHaveTextContent(words.movedTo('Standing calf raises', 1, 5));
  // Moving a row is not choosing it: the selected exercise stays.
  expect(screen.getByRole('region', { name: words.selected })).toHaveTextContent('Shoulder press');
  expect(handle('Standing calf raises').closest('li')).not.toHaveAttribute('data-drag');
  // A variant's exercise stays in its variant, however far it goes.
  const before = names();
  dragBy(handle('Skull crushers'), -500);
  expect(names()).toEqual(before);
  dragBy(handle('Skull crushers'), 2 * 64);
  expect(variantNames()).toEqual(['Biceps curls', 'Russian twists', 'Skull crushers']);
  await user.click(save());
  expect(itemIds(written(api)[0]!)[0]).toBe(exercise('Standing calf raises'));
});

test('Escape during a drag puts the row back', async () => {
  await openB();
  const { lifted } = dragBy(handle('Deadlifts'), 2 * 64, { escape: true });
  expect(lifted).toBe('lifted');
  expect(names()).toEqual(SESSION_B1);
  expect(handle('Deadlifts').closest('li')!.style.transform).toBe('');
  expect(save()).toBeDisabled();
});

test('a tap on a drag handle, or a press that barely moves, moves nothing', async () => {
  await openB();
  grab(handle('Deadlifts')).up(0);
  const barely = grab(handle('Deadlifts'));
  barely.move(5);
  barely.up(5);
  expect(names()).toEqual(SESSION_B1);
  expect(save()).toBeDisabled();
});

test('the rows between make room while a row is dragged', async () => {
  await openB();
  const drag = grab(handle('Deadlifts'));
  drag.move(40);
  // Deadlifts, Shoulder press, the variant block, Dumbbell reverse raises, Standing calf raises.
  expect(drag.rows.map((row) => row.style.transform)).toEqual(['translateY(40px)', 'translateY(-64px)', '', '', '']);
  expect(drag.rows.map((row) => row.getAttribute('data-drag'))).toEqual(['lifted', 'aside', 'aside', 'aside', 'aside']);
  drag.up(40);
  expect(names().slice(0, 2)).toEqual(['Shoulder press', 'Deadlifts']);
  expect(drag.rows.map((row) => row.style.transform)).toEqual(['', '', '', '', '']);
});

test('a drop takes the point where the row is let go', async () => {
  await openB();
  const drag = grab(handle('Deadlifts'));
  drag.move(10);
  drag.up(140);
  expect(names()).toEqual(['Shoulder press', ...SESSION_B1.slice(2, 5), 'Deadlifts', ...SESSION_B1.slice(5)]);
});

test('a cancelled pointer, another pointer or a layout change puts the row back', async () => {
  await openB();
  const cancelled = grab(handle('Deadlifts'));
  cancelled.move(130);
  cancelled.cancel();
  expect(cancelled.row).not.toHaveAttribute('data-drag');
  expect(cancelled.row.style.transform).toBe('');
  cancelled.up(130);
  expect(names()).toEqual(SESSION_B1);

  // A second finger, on DONE or anything else.
  const second = grab(handle('Deadlifts'));
  second.move(130);
  fireEvent.pointerDown(save(), { pointerId: 2, isPrimary: false, button: 0 });
  expect(second.row).not.toHaveAttribute('data-drag');
  second.up(130);
  expect(names()).toEqual(SESSION_B1);

  // The wide table goes for the phone's rows mid-drag: nothing moves, nothing is left listening.
  const gone = grab(handle('Deadlifts'));
  gone.move(130);
  setTestWidth(390);
  gone.move(200);
  gone.up(200);
  expect(document.querySelector('[data-drag]')).toBeNull();
  expect(save()).toBeDisabled();
});

test('the arrow keys move nothing while a drag runs', async () => {
  await openB();
  const drag = grab(handle('Deadlifts'));
  fireEvent.keyDown(handle('Deadlifts'), { key: 'ArrowDown' });
  expect(names()).toEqual(SESSION_B1);
  drag.up(0);
});

describe('scrolling during a drag', () => {
  let scrollTop = 0;
  /** The animation frames asked for and not yet run: each test runs them itself, so no test waits on a clock. */
  let queued = new Map<number, FrameRequestCallback>();
  let lastFrame = 0;
  // Each restored on its own: `vi.restoreAllMocks` would also restore the setup's console.error guard before the
  // page unmounts.
  let frameSpies: { mockRestore(): void }[] = [];
  beforeEach(() => {
    scrollTop = 0;
    queued = new Map();
    // As in a browser, writing it sends no scroll event at once: that comes with the next frame.
    Object.defineProperty(document.documentElement, 'scrollTop', {
      configurable: true,
      get: () => scrollTop,
      set: (value: number) => {
        scrollTop = Math.max(0, value);
      },
    });
    frameSpies = [
      vi.spyOn(window, 'requestAnimationFrame').mockImplementation((callback) => {
        queued.set(++lastFrame, callback);
        return lastFrame;
      }),
      vi.spyOn(window, 'cancelAnimationFrame').mockImplementation((id) => void queued.delete(id)),
    ];
  });
  afterEach(() => {
    delete (document.documentElement as { scrollTop?: number }).scrollTop;
    for (const spy of frameSpies) spy.mockRestore();
  });
  /** Runs `count` frames: each runs the callbacks asked for before it began. */
  const frames = (count: number) =>
    act(() => {
      for (let i = 0; i < count; ++i) {
        const due = [...queued.values()];
        queued = new Map();
        for (const callback of due) callback(performance.now());
      }
    });

  test('the dragged row stays under the pointer when the page scrolls', async () => {
    await openB();
    const drag = grab(handle('Deadlifts'));
    drag.move(10);
    // A wheel: the page scrolls, and its event comes.
    act(() => {
      document.documentElement.scrollTop = 50;
      window.dispatchEvent(new Event('scroll'));
    });
    expect(drag.row.style.transform).toBe('translateY(60px)');
    fireEvent.keyDown(window, { key: 'Escape' });
  });

  test('near the edge the page scrolls, but only once the press is a drag', async () => {
    await openB();
    // The bottom band of the window (768 px in jsdom).
    const still = grab(handle('Deadlifts'), 760);
    frames(10);
    expect(scrollTop).toBe(0);
    still.up(0);
    expect(names()).toEqual(SESSION_B1);

    const dragged = grab(handle('Deadlifts'), 700);
    dragged.move(60);
    frames(10);
    expect(scrollTop).toBeGreaterThan(0);
    fireEvent.keyDown(window, { key: 'Escape' });
    expect(names()).toEqual(SESSION_B1);
  });

  test('while the page scrolls by itself the lifted row keeps up with the pointer in the same frame', async () => {
    await openB();
    const drag = grab(handle('Deadlifts'), 700);
    drag.move(60);
    frames(1);
    // Scrolled, and no scroll event yet: the row has followed the scroll all the same.
    expect(scrollTop).toBeGreaterThan(0);
    expect(drag.row.style.transform).toBe(`translateY(${60 + scrollTop}px)`);
    fireEvent.keyDown(window, { key: 'Escape' });
  });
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
  expect(await optionNames(user, equipment)).toEqual([
    'Dumbbell, default handle',
    'Barbell',
    'Bodyweight',
    'Machine',
  ]);
  await pick(user, equipment, 'Barbell');
  await user.click(within(panel()).getByRole('button', { name: 'Chest' }));
  await user.type(within(panel()).getByRole('textbox', { name: copy.exercises.note }), ' Slow.');
  await user.click(save());
  const writes = written(api)[0]!;
  // The routine is untouched and not written.
  expect(writes.map((w) => w.id)).toEqual([exercise('Shoulder press')]);
  expect(data(writes, exercise('Shoulder press'))).toEqual(
    expect.objectContaining({ equipment: 'barbell', dumbbells: 1, secondary: expect.arrayContaining(['chest']) }),
  );
});

test("the selected exercise's steps are edited in the panel, after its note, and saved with the routine", async () => {
  const { user, api } = await openB();
  const panel = () => screen.getByRole('region', { name: words.selected });
  await user.click(screen.getByRole('button', { name: /^Shoulder press/ }));
  const note = within(panel()).getByRole('textbox', { name: copy.exercises.note });
  const steps = within(panel()).getByRole('textbox', { name: copy.exercises.steps });
  expect(note.compareDocumentPosition(steps) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  await user.clear(steps);
  await user.type(steps, '1. Press.');
  await user.click(save());
  const writes = written(api)[0]!;
  expect(writes.map((w) => w.id)).toEqual([exercise('Shoulder press')]);
  expect(data(writes, exercise('Shoulder press')).how).toBe('1. Press.');
});

test('steps too long show under their field in the panel, and nothing is written', async () => {
  const { user, api } = await openB();
  const steps = () => screen.getByRole('textbox', { name: copy.exercises.steps });
  await user.clear(steps());
  await user.click(steps());
  await user.paste('x'.repeat(601));
  await user.click(save());
  expect(steps()).toHaveAccessibleDescription(`${copy.exercises.stepsHelp(601, 600)} ${copy.exercises.stepsError(600)}`);
  expect(api.writeRecords).not.toHaveBeenCalled();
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
  const { user, api, backend, replica } = await openB({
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
  const { user } = await openB({ writeRecords: () => Promise.reject(new ApiError(422, 'invalid_record', '')) });
  await user.type(field(words.name), '!');
  await user.click(save());
  expect(screen.getByText(copy.saveFailed)).toBeInTheDocument();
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
  const { user, api, replica } = await openB();
  const rotationBase = replica.snapshot().rotation!.changeNo;
  await user.click(screen.getByRole('button', { name: words.editRotation }));
  const dialog = () => screen.getByRole('dialog', { name: words.editRotation });
  await user.click(within(dialog()).getByRole('button', { name: words.moveUpLabel('Routine B') }));
  await user.click(within(dialog()).getByRole('button', { name: words.rotationSave }));
  expect(written(api)).toEqual([
    [expect.objectContaining({ kind: 'rotation', data: { routine_ids: [B, A] } })],
  ]);
  expect(written(api)[0]![0]!.base_change_no).toBe(rotationBase);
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
  await pick(user, dialog.getByRole('combobox', { name: words.addToRotation }), 'Routine A');
  await user.click(dialog.getByRole('button', { name: words.removeLabel('Routine B') }));
  await user.click(dialog.getByRole('button', { name: words.rotationSave }));
  expect(written(api)[0]![0]!.data).toEqual({ routine_ids: [A] });
});

test('an unknown address goes to the list', async () => {
  await open('/routines/nope');
  await act(async () => {});
  expect(location.pathname).toBe('/routines');
});

const openRotation = async (user: Awaited<ReturnType<typeof openB>>['user']) => {
  await user.click(screen.getByRole('button', { name: words.editRotation }));
  return within(screen.getByRole('dialog', { name: words.editRotation }));
};
const rotationSave = () => screen.getByRole('button', { name: words.rotationSave });
/** Another writer's change to any record, pulled. */
const elsewhere = async (
  { backend, replica }: Awaited<ReturnType<typeof openB>>,
  id: string,
  change: (data: Record<string, unknown>) => Record<string, unknown>,
  hidden = false,
) => {
  const record = backend.held.get(id)!;
  await backend.writeRecords([
    { id, kind: record.kind, hidden, data: change(record.data), base_change_no: record.change_no },
  ]);
  await act(() => replica.refresh());
};
const rotationId = () => seedRecords.find((r) => r.kind === 'rotation')!.id;

test('SAVE ROTATION writes nothing while the order is the stored one', async () => {
  const { user, api } = await openB();
  const dialog = await openRotation(user);
  expect(rotationSave()).toBeDisabled();
  await user.click(dialog.getByRole('button', { name: words.moveUpLabel('Routine B') }));
  expect(rotationSave()).toBeEnabled();
  await user.click(dialog.getByRole('button', { name: words.moveDownLabel('Routine B') }));
  expect(rotationSave()).toBeDisabled();
  await user.click(rotationSave());
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('a rotation changed elsewhere while the layer is open is not overwritten unasked', async () => {
  const page = await openB();
  const writes: WebWrite[][] = [];
  const dialog = await openRotation(page.user);
  await elsewhere(page, rotationId(), () => ({ routine_ids: [B] }));
  // Nothing was changed here, so there is nothing to write.
  expect(rotationSave()).toBeDisabled();
  await page.user.click(dialog.getByRole('button', { name: words.moveUpLabel('Routine B') }));
  vi.mocked(page.api.writeRecords).mockImplementationOnce((batch) => {
    writes.push(batch);
    return Promise.reject(new ApiError(409, 'stale', '', 0));
  });
  await page.user.click(rotationSave());
  expect(dialog.getByText(copy.stale)).toBeInTheDocument();
  await page.user.click(rotationSave());
  expect(written(page.api).at(-1)![0]!.data).toEqual({ routine_ids: [B, A] });
});

test('the rotation keeps the routines it does not show, and a doubled one can be removed alone', async () => {
  const page = await openB();
  const unknown = 'f'.repeat(32);
  await elsewhere(page, rotationId(), () => ({ routine_ids: [A, unknown, B, A] }));
  const dialog = await openRotation(page.user);
  await page.user.click(dialog.getByRole('button', { name: words.moveUpLabel('Routine B') }));
  await page.user.click(dialog.getAllByRole('button', { name: words.removeLabel('Routine A') })[1]!);
  await page.user.click(rotationSave());
  expect(written(page.api).at(-1)![0]!.data).toEqual({ routine_ids: [B, unknown, A] });
});

test('SAVE writes nothing when a number is typed back to what it was', async () => {
  const { user, api } = await openB();
  for (const typed of ['03', 'x']) {
    await user.clear(sets('Deadlifts'));
    await user.type(sets('Deadlifts'), typed);
    await user.click(save());
  }
  expect(api.writeRecords).not.toHaveBeenCalled();
  expect(save()).toBeDisabled();
});

const addNote = (user: Awaited<ReturnType<typeof openB>>['user']) =>
  user.type(screen.getByRole('textbox', { name: copy.exercises.note }), ' Slow.');

test('an edit of an exercise alone does not rewrite the routine, changed elsewhere or not', async () => {
  const page = await openB();
  await addNote(page.user);
  await elsewhere(page, B, (data) => ({ ...data, name: 'From the device' }));
  await page.user.click(save());
  expect(written(page.api).at(-1)!.map((w) => w.id)).toEqual([exercise('Deadlifts')]);
  expect(field(words.name)).toHaveValue('From the device');
});

test('after a stale SAVE only what was changed here is written again', async () => {
  const page = await openB();
  await addNote(page.user);
  await elsewhere(page, B, (data) => ({ ...data, name: 'From the device' }));
  await elsewhere(page, exercise('Deadlifts'), (data) => ({ ...data, note: 'Theirs' }));
  vi.mocked(page.api.writeRecords).mockImplementationOnce(() => Promise.reject(new ApiError(409, 'stale', '', 0)));
  await page.user.click(save());
  expect(field(words.name)).toHaveValue('From the device');
  await page.user.click(save());
  expect(written(page.api).at(-1)!.map((w) => w.id)).toEqual([exercise('Deadlifts')]);
});

test('a wrong exercise edit does not block SAVE once the exercise is out of the routine', async () => {
  const { user, api } = await openB();
  await user.click(screen.getByRole('textbox', { name: copy.exercises.note }));
  await user.paste('x'.repeat(200));
  await user.click(screen.getByRole('button', { name: words.removeLabel('Deadlifts') }));
  await user.click(save());
  expect(written(api)[0]!.map((w) => w.id)).toEqual([B]);
});

test('a SAVE refused by an exercise of the other variant shows it', async () => {
  const { user, api } = await openB();
  await user.click(tab('B2'));
  await user.click(screen.getByRole('button', { name: /^Sit-ups/ }));
  await user.click(screen.getByRole('textbox', { name: copy.exercises.note }));
  await user.paste('x'.repeat(200));
  await user.click(tab('B1'));
  await user.click(save());
  expect(tab('B2')).toBeChecked();
  expect(screen.getByRole('textbox', { name: copy.exercises.note })).toHaveAccessibleDescription(
    copy.exercises.noteError,
  );
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('a number being typed in a row that goes away is forgotten', async () => {
  const page = await openB();
  await page.user.clear(sets('Deadlifts'));
  await page.user.type(sets('Deadlifts'), '5');
  await elsewhere(page, exercise('Deadlifts'), (data) => data, true);
  expect(screen.queryByRole('textbox', { name: words.setsLabel('Deadlifts') })).toBeNull();
  expect(save()).toBeDisabled();
});

test('a failed DELETE says so and stays', async () => {
  const { user } = await openB({ writeRecords: () => Promise.reject(new ApiError(500, 'internal', '')) });
  await user.click(screen.getByRole('button', { name: words.deleteRoutine }));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.deleteRoutine }));
  expect(screen.getByText(words.deleteFailed)).toBeInTheDocument();
  expect(location.pathname).toBe(`/routines/${B}`);
});

/** The page with a write that is answered only on `answer()`. */
const withPendingSave = async () => {
  const page = await openB();
  let answer = () => Promise.resolve();
  vi.mocked(page.api.writeRecords).mockImplementationOnce(
    (writes) =>
      new Promise((resolve) => {
        answer = async () => {
          const reply = await page.backend.writeRecords(writes);
          await act(async () => resolve(reply));
        };
      }),
  );
  return { ...page, answer: () => answer() };
};
const noteField = () => screen.getByRole('textbox', { name: copy.exercises.note });
const storedRoutine = (page: Awaited<ReturnType<typeof openB>>) =>
  page.replica.snapshot().routines.find((r) => r.id === B)!;

/** A note edited, the routine renamed on the device and pulled, then SAVE with its answer still out. */
const renamedThenSaving = async () => {
  const page = await withPendingSave();
  const taken = storedRoutine(page).changeNo;
  await addNote(page.user);
  await elsewhere(page, B, (data) => ({ ...data, name: 'From the device' }));
  await page.user.click(save());
  return { ...page, taken };
};

test('typing during a save does not bring back a routine name changed elsewhere', async () => {
  const page = await renamedThenSaving();
  await page.user.type(noteField(), ' More.');
  await page.answer();
  expect(field(words.name)).toHaveValue('From the device');
  await page.user.click(save());
  expect(written(page.api).at(-1)!.map((w) => w.id)).toEqual([exercise('Deadlifts')]);
});

test('the routine edited during such a save keeps its old base, so the next SAVE is stale', async () => {
  const page = await renamedThenSaving();
  await page.user.clear(field(words.short));
  await page.user.type(field(words.short), 'Z');
  await page.answer();
  await page.user.click(save());
  const routine = written(page.api).at(-1)!.find((w) => w.id === B)!;
  // The server refuses it: the other change is said, not overwritten unasked.
  expect(routine.base_change_no).toBe(page.taken);
});

test('a change taken back during the save is kept, of the routine and of an exercise', async () => {
  const page = await withPendingSave();
  const note = (noteField() as HTMLTextAreaElement).value;
  await page.user.type(field(words.name), '!');
  await addNote(page.user);
  await page.user.click(save());
  await page.user.type(field(words.name), '{Backspace}');
  await page.user.clear(noteField());
  if (note) await page.user.type(noteField(), note);
  await page.answer();
  expect(field(words.name)).toHaveValue('Routine B');
  expect(noteField()).toHaveValue(note);
  await page.user.click(save());
  const writes = written(page.api).at(-1)!;
  expect(data(writes, B).name).toBe('Routine B');
  expect(data(writes, exercise('Deadlifts')).note).toBe(note);
});

test('closing the rotation layer with a changed order asks first', async () => {
  const { user, api } = await openB();
  await openRotation(user);
  await user.click(screen.getByRole('button', { name: words.moveUpLabel('Routine B') }));
  const close = () => user.click(within(screen.getByRole('dialog', { name: words.editRotation })).getByRole('button', { name: 'Close' }));
  const question = () => screen.getByRole('alertdialog', { name: copy.leave.title });
  await close();
  await user.click(within(question()).getByRole('button', { name: 'CANCEL' }));
  expect(screen.getByRole('dialog', { name: words.editRotation })).toBeInTheDocument();
  await close();
  await user.click(within(question()).getByRole('button', { name: copy.leave.leave }));
  expect(screen.queryByRole('dialog', { name: words.editRotation })).not.toBeInTheDocument();
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('an unchanged order closes without asking', async () => {
  const { user } = await openB();
  const dialog = await openRotation(user);
  await user.click(dialog.getByRole('button', { name: 'Close' }));
  expect(screen.queryByRole('alertdialog')).not.toBeInTheDocument();
  expect(screen.queryByRole('dialog', { name: words.editRotation })).not.toBeInTheDocument();
});

describe('a SAVE with the server gone saves once it is back (F08, review M6)', () => {
  const gone = () => Promise.reject(new ApiError(0, 'offline', 'no answer'));

  test('the routine editor', async () => {
    const page = await openB();
    const { user, api, replica } = page;
    vi.mocked(api.writeRecords).mockImplementationOnce(gone);
    api.changes = gone;
    await user.clear(sets('Deadlifts'));
    await user.type(sets('Deadlifts'), '4');
    await user.tab();
    await user.click(save());
    expect(screen.getByText(copy.saveOffline)).toBeInTheDocument();
    expect(sets('Deadlifts')).toHaveValue('4');
    await act(() => replica.refresh().catch(() => {}));
    expect(written(api)).toHaveLength(1);
    api.changes = page.backend.changes;
    await act(() => replica.refresh());
    await act(async () => {});
    expect(written(api)).toHaveLength(2);
    expect((data(written(api)[1]!, B).items as object[])[0]).toEqual(expect.objectContaining({ sets: 4 }));
    expect(screen.queryByText(copy.saveOffline)).not.toBeInTheDocument();
    expect(save()).toBeDisabled();
  });

  test('the rotation', async () => {
    const page = await openB();
    const { user, api, replica } = page;
    vi.mocked(api.writeRecords).mockImplementationOnce(gone);
    api.changes = gone;
    await user.click(screen.getByRole('button', { name: words.editRotation }));
    const dialog = () => screen.getByRole('dialog', { name: words.editRotation });
    await user.click(within(dialog()).getByRole('button', { name: words.moveUpLabel('Routine B') }));
    await user.click(within(dialog()).getByRole('button', { name: words.rotationSave }));
    expect(within(dialog()).getByText(copy.saveOffline)).toBeInTheDocument();
    await act(() => replica.refresh().catch(() => {}));
    expect(written(api)).toHaveLength(1);
    api.changes = page.backend.changes;
    await act(() => replica.refresh());
    await act(async () => {});
    expect(written(api)).toHaveLength(2);
    expect(written(api)[1]).toEqual([expect.objectContaining({ kind: 'rotation', data: { routine_ids: [B, A] } })]);
    expect(screen.queryByRole('dialog')).toBeNull();
    expect(rotation()[0]).toHaveTextContent('B1');
  });
});
