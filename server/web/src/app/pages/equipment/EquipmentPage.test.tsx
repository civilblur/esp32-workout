import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import { ApiError, type ApiClient } from '../../../api/client';
import type { PulledRecord, WebWrite } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppFrame } from '../../AppFrame';
import { AppServicesProvider } from '../../context';
import { copy } from '../../copy';
import { pick } from '../../../../test/select';

const words = copy.equipment;
const DB = 'd'.repeat(32);
const HANDLE = 'Dumbbell handle';
const seedId = (kind: string, grams: number) =>
  seedRecords.find((r) => r.kind === kind && r.data.weight_g === grams)!.id;

/** A server holding the seed: it stores writes, and `change` is another writer's edit. */
function server() {
  const held = new Map(seedRecords.map((r) => [r.id, r]));
  let last = seedRecords.length;
  const put = (record: Omit<PulledRecord, 'change_no'>) => {
    const stored = { ...record, change_no: ++last };
    held.set(record.id, stored);
    return stored;
  };
  const changes: ApiClient['changes'] = (since) =>
    Promise.resolve({
      records: [...held.values()].filter((r) => r.change_no > since).sort((a, b) => a.change_no - b.change_no),
      next: last,
      more: false,
      db_id: DB,
    });
  const writeRecords = (writes: WebWrite[]) =>
    Promise.resolve({
      db_id: DB,
      records: writes.map(({ id, kind, hidden, data }) =>
        put({ id, kind, hidden, data, changed_at_ms: 1, approx: false, writer: 'web' }),
      ),
    });
  const change = (id: string, data: Record<string, unknown>) => {
    const record = held.get(id)!;
    return put({ ...record, data: { ...record.data, ...data } });
  };
  return { held, changes, writeRecords, change };
}

async function open(width = 1280, overrides: Partial<ApiClient> = {}) {
  setTestWidth(width);
  history.replaceState(null, '', '/equipment');
  const backend = server();
  const api = fakeApi({ changes: backend.changes, writeRecords: vi.fn(backend.writeRecords), ...overrides });
  const replica = new Replica(api);
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => 0}>
        <ReplicaProvider replica={replica}>
          <AppFrame username="alex" onLogOut={() => {}} />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { user: userEvent.setup(), api, replica, backend };
}

afterEach(() => history.replaceState(null, '', '/'));

const save = () => screen.getByRole('button', { name: words.saveLabel });
const owned = (name: string) => screen.getByRole('spinbutton', { name });
const button = (name: string) => screen.getByRole('button', { name });
const newWeight = () => screen.getByRole('textbox', { name: words.newPlateWeight });
const plates = () => within(screen.getByRole('list', { name: words.plates })).getAllByRole('listitem');
const written = (api: ApiClient) => vi.mocked(api.writeRecords).mock.calls.map(([writes]) => writes);

test.each([1280, 390])('shows the plates, the handles and the load at %i px', async (width) => {
  await open(width);
  expect(plates()).toHaveLength(2);
  expect(plates()[0]).toHaveTextContent('2.5 KG');
  expect(owned('2.5 kg plates owned')).toHaveTextContent('4');
  expect(owned('0.5 kg plates owned')).toHaveTextContent('8');
  expect(owned(`${HANDLE}, number owned`)).toHaveTextContent('2');
  expect(screen.getByRole('radio', { name: `${HANDLE} is the default` })).toBeChecked();
  expect(screen.getByRole('combobox', { name: words.handle })).toHaveTextContent(`${HANDLE}, 1.25 kg`);
  expect(screen.getByText('8.25 KG LOADED · 3.5 EACH SIDE: 2.5 + 0.5 + 0.5')).toBeInTheDocument();
  expect(screen.getByText('(3.0 each side: 2.5 + 0.5)')).toBeInTheDocument();
  expect(screen.getByText('2 handles, 4 × 2.5 kg, 8 × 0.5 kg')).toBeInTheDocument();
  expect(screen.getByText(words.enough)).toBeInTheDocument();
  expect(
    screen.getByRole('img', {
      name: 'One dumbbell: a 1.25 kg handle with 2.5, 0.5 and 0.5 kg plates on each side, heaviest nearest the grip',
    }),
  ).toBeInTheDocument();
  expect(save()).toBeDisabled();
});

test('the phone leads back to MORE', async () => {
  await open(390);
  expect(plates()).toHaveLength(2);
  expect(screen.getAllByRole('link', { name: 'MORE' })[0]).toHaveAttribute('href', '/more');
});

test('the preview loads the typed values before they are saved', async () => {
  const { user } = await open();
  await user.click(button(words.lighter));
  expect(screen.getByRole('spinbutton', { name: words.weightKg })).toHaveTextContent(/^7.75$/);
  await user.click(button('Remove the 0.5 kg plate'));
  expect(screen.getByText('6.25 KG LOADED · 2.5 EACH SIDE: 2.5')).toBeInTheDocument();
  await user.click(button('One fewer 2.5 kg plate'));
  expect(screen.getByText('Short: 1 × 2.5 kg')).toBeInTheDocument();
});

test('SAVE writes the changed rows', async () => {
  const { user, api } = await open();
  await user.click(button('One more 2.5 kg plate'));
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(button(words.addPlate));
  await user.type(newWeight(), '1,25');
  await user.click(button('One more 1.25 kg plate'));
  await user.click(save());
  expect(written(api)).toEqual([
    [
      expect.objectContaining({ id: seedId('weight_chip', 2500), data: { weight_g: 2500, count: 5 } }),
      expect.objectContaining({ kind: 'weight_chip', base_change_no: 0, data: { weight_g: 1250, count: 2 } }),
    ],
  ]);
  expect(screen.getByRole('status')).toBeEmptyDOMElement();
  expect(plates().map((row) => row.textContent)).toEqual([
    expect.stringContaining('2.5 KG'),
    expect.stringContaining('1.25 KG'),
    expect.stringContaining('0.5 KG'),
  ]);
});

test('a wrong weight and a missing name are said, and nothing is written', async () => {
  const { user, api } = await open();
  await user.click(button(words.addPlate));
  await user.type(newWeight(), '0.3');
  await user.click(button(words.addHandle));
  expect(screen.queryByText(words.weightError)).not.toBeInTheDocument();
  await user.click(save());
  expect(screen.getByText(words.weightError)).toBeInTheDocument();
  expect(screen.getByText(words.nameError)).toBeInTheDocument();
  expect(newWeight()).toHaveAttribute('aria-invalid', 'true');
  expect(screen.getByRole('textbox', { name: words.handleName })).toHaveAttribute('aria-invalid', 'true');
  expect(written(api)).toEqual([]);
});

test('a stored handle is renamed where it stands', async () => {
  const { user, api } = await open();
  expect(screen.queryByRole('textbox')).not.toBeInTheDocument();
  await user.click(button(`Rename ${HANDLE}`));
  const name = screen.getByRole('textbox', { name: words.handleName });
  expect(name).toHaveFocus();
  await user.clear(name);
  await user.type(name, 'Short bar');
  await user.click(save());
  expect(written(api)).toEqual([
    [expect.objectContaining({ kind: 'handle', data: expect.objectContaining({ name: 'Short bar' }) })],
  ]);
  expect(button('Rename Short bar')).toBeInTheDocument();
  expect(screen.queryByRole('textbox')).not.toBeInTheDocument();
});

test('a stored handle weight is changed where it stands', async () => {
  const { user } = await open(390);
  await user.click(button(`1.25 KG, change the weight of ${HANDLE}`));
  const weight = screen.getByRole('textbox', { name: words.handleWeight });
  expect(weight).toHaveFocus();
  await user.clear(weight);
  await user.type(weight, '2');
  expect(screen.getByRole('combobox', { name: words.handle })).toHaveTextContent(`${HANDLE}, 2 kg`);
});

test('removing the default hands it on, and the preview follows the picked handle', async () => {
  const { user, api } = await open();
  await user.click(button(words.addHandle));
  await user.type(screen.getByRole('textbox', { name: words.handleName }), 'EZ bar');
  await user.click(button('One fewer EZ bar'));
  await pick(user, screen.getByRole('combobox', { name: words.handle }), 'EZ bar, 1.25 kg');
  expect(screen.getByText('Short: 1 handle')).toBeInTheDocument();
  await user.click(button(`Remove ${HANDLE}`));
  expect(screen.getByRole('radio', { name: 'EZ bar is the default' })).toBeChecked();
  await user.click(save());
  expect(written(api)[0]).toEqual([
    expect.objectContaining({ kind: 'handle', hidden: true }),
    expect.objectContaining({ data: { name: 'EZ bar', weight_g: 1250, count: 1, is_default: true } }),
  ]);
});

test('a stale SAVE keeps the draft, and the next one replaces the other change', async () => {
  const plate = seedId('weight_chip', 2500);
  const { user, api, backend } = await open();
  const stale = () => Promise.reject(new ApiError(409, 'stale', 'stale', 0));
  await user.click(button('One more 2.5 kg plate'));
  const { change_no } = backend.change(plate, { count: 2, colour: 'red' });
  backend.change(seedId('weight_chip', 500), { count: 10 });
  vi.mocked(api.writeRecords).mockImplementationOnce(stale);
  await user.click(save());
  expect(screen.getByRole('alert')).toHaveTextContent(copy.stale);
  expect(owned('2.5 kg plates owned')).toHaveTextContent('5');
  expect(owned('0.5 kg plates owned')).toHaveTextContent('10');
  await user.click(save());
  expect(written(api)[1]).toEqual([
    expect.objectContaining({
      id: plate,
      data: { weight_g: 2500, count: 5, colour: 'red' },
      base_change_no: change_no,
    }),
  ]);
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

test('a failed SAVE says so and keeps the draft', async () => {
  const { user } = await open(1280, { writeRecords: () => Promise.reject(new ApiError(500, 'internal', 'failed')) });
  await user.click(button('One more 2.5 kg plate'));
  await user.click(save());
  expect(screen.getByText(copy.saveFailed)).toBeInTheDocument();
  expect(owned('2.5 kg plates owned')).toHaveTextContent('5');
});

test('leaving with unsaved changes asks first', async () => {
  const { user } = await open();
  await user.click(button('One more 2.5 kg plate'));
  await user.click(screen.getByRole('link', { name: 'STATS' }));
  expect(screen.getByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
  expect(location.pathname).toBe('/equipment');
});

const stepperOf = (name: string) => owned(name).closest('[data-component="SbStepper"]')!;
const drawing = () => screen.getByRole('img', { name: /^One dumbbell/ });

test('a plate stepped to none is not loaded, and SAVE hides it, as the device does', async () => {
  const { user, api } = await open();
  owned('0.5 kg plates owned').focus();
  await user.keyboard('{Home}');
  expect(screen.getByText('6.25 KG LOADED · 2.5 EACH SIDE: 2.5')).toBeInTheDocument();
  expect(screen.getByText(words.enough)).toBeInTheDocument();
  await user.click(save());
  expect(written(api)).toEqual([
    [expect.objectContaining({ id: seedId('weight_chip', 500), hidden: true, data: { weight_g: 500, count: 0 } })],
  ]);
  expect(plates()).toHaveLength(1);
});

test('the calculator weight is the large stepper', async () => {
  await open();
  expect(stepperOf(words.weightKg)).toHaveAttribute('data-size', 'xl');
});

test.each([
  [1280, '0 0 520 196'],
  [390, '100 0 320 196'],
])('at %i px the drawing is the mockup\'s, %s', async (width, viewBox) => {
  await open(width);
  expect(drawing()).toHaveAttribute('viewBox', viewBox);
  for (const text of drawing().querySelectorAll('text')) expect(text).toHaveAttribute('font-weight', '500');
});

test('more plates than the phone crop holds widen it on both sides', async () => {
  const { user } = await open(390);
  for (let i = 0; i < 20; i++) await user.click(button(words.heavier));
  const [x, , width] = drawing().getAttribute('viewBox')!.split(' ').map(Number);
  expect(x).toBeLessThan(100);
  expect(2 * x! + width!).toBe(520);
});

/** A SAVE whose answer the test gives. */
function held() {
  let answer = () => {};
  const writeRecords = vi.fn<ApiClient['writeRecords']>();
  const hold = (backend: ReturnType<typeof server>) =>
    writeRecords.mockImplementationOnce(
      (writes) =>
        new Promise((resolve) => {
          answer = () => void backend.writeRecords(writes).then(resolve);
        }),
    );
  return { writeRecords, hold, answer: () => act(async () => answer()) };
}

test('SAVE is sent once while its answer is out, and a value put back meanwhile is kept', async () => {
  const pending = held();
  const { user, backend } = await open(1280, { writeRecords: pending.writeRecords });
  pending.hold(backend);
  await user.click(button('One more 2.5 kg plate'));
  await user.click(save());
  await user.click(save());
  await user.click(button('One fewer 2.5 kg plate'));
  await pending.answer();
  expect(pending.writeRecords).toHaveBeenCalledTimes(1);
  expect(owned('2.5 kg plates owned')).toHaveTextContent('4');
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
});

test('a stale SAVE that the other writer already made leaves nothing to say', async () => {
  const { user, api, backend } = await open();
  await user.click(button('One more 2.5 kg plate'));
  backend.change(seedId('weight_chip', 2500), { count: 5 });
  vi.mocked(api.writeRecords).mockImplementationOnce(() => Promise.reject(new ApiError(409, 'stale', 'stale', 0)));
  await user.click(save());
  expect(screen.queryByText(copy.stale)).not.toBeInTheDocument();
  expect(save()).toBeDisabled();
});

test('an offline SAVE with nothing left to save says nothing (review M5)', async () => {
  let fail = () => {};
  const { user } = await open(1280, {
    writeRecords: () => new Promise((_, reject) => (fail = () => reject(new ApiError(0, 'offline', 'gone')))),
  });
  await user.click(button('One more 2.5 kg plate'));
  await user.click(save());
  // Put back while the answer is out: nothing is left to save.
  await user.click(button('One fewer 2.5 kg plate'));
  await act(async () => fail());
  expect(screen.queryByText(copy.saveOffline)).not.toBeInTheDocument();
  expect(save()).toBeDisabled();
});
