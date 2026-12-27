import { act, cleanup, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import { ApiError, type ApiClient } from '../../../api/client';
import type { PulledRecord, StatsQuery, WebWrite } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppServicesProvider } from '../../context';
import { StatsPage } from './StatsPage';

const NOON_23_DEC = new Date(2026, 11, 23, 12, 0).getTime();
const named = (name: string) => seedRecords.find((r) => r.data.name === name)!;

const record = (id: string, kind: string, data: Record<string, unknown>, change_no: number): PulledRecord => ({
  id,
  kind,
  data,
  change_no,
  changed_at_ms: 1,
  approx: false,
  writer: 'w',
  hidden: false,
});

/** `n` sessions, one a day back from 22 Dec, the newest first; each with two sets. */
const sessions = (n: number): PulledRecord[] =>
  Array.from({ length: n }, (_, i) => {
    const day = new Date(Date.UTC(2026, 11, 22 - i)).toISOString().slice(0, 10);
    return [
      // A key the web does not know: hiding must send it back.
      record(`s${i}`, 'session', { day, routine_id: named('Routine B').id, variant: 2, mood: 'ok' }, 1000 + 3 * i),
      ...[0, 1].map((set) =>
        record(
          `s${i}-${set}`,
          'set',
          {
            session_id: `s${i}`,
            exercise_id: named('Deadlifts').id,
            weight_g: 60_000,
            reps: 8,
            logged_at_ms: set * 600_000,
          },
          1001 + 3 * i + set,
        ),
      ),
    ];
  }).flat();

interface Setup {
  width?: number;
  records?: PulledRecord[];
  api?: Partial<ApiClient>;
  range?: StatsQuery['range'];
}

async function open({ width = 1280, records = sessions(1), api: overrides = {}, range = '12w' }: Setup = {}) {
  setTestWidth(width);
  history.replaceState(null, '', '/stats');
  const all = [...seedRecords, ...records];
  let changeNo = 5000;
  const api = fakeApi({
    changes: () => Promise.resolve({ records: all, next: 4000, more: false, db_id: 'd' }),
    writeRecords: (writes: WebWrite[]) =>
      Promise.resolve({
        records: writes.map(({ id, kind, hidden, data }) => ({
          id,
          kind,
          hidden,
          data,
          change_no: ++changeNo,
          changed_at_ms: changeNo,
          approx: false,
          writer: 'web',
        })),
        db_id: 'd',
      }),
    trainingDays: ({ range }: StatsQuery) =>
      Promise.resolve({
        range,
        target: 2,
        weeks: [
          {
            start: '2026-12-07',
            count: 2,
            fulfilled: true,
            days: ['2026-12-07', '2026-12-09'],
          },
          { start: '2026-12-14', count: 0, fulfilled: false, days: [] },
          { start: '2026-12-21', count: 1, fulfilled: false, days: ['2026-12-22'] },
        ],
      }),
    muscleGroups: ({ range }: StatsQuery) =>
      Promise.resolve({
        range,
        weeks: [
          { start: '2026-12-07', groups: { back: { main: 3, helping: 0, volume_g: 100_000 } } },
          { start: '2026-12-14', groups: { back: { main: 6, helping: 2, volume_g: 400_000 } } },
          { start: '2026-12-21', groups: {} },
        ],
      }),
    ...overrides,
  });
  const replica = new Replica(api);
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => NOON_23_DEC}>
        <ReplicaProvider replica={replica}>
          <StatsPage range={range} />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { api, replica, user: userEvent.setup() };
}

const section = (name: string) => screen.getByRole('region', { name });
const chart = (name: RegExp) => within(section('MUSCLE GROUPS')).getByRole('group', { name });

test('muscle groups: a named chart for each group and all of them, with last week and average', async () => {
  await open();
  const card = section('MUSCLE GROUPS');
  expect(card).toHaveTextContent('MAIN SETS');
  expect(card).toHaveTextContent('HELPING SETS, NOT COUNTED');
  expect(card).toHaveTextContent('SETS PER WEEK');
  expect(within(card).getAllByRole('group', { name: /main sets in week 51/ })).toHaveLength(13);
  expect(chart(/^Back: 6 main sets in week 51, average 0.8 a week$/)).toBeInTheDocument();
  expect(chart(/^ALL GROUPS: 6 main sets/)).toBeInTheDocument();
  expect(chart(/^Abs \/ core: 0 main sets/)).toBeInTheDocument();
  expect(within(card).getByText('Back')).toBeInTheDocument();
  // jsdom gives the bars no width: the chart's table says what they show.
  const table = within(card).getByRole('table', { name: /^Back:/ });
  expect(within(table).getByRole('row', { name: 'W51 6 2 highlighted' })).toBeInTheDocument();
});

test('the muscle metric switches to volume', async () => {
  const { user } = await open();
  const metric = within(section('MUSCLE GROUPS')).getByRole('radiogroup', { name: 'METRIC' });
  await user.click(within(metric).getByRole('radio', { name: 'Volume' }));
  expect(chart(/^Back: 400 kg in week 51, average 42 kg a week$/)).toBeInTheDocument();
  expect(section('MUSCLE GROUPS')).toHaveTextContent('KG PER WEEK');
  expect(section('MUSCLE GROUPS')).not.toHaveTextContent('HELPING SETS');
});

test('consistency: the heat map and its numbers', async () => {
  await open();
  const card = section('CONSISTENCY');
  expect(card).toHaveTextContent('TRAINED');
  expect(card).toHaveTextContent('THIS WEEK');
  expect(card).toHaveTextContent('FULFILLED WEEKS1 OF 12Target 2 days a week');
  expect(card).toHaveTextContent('TRAINING DAYS3');
  expect(card).toHaveTextContent('SESSIONS1');
  expect(
    within(card).getByRole('group', {
      name: 'Training days from 28 Sep to 23 Dec by month, Monday first: 1 of 12 weeks fulfilled',
    }),
  ).toBeInTheDocument();
});

test('Stats HIDE goes through the outbox, and UNHIDE', async () => {
  const { api, user } = await open();
  const card = section('SESSIONS');
  const stored = { day: '2026-12-22', routine_id: named('Routine B').id, variant: 2, mood: 'ok' };
  await user.click(within(card).getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  expect(api.writeRecords).toHaveBeenLastCalledWith([
    { id: 's0', kind: 'session', hidden: true, data: stored, base_change_no: 1000 },
  ]);
  expect(within(card).getByRole('row', { name: /Tue 22 Dec/ })).toHaveTextContent('HIDDEN');
  // It drops out of the count and stays listed.
  expect(section('CONSISTENCY')).toHaveTextContent('SESSIONS0');
  const unhide = within(card).getByRole('button', { name: 'Unhide the session of Tue 22 Dec' });
  expect(unhide).toHaveTextContent('UNHIDE');
  await user.click(unhide);
  expect(api.writeRecords).toHaveBeenLastCalledWith([
    { id: 's0', kind: 'session', hidden: false, data: stored, base_change_no: 5001 },
  ]);
  expect(card).not.toHaveTextContent('HIDDEN');
  expect(section('CONSISTENCY')).toHaveTextContent('SESSIONS1');
});

test('a hide the server does not take stays shown as hidden and waits', async () => {
  const { user, replica } = await open({
    api: { writeRecords: () => Promise.reject(new ApiError(0, 'offline', 'x')) },
  });
  const card = section('SESSIONS');
  await user.click(within(card).getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  expect(card).toHaveTextContent('HIDDEN');
  expect(await replica.store.outbox()).toEqual([expect.objectContaining({ id: 's0', kind: 'session', hidden: true })]);
});

test('a hide the browser cannot store changes nothing', async () => {
  const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
  const { user, replica, api } = await open();
  vi.spyOn(replica.store, 'mergePending').mockRejectedValue(new Error('closed'));
  const card = section('SESSIONS');
  await user.click(within(card).getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  expect(card).not.toHaveTextContent('HIDDEN');
  expect(api.writeRecords).not.toHaveBeenCalled();
  expect(warn).toHaveBeenCalled();
  warn.mockRestore();
});

test('the log shows 10 rows, then 10 more', async () => {
  const { user } = await open({ records: sessions(12) });
  const card = section('SESSIONS');
  const rows = () => within(card).getAllByRole('button', { name: /^Hide the session/ });
  expect(rows()).toHaveLength(10);
  await user.click(within(card).getByRole('button', { name: 'SHOW 10 MORE' }));
  expect(rows()).toHaveLength(12);
  expect(within(card).queryByRole('button', { name: 'SHOW 10 MORE' })).toBeNull();
});

// The reply's first week comes from the counted days, so a hidden session can be older than it.
test('the log of ALL reaches back past the first week, a fixed range does not', async () => {
  const old = sessions(1).map((r) => (r.kind === 'session' ? { ...r, hidden: true, data: { day: '2026-01-05' } } : r));
  const unhide = { name: 'Unhide the session of Mon 5 Jan' };
  await open({ records: old, range: 'all' });
  expect(within(section('SESSIONS')).getByRole('button', unhide)).toBeInTheDocument();
  cleanup();
  await open({ records: old, range: '12w' });
  expect(within(section('SESSIONS')).queryByRole('button', unhide)).toBeNull();
});

test('at phone width the log stacks, the routine beside the date', async () => {
  await open({ width: 390 });
  const row = within(section('SESSIONS')).getByRole('listitem');
  expect(row).toHaveTextContent('Tue 22 DecRoutine B · B2');
  expect(row).toHaveTextContent('SETS2');
  expect(row).toHaveTextContent('DURATION10 min');
  expect(within(row).getByRole('button', { name: 'Hide the session of Tue 22 Dec' })).toBeInTheDocument();
});

test('the hidden badge of a phone row follows its duration', async () => {
  const { user } = await open({ width: 390 });
  await user.click(screen.getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  expect(within(section('SESSIONS')).getByRole('listitem')).toHaveTextContent('DURATION10 minHIDDEN');
});

test('a hide asks the server stats again', async () => {
  const { api, user } = await open();
  expect(api.muscleGroups).toHaveBeenCalledTimes(1);
  await user.click(screen.getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  await act(async () => {});
  expect(api.muscleGroups).toHaveBeenCalledTimes(2);
  expect(api.trainingDays).toHaveBeenCalledTimes(2);
});

test('a hidden session that a later set brought back reads as shown, and HIDE hides it again', async () => {
  const revived = sessions(1).map((r) =>
    r.kind === 'session' ? { ...r, hidden: true, changed_at_ms: 2 } : { ...r, changed_at_ms: 3 },
  );
  const { api, user } = await open({ records: revived, api: { writeRecords: vi.fn(() => new Promise<never>(() => {})) } });
  expect(section('SESSIONS')).not.toHaveTextContent('HIDDEN');
  await user.click(screen.getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  expect(api.writeRecords).toHaveBeenLastCalledWith([expect.objectContaining({ id: 's0', hidden: true })]);
  expect(section('SESSIONS')).toHaveTextContent('HIDDEN');
});

// The N complete weeks of a range are one more than the server's reply for it holds.
test.each([
  ['4w', '12w', 4],
  ['12w', '6m', 12],
  ['6m', '1y', 26],
  ['1y', 'all', 52],
  ['all', 'all', 2],
] as const)('%s asks the weeks and groups of %s', async (range, asked, count) => {
  const { api } = await open({ range });
  expect(api.muscleGroups).toHaveBeenCalledWith({ range: asked, today: '2026-12-23' });
  expect(api.trainingDays).toHaveBeenCalledWith({ range: asked, today: '2026-12-23' });
  expect(api.exerciseList).toHaveBeenCalledWith({ range, today: '2026-12-23' });
  expect(section('CONSISTENCY')).toHaveTextContent(`OF ${count}`);
});

test('ALL with only this week says there is no complete week to draw', async () => {
  const thisWeek = { start: '2026-12-21', groups: {} };
  await open({ range: 'all', api: { muscleGroups: () => Promise.resolve({ range: 'all', weeks: [thisWeek] }) } });
  const card = section('MUSCLE GROUPS');
  expect(card).toHaveTextContent('No sessions in this range');
  expect(within(card).queryByRole('group')).toBeNull();
});

test.each([900, 1280])('at %i px the two muscle lists wrap to one column when narrow', async (width) => {
  await open({ width });
  const lists = within(section('MUSCLE GROUPS')).getByTestId('muscle-lists');
  expect(lists).toHaveClass('grid-cols-[repeat(auto-fit,minmax(min(26rem,100%),1fr))]');
  expect(lists.children).toHaveLength(2);
});

test('the numbers wrap below the map rather than squeeze its weeks', async () => {
  await open({ width: 900 });
  const map = within(section('CONSISTENCY')).getByTestId('consistency-map');
  // 13 weeks in 4 months (Sep 1, Oct 4, Nov 5, Dec 3): 32 + 32 + 60 + 76 + 44 + 3 × 24.
  expect(map).toHaveStyle({ width: '316px' });
  expect(map).toHaveClass('max-w-full', 'min-w-0');
  expect(map.parentElement).toHaveClass('flex', 'flex-wrap');
});

// A session logged with no signal: nothing of it is at the server when it is hidden.
test('a hide over sets still waiting reads as hidden', async () => {
  const { user, replica } = await open({ api: { writeRecords: () => new Promise<never>(() => {}) } });
  const session = { day: '2026-12-21', routine_id: named('Routine B').id, variant: 1 };
  const set = { session_id: 'new', exercise_id: named('Deadlifts').id, weight_g: 60_000, reps: 8, logged_at_ms: 2000 };
  await replica.store.mergePending([{ id: 'new', kind: 'session', patch: session }], 1000);
  await replica.store.mergePending([{ id: 'new-0', kind: 'set', patch: set }], 2000);
  // The page's outbox reads the store again after its own write, so both show.
  await user.click(screen.getByRole('button', { name: 'Hide the session of Tue 22 Dec' }));
  await user.click(await screen.findByRole('button', { name: 'Hide the session of Mon 21 Dec' }));
  const row = within(section('SESSIONS')).getByRole('row', { name: /Mon 21 Dec/ });
  expect(row).toHaveTextContent('HIDDEN');
});
