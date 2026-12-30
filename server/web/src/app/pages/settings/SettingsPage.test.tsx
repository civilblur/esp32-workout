import { act, render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import { ApiError, type ApiClient } from '../../../api/client';
import type { PulledRecord, WebWrite } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { SEED_SETTINGS_ID } from '../../../model/records';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppFrame } from '../../AppFrame';
import { AppServicesProvider } from '../../context';
import { copy } from '../../copy';
import { fakeAudio } from './fakeAudio.test-helper';
import { formatCountdown, formatPairingCode } from './pairingFormat';
import { optionNames, pick } from '../../../../test/select';

const words = copy.settings;
const DB = 'd'.repeat(32);

/**
 * A server holding the seed with `settings` in its settings record, or without that record for `null`; `change` is
 * another writer's edit.
 */
function server(settings: Record<string, unknown> | null) {
  const held = new Map(seedRecords.filter((r) => settings || r.id !== SEED_SETTINGS_ID).map((r) => [r.id, r]));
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
  const change = (data: Record<string, unknown>) => {
    const record = held.get(SEED_SETTINGS_ID)!;
    return put({ ...record, data: { ...record.data, ...data } });
  };
  if (settings) change(settings);
  return { changes, writeRecords, change };
}

interface Options {
  width?: number;
  settings?: Record<string, unknown> | null;
  overrides?: Partial<ApiClient>;
}

async function open({ width = 1280, settings = {}, overrides = {} }: Options = {}) {
  setTestWidth(width);
  history.replaceState(null, '', '/settings');
  const backend = server(settings);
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

afterEach(() => {
  history.replaceState(null, '', '/');
  vi.unstubAllGlobals();
});

const button = (name: string) => screen.getByRole('button', { name });
const save = () => button(copy.save);
const value = (name: string) => screen.getByRole('spinbutton', { name });
const reads = (name: string) => value(name).getAttribute('aria-valuetext') ?? value(name).textContent;
const alarm = () => screen.getByRole('combobox', { name: words.sound });
const stop = () => screen.getByRole('combobox', { name: words.alarmStopsAfter });
const written = (api: ApiClient) => vi.mocked(api.writeRecords).mock.calls.map(([writes]) => writes);

test.each([1280, 390])('shows the training settings and the rest alarm at %i px', async (width) => {
  const { user } = await open({ width });
  expect(screen.getByRole('region', { name: words.training })).toBeInTheDocument();
  expect(reads(words.weeklyTarget)).toBe('2 days');
  expect(reads(words.reminderAfter)).toBe('3 days');
  expect(reads(words.headsUp)).toBe('1 day before');
  expect(alarm()).toHaveTextContent('Chime');
  expect(await optionNames(user, alarm())).toEqual(['Off', 'Chime', 'Pulse', 'Bell', 'Triple beep']);
  expect(stop()).toHaveTextContent('10 s');
  expect(await optionNames(user, stop())).toEqual(['5 s', '10 s', '30 s']);
  expect(save()).toBeDisabled();
});

test('the phone leads back to MORE', async () => {
  await open({ width: 390 });
  expect(screen.getAllByRole('link', { name: 'MORE' })[0]).toHaveAttribute('href', '/more');
});

test('one of a day is a day', async () => {
  await open({ settings: { weekly_target: 1, heads_up_days: 2 } });
  expect(reads(words.weeklyTarget)).toBe('1 day');
  expect(reads(words.headsUp)).toBe('2 days before');
});

test('the steppers stop at the limits of the device', async () => {
  const { user } = await open({ settings: { weekly_target: 7, remind_after_days: 14, heads_up_days: 0 } });
  await user.click(button(words.raiseTarget));
  expect(reads(words.weeklyTarget)).toBe('7 days');
  await user.click(button(words.remindLater));
  expect(reads(words.reminderAfter)).toBe('14 days');
  expect(value(words.weeklyTarget)).toHaveAttribute('aria-valuemin', '1');
  expect(value(words.reminderAfter)).toHaveAttribute('aria-valuemin', '2');
});

test('heads-up limit follows the reminder', async () => {
  const { user } = await open({ settings: { heads_up_days: 2 } });
  expect(value(words.headsUp)).toHaveAttribute('aria-valuemax', '2');
  await user.click(button(words.headsUpEarlier));
  expect(reads(words.headsUp)).toBe('2 days before');
  await user.click(button(words.remindSooner));
  expect(reads(words.reminderAfter)).toBe('2 days');
  expect(reads(words.headsUp)).toBe('1 day before');
  await user.click(button(words.remindLater));
  expect(reads(words.headsUp)).toBe('1 day before');
});

test('heads-up 0 reads Off', async () => {
  const { user } = await open();
  await user.click(button(words.headsUpCloser));
  expect(value(words.headsUp)).toHaveTextContent(/^Off$/);
});

test('training and alarm save as one settings record keeping other keys', async () => {
  const { user, api } = await open({ settings: { session_gap_min: 90, future_field: 'kept' } });
  await user.click(button(words.raiseTarget));
  await pick(user, alarm(), 'Bell');
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(save());
  expect(written(api)).toEqual([
    [
      {
        id: SEED_SETTINGS_ID,
        kind: 'settings',
        hidden: false,
        base_change_no: seedRecords.length + 1,
        data: {
          weekly_target: 3,
          remind_after_days: 3,
          heads_up_days: 1,
          session_gap_min: 90,
          rest_alarm: 'bell',
          rest_alarm_stop_s: 10,
          future_field: 'kept',
        },
      },
    ],
  ]);
  expect(screen.getByRole('status')).toBeEmptyDOMElement();
  expect(save()).toBeDisabled();
  expect(alarm()).toHaveTextContent('Bell');
});

test('a change taken back is no change', async () => {
  const { user } = await open();
  await user.click(button(words.raiseTarget));
  await user.click(button(words.lowerTarget));
  expect(save()).toBeDisabled();
});

test('a stale SAVE keeps the draft, and the next one replaces the other change', async () => {
  const { user, api, backend } = await open();
  await user.click(button(words.raiseTarget));
  const { change_no } = backend.change({ weekly_target: 5, remind_after_days: 6, colour: 'red' });
  vi.mocked(api.writeRecords).mockImplementationOnce(() => Promise.reject(new ApiError(409, 'stale', 'stale', 0)));
  await user.click(save());
  // It names what the other side set in the field typed here, not the ones only it changed (F17).
  expect(screen.getByRole('alert').textContent).toBe(copy.staleNow([copy.isNow(words.weeklyTarget, '5')]));
  expect(reads(words.weeklyTarget)).toBe('3 days');
  expect(reads(words.reminderAfter)).toBe('6 days');
  await user.click(save());
  expect(written(api)[1]).toEqual([
    expect.objectContaining({
      base_change_no: change_no,
      data: expect.objectContaining({ weekly_target: 3, remind_after_days: 6, colour: 'red' }),
    }),
  ]);
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

/** SAVE that is refused as stale after another writer stored `theirs`, then SAVE again. */
async function saveTwice({ user, api, backend }: Awaited<ReturnType<typeof open>>, theirs: Record<string, unknown>) {
  backend.change(theirs);
  vi.mocked(api.writeRecords).mockImplementationOnce(() => Promise.reject(new ApiError(409, 'stale', 'stale', 0)));
  await user.click(save());
  await user.click(save());
  return written(api)[1]![0]!.data;
}

test('a heads-up from elsewhere stays under a reminder lowered here', async () => {
  const page = await open({ settings: { remind_after_days: 5, heads_up_days: 1 } });
  await page.user.click(button(words.remindSooner));
  await page.user.click(button(words.remindSooner));
  const data = await saveTwice(page, { heads_up_days: 4 });
  expect(data).toMatchObject({ remind_after_days: 3, heads_up_days: 2 });
  expect(reads(words.headsUp)).toBe('2 days before');
});

test('a heads-up typed here stays under a reminder lowered elsewhere', async () => {
  const page = await open({ settings: { remind_after_days: 5, heads_up_days: 2 } });
  await page.user.click(button(words.headsUpEarlier));
  await page.user.click(button(words.headsUpEarlier));
  const data = await saveTwice(page, { remind_after_days: 4 });
  expect(data).toMatchObject({ remind_after_days: 4, heads_up_days: 3 });
  expect(reads(words.headsUp)).toBe('3 days before');
});

test('a stored heads-up out of range is brought under the reminder by the next change', async () => {
  const { user, api } = await open({ settings: { remind_after_days: 3, heads_up_days: 6 } });
  await user.click(button(words.raiseTarget));
  expect(reads(words.headsUp)).toBe('2 days before');
  await user.click(save());
  expect(written(api)[0]![0]!.data).toMatchObject({ weekly_target: 3, heads_up_days: 2 });
});

test('a stale SAVE that leaves nothing to replace says nothing', async () => {
  const { user, api, backend } = await open();
  await user.click(button(words.raiseTarget));
  backend.change({ weekly_target: 3 });
  vi.mocked(api.writeRecords).mockImplementationOnce(() => Promise.reject(new ApiError(409, 'stale', 'stale', 0)));
  await user.click(save());
  expect(reads(words.weeklyTarget)).toBe('3 days');
  expect(save()).toBeDisabled();
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

test('the first SAVE makes the settings record', async () => {
  const { user, api } = await open({ settings: null });
  await user.click(button(words.raiseTarget));
  await user.click(save());
  expect(written(api)).toEqual([
    [
      {
        id: SEED_SETTINGS_ID,
        kind: 'settings',
        hidden: false,
        base_change_no: 0,
        data: {
          weekly_target: 3,
          remind_after_days: 3,
          heads_up_days: 1,
          session_gap_min: 120,
          rest_alarm: 'chime',
          rest_alarm_stop_s: 10,
        },
      },
    ],
  ]);
});

test('a change taken back while the answer is out stays unsaved', async () => {
  let answer = () => {};
  const { user, api, backend } = await open();
  vi.mocked(api.writeRecords).mockImplementationOnce(
    (writes) => new Promise((resolve) => (answer = () => resolve(backend.writeRecords(writes)))),
  );
  await user.click(button(words.raiseTarget));
  await user.click(save());
  await user.click(button(words.lowerTarget));
  await act(async () => answer());
  expect(reads(words.weeklyTarget)).toBe('2 days');
  await user.click(save());
  expect(written(api)[1]![0]!.data).toMatchObject({ weekly_target: 2 });
});

test('a failed SAVE says so and keeps the draft', async () => {
  const { user } = await open({
    overrides: { writeRecords: () => Promise.reject(new ApiError(500, 'internal', 'failed')) },
  });
  await user.click(button(words.raiseTarget));
  await user.click(save());
  expect(screen.getByText(copy.saveFailed)).toBeInTheDocument();
  expect(reads(words.weeklyTarget)).toBe('3 days');
});

test('a SAVE with the server gone says it will save when back online, keeps the draft and saves when back (F08)', async () => {
  const page = await open();
  const { user, api, replica } = page;
  const gone = () => Promise.reject(new ApiError(0, 'offline', 'no answer'));
  vi.mocked(api.writeRecords).mockImplementationOnce(gone);
  api.changes = gone;
  await user.click(button(words.raiseTarget));
  await user.click(save());
  expect(screen.getByText(copy.saveOffline)).toBeInTheDocument();
  expect(reads(words.weeklyTarget)).toBe('3 days');
  expect(written(api)).toHaveLength(1);
  // Still gone: nothing is sent.
  await act(() => replica.refresh().catch(() => {}));
  expect(written(api)).toHaveLength(1);
  // Back: the draft is saved by itself.
  api.changes = page.backend.changes;
  await act(() => replica.refresh());
  await act(async () => {});
  expect(written(api)).toHaveLength(2);
  expect(written(api)[1]![0]!.data).toMatchObject({ weekly_target: 3 });
  expect(screen.queryByText(copy.saveOffline)).not.toBeInTheDocument();
  expect(screen.queryByText(copy.unsaved)).not.toBeInTheDocument();
});

test('what is changed while the answer is out stays unsaved', async () => {
  let answer = () => {};
  const { user, api, backend } = await open();
  vi.mocked(api.writeRecords).mockImplementationOnce(
    (writes) => new Promise((resolve) => (answer = () => resolve(backend.writeRecords(writes)))),
  );
  await user.click(button(words.raiseTarget));
  await user.click(save());
  await pick(user, alarm(), 'Pulse');
  await act(async () => answer());
  expect(alarm()).toHaveTextContent('Pulse');
  expect(reads(words.weeklyTarget)).toBe('3 days');
  await user.click(save());
  expect(written(api)[1]).toEqual([
    expect.objectContaining({ data: expect.objectContaining({ weekly_target: 3, rest_alarm: 'pulse' }) }),
  ]);
});

test('the play button plays the selected alarm', async () => {
  const audio = fakeAudio();
  vi.stubGlobal(
    'AudioContext',
    class {
      constructor() {
        return audio.context;
      }
    },
  );
  const { user, api } = await open();
  await pick(user, alarm(), 'Triple beep');
  expect(audio.voices()).toEqual([]);
  await user.click(button(words.playAlarm));
  expect(audio.voices().map((v) => [v.type, v.from])).toEqual([
    ['square', 0],
    ['square', 0.2],
    ['square', 0.4],
  ]);
  expect(written(api)).toEqual([]);
});

test('ALARM STOPS AFTER saves in the same record, beside the sound', async () => {
  const { user, api } = await open({ settings: { rest_alarm_stop_s: 30 } });
  expect(stop()).toHaveTextContent('30 s');
  await pick(user, stop(), '5 s');
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(save());
  expect(written(api)[0]).toEqual([
    expect.objectContaining({ data: expect.objectContaining({ rest_alarm: 'chime', rest_alarm_stop_s: 5 }) }),
  ]);
});

test('leaving with unsaved changes asks first', async () => {
  const { user } = await open();
  await pick(user, alarm(), 'Off');
  await user.click(screen.getByRole('link', { name: 'STATS' }));
  expect(screen.getByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
  expect(location.pathname).toBe('/settings');
});

test('pairing format', () => {
  expect(formatPairingCode('417902')).toBe('417 902');
  expect(formatCountdown(581_000)).toBe('9:41');
  expect(formatCountdown(580_001)).toBe('9:41');
  expect(formatCountdown(0)).toBe('0:00');
  expect(formatCountdown(-1)).toBe('0:00');
});
