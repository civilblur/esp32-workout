import { screen, within } from '@testing-library/react';

import { copy } from '../../copy';

import { fakeHa, haRecord, loggedOut, openHa, saveButton, status, triggerRecord, words } from './renderHa.test-helper';

const triggers = [
  haRecord({}),
  triggerRecord('a', { label: 'Shuffle playlist', entity_id: 'script.shuffle', order: 0, workout_music: false }),
  triggerRecord('b', { label: 'Workout music', entity_id: 'script.workout', order: 1, workout_music: true, x: 1 }),
];

const runs = (label: string) => screen.getByRole('combobox', { name: words.whatRuns(label) });

test.each([1280, 390])('each trigger button is a row: LABEL, RUNS by name, WORKOUT MUSIC, × (%i px)', async (width) => {
  await openHa({ records: triggers, width });
  expect(screen.getByRole('textbox', { name: words.labelOf('Shuffle playlist') })).toHaveValue('Shuffle playlist');
  expect(runs('Shuffle playlist')).toHaveTextContent('Shuffle playlist');
  expect(runs('Workout music')).toHaveTextContent('Workout playlist');
  expect(screen.getByRole('radio', { name: words.isWorkoutMusic('Workout music') })).toBeChecked();
  expect(screen.getByRole('radio', { name: words.makeWorkoutMusic('Shuffle playlist') })).not.toBeChecked();
  expect(screen.getByRole('button', { name: words.removeTrigger('Shuffle playlist') })).toBeInTheDocument();
});

test('adding a trigger writes a trigger record once it runs something', async () => {
  const { user, written } = await openHa({ records: triggers });
  await user.click(screen.getByRole('button', { name: words.addTrigger }));
  await user.click(runs(words.newTrigger));
  await user.click(screen.getByRole('option', { name: /Lights down/ }));
  expect(screen.getByRole('textbox', { name: words.labelOf('Lights down') })).toHaveValue('Lights down');
  await user.click(saveButton());
  expect(written()).toEqual([
    [
      expect.objectContaining({
        kind: 'trigger',
        hidden: false,
        base_change_no: 0,
        data: { label: 'Lights down', entity_id: 'scene.lights_down', order: 2, workout_music: false },
      }),
    ],
  ]);
});

test('WORKOUT MUSIC on one clears it on the other in the same batch', async () => {
  const { user, written } = await openHa({ records: triggers });
  await user.click(screen.getByRole('radio', { name: words.makeWorkoutMusic('Shuffle playlist') }));
  expect(screen.getByRole('radio', { name: words.isWorkoutMusic('Shuffle playlist') })).toBeChecked();
  await user.click(saveButton());
  expect(written()).toHaveLength(1);
  expect(written()[0]!.map((w) => [w.data.label, w.data.workout_music, w.data.x])).toEqual([
    ['Shuffle playlist', true, undefined],
    ['Workout music', false, 1],
  ]);
});

test('× hides the trigger record on SAVE; a label edits in place', async () => {
  const { user, written } = await openHa({ records: triggers });
  const label = screen.getByRole('textbox', { name: words.labelOf('Workout music') });
  await user.clear(label);
  await user.type(label, 'Pump up');
  await user.click(screen.getByRole('button', { name: words.removeTrigger('Shuffle playlist') }));
  expect(screen.queryByRole('textbox', { name: words.labelOf('Shuffle playlist') })).toBeNull();
  await user.click(saveButton());
  expect(written()[0]!.map((w) => [w.data.label, w.hidden])).toEqual([
    ['Shuffle playlist', true],
    ['Pump up', false],
  ]);
});

test('logged out: RUNS and ADD TRIGGER BUTTON are off, RUNS shows the entity; labels still edit', async () => {
  await openHa({ records: triggers, ha: fakeHa({ status: () => Promise.resolve(loggedOut) }) });
  expect(runs('Shuffle playlist')).toBeDisabled();
  expect(runs('Shuffle playlist')).toHaveTextContent('script.shuffle');
  expect(screen.getByRole('button', { name: words.addTrigger })).toBeDisabled();
  expect(screen.getByRole('textbox', { name: words.labelOf('Shuffle playlist') })).toBeEnabled();
  expect(within(screen.getByRole('region', { name: words.title })).getByText(words.logInFirst)).toBeInTheDocument();
});

test('auto workout music saves in ha_settings', async () => {
  const { user, written } = await openHa({ records: triggers });
  await user.click(screen.getByRole('checkbox', { name: words.autoWorkoutMusic }));
  await user.click(saveButton());
  expect(written()[0]).toEqual([
    expect.objectContaining({ kind: 'ha_settings', data: expect.objectContaining({ auto_workout_music: true }) }),
  ]);
});

/** Whether leaving the page (closing or reloading the tab) is asked about first. */
const guarded = () => !window.dispatchEvent(new Event('beforeunload', { cancelable: true }));

test('a new row with a label but nothing to run guards the leave; SAVE stays off, the row says why', async () => {
  const { user } = await openHa({ records: triggers });
  expect(guarded()).toBe(false);
  await user.click(screen.getByRole('button', { name: words.addTrigger }));
  expect(guarded()).toBe(false);
  await user.type(screen.getByRole('textbox', { name: words.labelOf(words.newTrigger) }), 'Lights');
  expect(guarded()).toBe(true);
  expect(saveButton()).toBeDisabled();
  expect(screen.getByText(copy.unsaved)).toBeInTheDocument();
  expect(runs('Lights')).toHaveAccessibleDescription(words.savedOnceItRuns);
});

test('an emptied label is the default again when the field is left', async () => {
  const { user, written } = await openHa({ records: triggers });
  const label = screen.getByRole('textbox', { name: words.labelOf('Workout music') });
  await user.clear(label);
  await user.tab();
  // Named after what it runs: Workout playlist.
  expect(label).toHaveValue('Workout playlist');
  await user.click(saveButton());
  expect(written()[0]!.map((w) => w.data.label)).toEqual(['Workout playlist']);
});

test('after LOG OUT, RUNS shows the entity, not a name from the old list', async () => {
  let reply = status();
  const ha = fakeHa({
    status: () => Promise.resolve(reply),
    logout: vi.fn(() => {
      reply = loggedOut;
      return Promise.resolve();
    }),
  });
  const { user } = await openHa({ records: triggers, ha });
  expect(runs('Workout music')).toHaveTextContent('Workout playlist');
  const haSection = screen.getByRole('region', { name: words.title });
  await user.click(within(haSection).getByRole('button', { name: words.logOut }));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.logOut }));
  expect(runs('Workout music')).toHaveTextContent('script.workout');
});
