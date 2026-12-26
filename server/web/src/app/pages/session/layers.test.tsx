import { fireEvent, screen, within } from '@testing-library/react';

import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import type { PulledRecord } from '../../../api/types';

import { open, row, SHOULDER_PRESS, sessionClock, weight, words } from './renderSession.test-helper';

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
const howTo = () => screen.getByRole('dialog', { name: 'HOW TO · SHOULDER PRESS' });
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
  await user.click(dumbbellButton('8'));
  const layer = within(screen.getByRole('dialog', { name: 'DUMBBELL LOAD' }));
  expect(layer.getByText('LOADED').parentElement).toHaveTextContent('LOADED8.25KG');
  expect(layer.getByText('EACH SIDE 3.5 KG: 2.5 + 0.5 + 0.5')).toBeInTheDocument();
  expect(layer.getByText('Dumbbell handle, 1.25 kg')).toBeInTheDocument();
  expect(layer.getByText('DUMBBELLS').parentElement).toHaveTextContent('DUMBBELLS2');
  expect(layer.getByText('7.25 kg · 2.5 + 0.5 each side')).toBeInTheDocument();
  await user.click(layer.getByRole('button', { name: 'USE 7.25 KG' }));
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  expect(weight()).toHaveAttribute('aria-valuenow', '7250');
});

test('plates that are not owned are named, and the nearest load is offered', async () => {
  const { user } = await openShoulderPress({ weight_g: 16_250 });
  await user.click(dumbbellButton('16.25'));
  const layer = within(screen.getByRole('dialog'));
  expect(layer.getByText(/^Short: /)).toBeInTheDocument();
  expect(layer.getByText('NEAREST YOU CAN LOAD')).toBeInTheDocument();
});

test("a barbell exercise's WEIGHT opens nothing", async () => {
  const { user } = await open();
  expect(screen.queryByRole('button', { name: /load the dumbbell/ })).not.toBeInTheDocument();
  await user.click(screen.getByText(words.weight));
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
});

test('× is the only exit', async () => {
  const { user } = await openShoulderPress();
  for (const trigger of [howToButton, () => dumbbellButton('0')]) {
    await user.click(trigger());
    const dialog = screen.getByRole('dialog');
    // A press beside the panel changes nothing.
    await user.click(dialog);
    expect(screen.getByRole('dialog')).toBeInTheDocument();
    await user.click(within(dialog).getByRole('button', { name: 'Close' }));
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
