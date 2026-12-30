import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import { ApiError, type ApiClient } from '../../../api/client';
import type { ExerciseSeriesReply, PulledRecord, StatsQuery } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppServicesProvider } from '../../context';
import { useRoute } from '../../router';
import { StatsPage } from './StatsPage';

const NOON_23_DEC = new Date(2026, 11, 23, 12, 0).getTime();

const named = (name: string) => seedRecords.find((r) => r.data.name === name)!;
const deadlifts = named('Deadlifts');
const squats = named('Front squats');
const SESSION = 'a'.repeat(32);

/** A session of Routine B, variant 2. */
const b2Session: PulledRecord = {
  id: SESSION,
  kind: 'session',
  changed_at_ms: 1,
  approx: false,
  writer: 'w',
  hidden: false,
  data: { routine_id: named('Routine B').id, variant: 2, started_at_ms: 1, day: '2026-11-20' },
  change_no: 1000,
};

type Point = ExerciseSeriesReply['points'][number];

const point = (day: string, weight_g: number, reps: number, extra: Partial<Point> = {}): Point => ({
  day,
  weight_g,
  reps,
  volume_g: weight_g * reps * 3,
  best: false,
  session_id: `s${day}`,
  ...extra,
});

const points: Record<string, Point[]> = {
  [deadlifts.id]: [
    point('2026-09-28', 52_500, 8),
    point('2026-11-20', 57_500, 7, { session_id: SESSION }),
    point('2026-12-21', 60_000, 8, { best: true }),
  ],
  [squats.id]: [point('2026-12-21', 45_000, 8)],
};

interface Setup {
  width?: number;
  path?: string;
  api?: Partial<ApiClient>;
  series?: Record<string, Point[]>;
  bucket?: 'session' | 'month';
  first?: string;
  now?: number;
}

function Routed() {
  const route = useRoute();
  return route.name === 'stats' ? <StatsPage range={route.range} /> : null;
}

async function open({
  width = 1280,
  path = '/stats',
  api: overrides = {},
  series = points,
  bucket = 'session',
  first = '2026-09-28',
  now = NOON_23_DEC,
}: Setup = {}) {
  setTestWidth(width);
  history.replaceState(null, '', path);
  const api = fakeApi({
    changes: () => Promise.resolve({ records: [...seedRecords, b2Session], next: 9999, more: false, db_id: 'd' }),
    trainingDays: ({ range }: StatsQuery) =>
      Promise.resolve({ range, target: 2, weeks: [{ start: first, count: 0, fulfilled: false, days: [] }] }),
    exerciseList: ({ range }: StatsQuery) =>
      Promise.resolve({
        range,
        exercises: [deadlifts, squats, named('Bench press')].map((exercise) => ({
          exercise_id: exercise.id,
          name: exercise.data.name as string,
          sessions: series[exercise.id]?.length ?? 0,
          last: null,
        })),
      }),
    exerciseSeries: (id: string, { range }: StatsQuery) =>
      Promise.resolve({
        exercise_id: id,
        name: seedRecords.find((r) => r.id === id)!.data.name as string,
        range,
        sessions: series[id]!.length,
        bucket,
        points: series[id]!,
      }),
    ...overrides,
  });
  const replica = new Replica(api);
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => now}>
        <ReplicaProvider replica={replica}>
          <Routed />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { api, replica, user: userEvent.setup() };
}

const card = (name: string) => screen.getByRole('button', { name: new RegExp(`^${name}`) });
const detail = () => screen.getByRole('region', { name: 'Deadlifts' });

test('the title, the range dates and a card for each exercise with sessions, in routine order', async () => {
  await open();
  expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent('STATS');
  expect(screen.getByText('5 Oct to 23 Dec 2026')).toBeInTheDocument();
  expect(screen.getByRole('radio', { name: '12W' })).toBeChecked();
  expect(card('Deadlifts')).toHaveTextContent('TOP SET60 KG × 8');
  expect(card('Deadlifts')).toHaveTextContent('CHANGE+7.5 KG');
  expect(card('Deadlifts')).toHaveTextContent('SESSIONS3');
  expect(card('Deadlifts')).toHaveAttribute('aria-pressed', 'false');
  expect(screen.queryByRole('button', { name: /^Bench press/ })).toBeNull();
  const cards = screen.getAllByRole('button', { pressed: false });
  expect(cards.map((button) => button.textContent!.slice(0, 5))).toEqual(['Front', 'Deadl']);
});

test('at phone width the page draws its own date line', async () => {
  await open({ width: 390 });
  expect(screen.getByText('5 Oct to 23 Dec 2026')).toBeInTheDocument();
  expect(screen.getByRole('radio', { name: '12W' })).toBeChecked();
});

test('changing the range asks every series again with the local date', async () => {
  const { api, user } = await open();
  expect(api.exerciseSeries).toHaveBeenCalledTimes(2);
  expect(api.exerciseSeries).toHaveBeenCalledWith(deadlifts.id, { range: '12w', today: '2026-12-23' });
  await user.click(screen.getByRole('radio', { name: '1Y' }));
  await act(async () => {});
  expect(location.search).toBe('?range=1y');
  expect(api.exerciseList).toHaveBeenLastCalledWith({ range: '1y', today: '2026-12-23' });
  expect(api.exerciseSeries).toHaveBeenCalledTimes(4);
  expect(api.exerciseSeries).toHaveBeenCalledWith(deadlifts.id, { range: '1y', today: '2026-12-23' });
  expect(api.exerciseSeries).toHaveBeenCalledWith(squats.id, { range: '1y', today: '2026-12-23' });
});

test('a card opens the large chart and closing it gives the card the focus back', async () => {
  const { user } = await open();
  await user.click(card('Deadlifts'));
  expect(card('Deadlifts')).toHaveAttribute('aria-pressed', 'true');
  expect(within(detail()).getByRole('heading', { level: 3 })).toHaveFocus();
  expect(detail()).toHaveTextContent('LATEST TOP SET60 KG × 8');
  expect(detail()).toHaveTextContent('CHANGE+7.5 KG');
  expect(detail()).toHaveTextContent('SESSIONS3');
  await user.click(screen.getByRole('button', { name: 'Close the large deadlifts chart' }));
  expect(screen.queryByRole('region', { name: 'Deadlifts' })).toBeNull();
  expect(card('Deadlifts')).toHaveFocus();
});

test('point detail names routine and variant', async () => {
  const { user } = await open();
  await user.click(card('Deadlifts'));
  const picked = within(detail()).getByRole('button', { name: /^20 Nov 2026/ });
  await user.click(picked);
  expect(picked).toHaveAttribute('aria-pressed', 'true');
  // jsdom's pointer has no place, so the hover says nothing: without it the picked point is shown.
  await user.unhover(picked);
  const tooltip = within(detail()).getByRole('tooltip');
  expect(tooltip).toHaveTextContent('Fri 20 Nov');
  expect(within(tooltip).getByText('57.5 KG × 7')).toBeInTheDocument();
  expect(within(tooltip).queryByText('×7')).toBeNull();
  expect(tooltip).toHaveTextContent('Routine B, variant B2');
});

test('the phone shows the picked point under the chart, its reps in the point name', async () => {
  const { user } = await open({ width: 390 });
  await user.click(card('Deadlifts'));
  const box = within(detail()).getByRole('status');
  expect(box).toBeEmptyDOMElement();
  await user.click(within(detail()).getByRole('button', { name: /^20 Nov 2026, 57.5 KG × 7, Routine B, variant B2$/ }));
  expect(box).toHaveTextContent('FRI 20 NOV');
  expect(box).toHaveTextContent('57.5 KG × 7');
  expect(box).toHaveTextContent('Routine B, variant B2');
  expect(within(detail()).queryByRole('tooltip')).toBeNull();
});

test('the metric switch draws volume', async () => {
  const { user } = await open();
  await user.click(card('Deadlifts'));
  const metric = within(detail()).getByRole('radiogroup', { name: 'Metric for deadlifts' });
  await user.click(within(metric).getByRole('radio', { name: 'VOLUME' }));
  expect(within(detail()).getByRole('button', { name: /^20 Nov 2026, 1207.5 KG/ })).toBeInTheDocument();
});

test('a range over two years labels January with the year', async () => {
  const { user } = await open({
    path: '/stats?range=all',
    first: '2025-11-03',
    series: { [deadlifts.id]: [point('2025-11-03', 40_000, 8), point('2026-12-21', 60_000, 8)] },
  });
  await user.click(card('Deadlifts'));
  expect(screen.getByText('3 Nov 2025 to 23 Dec 2026')).toBeInTheDocument();
  expect(within(detail()).getByText('2026')).toBeInTheDocument();
  expect(
    within(detail()).getByRole('group', { name: /top set per session from 3 Nov 2025 to 23 Dec 2026/ }),
  ).toBeInTheDocument();
});

test('the charts end today, as the range says: no year of the rest of this week (walk F12)', async () => {
  const { user } = await open({
    path: '/stats?range=4w',
    now: NOON_23_DEC + 7 * 864e5,
    series: { [deadlifts.id]: [point('2026-12-07', 40_000, 8), point('2026-12-28', 60_000, 8)] },
  });
  expect(screen.getByText('7 Dec to 30 Dec 2026')).toBeInTheDocument();
  await user.click(card('Deadlifts'));
  // Wednesday 30 Dec: the week runs to Sunday 3 Jan 2027, which the axis no longer reaches.
  const texts = [...detail().querySelectorAll('svg text')].map((t) => t.textContent);
  // No month starts inside it: its weeks name the axis.
  expect(texts).toEqual(expect.arrayContaining(['7 DEC', '14', '21', '28']));
  expect(texts).not.toContain('2027');
  expect(texts).not.toContain('JAN');
});

test('a month point says it stands for the month', async () => {
  const { user } = await open({
    width: 390,
    path: '/stats?range=all',
    bucket: 'month',
    series: { [deadlifts.id]: [point('2026-12-01', 60_000, 8, { session_id: null })] },
  });
  await user.click(card('Deadlifts'));
  await user.click(within(detail()).getByRole('button', { name: /^DEC 2026, 60 KG × 8, Best set of the month$/ }));
  const box = within(detail()).getByRole('status');
  expect(box).toHaveTextContent('DEC 2026');
  expect(box).toHaveTextContent('Best set of the month');
});

test('month points carry no reps over them, and the chart is named per month', async () => {
  const { user } = await open({
    path: '/stats?range=all',
    bucket: 'month',
    series: { [deadlifts.id]: [point('2026-12-01', 60_000, 8, { session_id: null })] },
  });
  await user.click(card('Deadlifts'));
  const chart = within(detail()).getByRole('group', { name: /top set per month/ });
  expect(chart.querySelector('svg')).not.toHaveTextContent('×8');
  await user.click(within(detail()).getByRole('radio', { name: 'VOLUME' }));
  expect(within(detail()).getByRole('group', { name: /volume per month/ })).toBeInTheDocument();
});

test('an exercise that leaves the range stays closed when it comes back', async () => {
  const { user } = await open({
    api: {
      exerciseList: ({ range }: StatsQuery) =>
        Promise.resolve({
          range,
          exercises: [
            { exercise_id: deadlifts.id, name: 'Deadlifts', sessions: range === '4w' ? 0 : 3, last: null },
          ],
        }),
    },
  });
  await user.click(card('Deadlifts'));
  await user.click(screen.getByRole('radio', { name: '4W' }));
  await act(async () => {});
  await user.click(screen.getByRole('radio', { name: '12W' }));
  await act(async () => {});
  expect(card('Deadlifts')).toHaveAttribute('aria-pressed', 'false');
  expect(screen.queryByRole('region', { name: 'Deadlifts' })).toBeNull();
});

test("a change pulled reads again, a failed read shows the replica's own numbers, RETRY asks once more", async () => {
  let fail = false;
  const list = vi.fn(({ range }: StatsQuery) =>
    fail
      ? Promise.reject(new ApiError(500, 'internal', 'x'))
      : Promise.resolve({
          range,
          exercises: [{ exercise_id: deadlifts.id, name: 'Deadlifts', sessions: 3, last: null }],
        }),
  );
  // Each pull brings Deadlifts changed once more.
  let changeNo = 9999;
  const changes = (since: number) =>
    Promise.resolve({
      records: since === 0 ? [...seedRecords, b2Session] : [{ ...deadlifts, change_no: ++changeNo }],
      next: changeNo,
      more: false,
      db_id: 'd',
    });
  const { user, replica } = await open({ api: { exerciseList: list, changes } });
  await act(() => replica.refresh());
  expect(list).toHaveBeenCalledTimes(2);
  fail = true;
  await act(() => replica.refresh());
  // The replica holds no set: its own stats have no session in the range.
  expect(screen.getByText('No sessions in this range')).toBeInTheDocument();
  fail = false;
  await user.click(screen.getByRole('button', { name: 'RETRY' }));
  await act(async () => {});
  expect(list).toHaveBeenCalledTimes(4);
  expect(screen.queryByRole('button', { name: 'RETRY' })).toBeNull();
});

test('offline, every part of the page comes from the replica (F04)', async () => {
  const gone = () => Promise.reject(new ApiError(0, 'offline', 'no'));
  const set = (no: number, day: string, weight_g: number, reps: number): PulledRecord => ({
    ...b2Session,
    id: String(no).padStart(32, '0'),
    kind: 'set',
    data: { session_id: SESSION, exercise_id: deadlifts.id, set_no: no, weight_g, reps, logged_at_ms: Date.parse(day) + no },
    change_no: 1000 + no,
  });
  await open({
    api: {
      changes: () =>
        Promise.resolve({
          records: [...seedRecords, b2Session, set(1, '2026-11-20', 57_500, 7), set(2, '2026-11-20', 60_000, 5)],
          next: 9999,
          more: false,
          db_id: 'd',
        }),
      trainingDays: gone,
      muscleGroups: gone,
      exerciseList: gone,
      exerciseSeries: gone,
    },
  });
  expect(card('Deadlifts')).toHaveTextContent('TOP SET60 KG × 5');
  expect(card('Deadlifts')).toHaveTextContent('SESSIONS1');
  expect(screen.getByRole('table', { name: 'SESSIONS' })).toHaveTextContent('Fri 20 Nov');
  expect(screen.getByRole('region', { name: /CONSISTENCY/i })).toBeInTheDocument();
});

test('offline, the stats are not asked again on every probe, and again once the server answers (review M7)', async () => {
  const gone = () => Promise.reject(new ApiError(0, 'offline', 'no'));
  const trainingDays = vi.fn(gone);
  const { api, replica } = await open({ api: { trainingDays } });
  expect(trainingDays).toHaveBeenCalledTimes(1);
  const changes = api.changes;
  api.changes = gone;
  for (let probe = 0; probe < 5; probe++) await act(() => replica.refresh().catch(() => {}));
  expect(replica.offline()).toBe(true);
  expect(trainingDays).toHaveBeenCalledTimes(1);
  api.changes = changes;
  await act(() => replica.refresh());
  expect(trainingDays).toHaveBeenCalledTimes(2);
});

test('no sessions in the range', async () => {
  await open({ series: {} });
  expect(screen.getByText('No sessions in this range')).toBeInTheDocument();
});

test('a failed stats read offers RETRY', async () => {
  await open({ api: { exerciseList: () => Promise.reject(new ApiError(500, 'internal', 'x')) } });
  expect(screen.getByRole('button', { name: 'RETRY' })).toBeInTheDocument();
});

// 1Y's replies are ALL's, which begin at the first training day: the range does not.
test('a year with a short history still spans its 52 weeks', async () => {
  await open({ path: '/stats?range=1y', first: '2026-09-28' });
  expect(screen.getByText('29 Dec 2025 to 23 Dec 2026')).toBeInTheDocument();
});

test('an exchange that changed nothing asks the server for nothing', async () => {
  const { api, replica } = await open({
    api: {
      changes: (since: number) =>
        Promise.resolve({ records: since === 0 ? [...seedRecords, b2Session] : [], next: 9999, more: false, db_id: 'd' }),
    },
  });
  await act(() => replica.refresh());
  expect(api.exerciseSeries).toHaveBeenCalledTimes(2);
});
