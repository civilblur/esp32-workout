import { act, fireEvent, screen, within } from '@testing-library/react';

import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import type { PulledRecord } from '../../../api/types';
import { formatKg } from '../../../model/kg';

import {
  DEADLIFTS,
  id,
  NOON_23_DEC,
  open,
  outbox,
  row,
  runningNow,
  SHOULDER_PRESS,
  sessionClock,
  weight,
  words,
} from './renderSession.test-helper';

sessionClock();

/** Shoulder press's seeded record with some of its data replaced. */
function shoulderPress(data: Record<string, unknown>): PulledRecord {
  const seeded = seedRecords.find((record) => record.id === SHOULDER_PRESS)!;
  return { ...seeded, data: { ...seeded.data, ...data }, changed_at_ms: 2, change_no: 2000 };
}

async function openShoulderPress(data: Record<string, unknown> = {}) {
  const page = await open({ records: [shoulderPress(data)] });
  await page.user.click(row('Shoulder press, 0 of 3 sets'));
  return page;
}

const howToButton = () => screen.getByRole('button', { name: words.howTo.open('Shoulder press') });
const howTo = () => screen.getByRole('dialog', { name: 'How to do shoulder press' });
const dumbbellButton = (kg: string) => screen.getByRole('button', { name: words.dumbbell.open(kg) });
const follows = (a: Element, b: Element) => Boolean(a.compareDocumentPosition(b) & Node.DOCUMENT_POSITION_FOLLOWING);

test('how-to shows NOTE beside the picture and STEPS below, a step a line', async () => {
  const { user } = await openShoulderPress({ note: 'Grab the 8 kg pair.' });
  await user.click(howToButton());
  const layer = within(howTo());
  const picture = layer.getByRole('img', { name: 'Shoulder press' });
  const top = picture.closest('[data-part="top"]') as HTMLElement;
  expect(within(top).getByText('Grab the 8 kg pair.')).toBeInTheDocument();
  expect(within(top).queryByText(words.howTo.steps)).not.toBeInTheDocument();
  expect(follows(top, layer.getByText(words.howTo.steps))).toBe(true);
  const steps = layer.getAllByRole('listitem');
  expect(steps).toHaveLength(5);
  // The typed number stands in its own column, left of the wrapped lines.
  expect(steps[0]!.children).toHaveLength(2);
  expect(steps[0]!.children[0]).toHaveTextContent('1.');
  expect(steps[4]!.children[0]).toHaveTextContent('5.');
  expect(steps[2]!.children[1]).toHaveTextContent('Lower under control to shoulder height, about 2 s down.');
});

test('without a note STEPS stands beside the picture', async () => {
  const { user } = await openShoulderPress();
  await user.click(howToButton());
  const layer = within(howTo());
  expect(layer.queryByText(words.howTo.note)).not.toBeInTheDocument();
  const top = layer.getByRole('img', { name: 'Shoulder press' }).closest('[data-part="top"]') as HTMLElement;
  expect(within(top).getByText(words.howTo.steps)).toBeInTheDocument();
  expect(within(top).getAllByRole('listitem')).toHaveLength(5);
});

test('without steps: "No steps yet." and EDIT STEPS links to the exercise', async () => {
  const { user } = await openShoulderPress({ how: '' });
  await user.click(howToButton());
  const layer = within(howTo());
  expect(layer.getByText('No steps yet.')).toBeInTheDocument();
  expect(layer.queryByRole('listitem')).not.toBeInTheDocument();
  const link = layer.getByRole('link', { name: 'EDIT STEPS' });
  expect(link).toHaveAttribute('href', `/exercises/${SHOULDER_PRESS}`);
  await user.click(link);
  expect(screen.getByText('exercise')).toBeInTheDocument();
});

test('the dumbbell layer shows the load and USE takes the other one', async () => {
  const { user } = await openShoulderPress({ weight_g: 8000 });
  expect(dumbbellButton('8')).toHaveAccessibleName('Weight (kg), show how to load the dumbbell for 8 kg');
  await user.click(dumbbellButton('8'));
  const layer = within(screen.getByRole('dialog', { name: 'Dumbbell load' }));
  expect(layer.getByText(words.dumbbell.loaded).parentElement).toHaveTextContent(/^LOADED \(KG\)8.25$/);
  expect(layer.getByText('EACH SIDE 3.5 KG: 2.5 + 0.5 + 0.5')).toBeInTheDocument();
  expect(layer.getByText('Dumbbell handle, 1.25 kg')).toBeInTheDocument();
  expect(layer.getByText('DUMBBELLS').parentElement).toHaveTextContent('DUMBBELLS2');
  expect(layer.getByText('7.25 kg · 2.5 + 0.5 each side')).toBeInTheDocument();
  await user.click(layer.getByRole('button', { name: 'USE 7.25 KG' }));
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  expect(weight()).toHaveAttribute('aria-valuenow', '7250');
});

test("ENTERED's − and + go to the next load the owned plates make, and the layer stays", async () => {
  const { user } = await openShoulderPress({ weight_g: 8000 });
  await user.click(dumbbellButton('8'));
  const layer = within(screen.getByRole('dialog', { name: 'Dumbbell load' }));
  const entered = layer.getByRole('spinbutton', { name: words.dumbbell.entered });
  const less = layer.getByRole('button', { name: words.lowerWeight });
  const more = layer.getByRole('button', { name: words.raiseWeight });
  expect(entered).toHaveAttribute('aria-valuetext', '8 KG');
  // From 8 kg, + takes what it loads: exact, so no other load and no USE; the plates make nothing heavier.
  await user.click(more);
  expect(entered).toHaveAttribute('aria-valuetext', '8.25 KG');
  expect(layer.getByText(words.dumbbell.loaded).parentElement).toHaveTextContent(/^LOADED \(KG\)8.25$/);
  expect(layer.queryByRole('button', { name: /^USE / })).not.toBeInTheDocument();
  expect(more).toHaveAttribute('aria-disabled', 'true');
  // − steps by loads: 7.25, 6.25, 3.25 (two 0.5s a side), and the form's weight follows.
  for (const kg of ['7.25', '6.25', '3.25', '2.25', '1.25']) {
    await user.click(less);
    expect(entered).toHaveAttribute('aria-valuetext', `${kg} KG`);
    expect(layer.getByText(words.dumbbell.loaded).parentElement).toHaveTextContent(`${words.dumbbell.loaded}${kg}`);
  }
  expect(less).toHaveAttribute('aria-disabled', 'true');
  expect(screen.getByRole('dialog')).toBeInTheDocument();
  await user.click(layer.getByRole('button', { name: 'Close the dumbbell load' }));
  expect(weight()).toHaveAttribute('aria-valuenow', '1250');
});

test('plates that are not owned are named, and the nearest load is offered', async () => {
  const { user } = await openShoulderPress({ weight_g: 16_250 });
  await user.click(dumbbellButton('16.25'));
  const layer = within(screen.getByRole('dialog'));
  expect(layer.getByText(/^Short: /)).toBeInTheDocument();
  expect(layer.getByText('NEAREST YOU CAN LOAD')).toBeInTheDocument();
});

test("a dumbbell exercise has a dumbbell button beside its how-to: it opens DUMBBELL LOAD, which follows the form's weight", async () => {
  const { user } = await openShoulderPress({ weight_g: 8_000 });
  const icon = screen.getByRole('button', { name: words.dumbbell.show('Shoulder press', '8') });
  // Beside the how-to button, after it, a 44 px target.
  expect(follows(howToButton(), icon)).toBe(true);
  expect(icon).toHaveAttribute('data-component', 'SbIconButton');
  expect(icon).toHaveAttribute('aria-haspopup', 'dialog');
  await user.click(icon);
  const layer = within(screen.getByRole('dialog', { name: 'Dumbbell load' }));
  expect(icon).toHaveAttribute('aria-expanded', 'true');
  expect(layer.getByText('8.25')).toBeInTheDocument();
  // ENTERED's + is the form's weight too, and the drawing follows.
  await user.click(layer.getByRole('button', { name: words.raiseWeight }));
  expect(weight()).not.toHaveAttribute('aria-valuenow', '8000');
  await user.click(layer.getByRole('button', { name: 'Close the dumbbell load' }));
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  expect(icon).toHaveFocus();
  expect(icon).toHaveAccessibleName(words.dumbbell.show('Shoulder press', formatKg(Number(weight().getAttribute('aria-valuenow')))));
});

test("a barbell exercise's WEIGHT opens nothing, and it has no dumbbell button", async () => {
  const { user } = await open();
  expect(screen.queryByRole('button', { name: /load the dumbbell/ })).not.toBeInTheDocument();
  expect(screen.queryByRole('button', { name: /^Show how to load/ })).not.toBeInTheDocument();
  await user.click(screen.getByText(words.weight));
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
});

test('× is the only exit', async () => {
  const { user } = await openShoulderPress();
  const layers = [
    { trigger: howToButton, close: 'Close how to' },
    { trigger: () => dumbbellButton('0'), close: 'Close the dumbbell load' },
  ];
  for (const { trigger, close } of layers) {
    await user.click(trigger());
    const dialog = screen.getByRole('dialog');
    // A press beside the panel changes nothing.
    await user.click(dialog);
    expect(screen.getByRole('dialog')).toBeInTheDocument();
    await user.click(within(dialog).getByRole('button', { name: close }));
    expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
    await user.click(trigger());
    fireEvent.keyDown(screen.getByRole('dialog'), { key: 'Escape' });
    expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  }
});

test('an open layer stays over a change of width', async () => {
  const { user } = await openShoulderPress();
  await user.click(howToButton());
  setTestWidth(400);
  expect(howTo()).toBeInTheDocument();
});

test('a step is split only at a typed number and a space; other lines stay whole', async () => {
  const { user } = await openShoulderPress({ how: '2.5 kg plates go on first.\nThen press.\n3) Lower.' });
  await user.click(howToButton());
  const steps = within(howTo()).getAllByRole('listitem');
  expect(steps.map((step) => [...step.children].map((part) => part.textContent))).toEqual([
    ['2.5 kg plates go on first.'],
    ['Then press.'],
    ['3)', 'Lower.'],
  ]);
});

test('an open layer stays on its exercise when the set that completes it arrives', async () => {
  const { user } = await open({ records: runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }]) });
  await user.click(screen.getByRole('button', { name: words.howTo.open('Deadlifts') }));
  const third = { session_id: id(500), exercise_id: DEADLIFTS, set_no: 3, weight_g: 10_000, reps: 8 };
  await act(() => outbox.enqueue([{ id: id(900), kind: 'set', patch: { ...third, logged_at_ms: NOON_23_DEC } }]));
  expect(screen.getByRole('dialog', { name: 'How to do deadlifts' })).toBeInTheDocument();
  expect(row('Deadlifts, 3 of 3 sets, shown')).toBeInTheDocument();
});
