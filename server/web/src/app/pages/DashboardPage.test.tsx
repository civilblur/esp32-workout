import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../test/fakeApi';
import { setTestWidth } from '../../../test/setup';
import { seedRecords } from '../../../test/snapshot';
import { ApiError, type ApiClient } from '../../api/client';
import type { PulledRecord, TrainingDaysReply } from '../../api/types';
import { SbProvider } from '../../ds';
import type { MuscleGroup } from '../../model/records';
import { Replica } from '../../model/replica';
import { ReplicaProvider } from '../../model/ReplicaProvider';
import { AppServicesProvider } from '../context';
import { copy } from '../copy';
import { ServerBanner } from '../ServerBanner';
import { DashboardPage, reasonText } from './DashboardPage';

const NOON_23_DEC = new Date(2026, 11, 23, 12, 0).getTime();

const seedOf = (kind: string, name: string) => seedRecords.find((r) => r.kind === kind && r.data.name === name)!;

/** One session of Routine A, variant 1, on 2026-12-21, with one set. */
function session21Dec(): PulledRecord[] {
  const at = new Date(2026, 11, 21, 18, 0).getTime();
  const record = (n: number, kind: string, data: Record<string, unknown>): PulledRecord => ({
    id: String(n).padStart(32, '0'),
    kind,
    changed_at_ms: at,
    approx: false,
    writer: 'w',
    hidden: false,
    data,
    change_no: 1000 + n,
  });
  const routine = seedOf('routine', 'Routine A');
  const items = routine.data.items as { exercise_id?: string }[];
  return [
    record(1, 'session', { routine_id: routine.id, variant: 1, started_at_ms: at, day: '2026-12-21' }),
    record(2, 'set', {
      session_id: '1'.padStart(32, '0'),
      exercise_id: items.find((item) => item.exercise_id)!.exercise_id,
      set_no: 1,
      weight_g: 10_000,
      reps: 10,
      logged_at_ms: at,
    }),
  ];
}

type Week = TrainingDaysReply['weeks'][number];

const week = (start: string, days: string[] = [], target = 2): Week => ({
  start,
  count: days.length,
  fulfilled: days.length >= target,
  days,
});

const reply = (...weeks: Week[]): TrainingDaysReply => ({ range: 'all', target: 2, weeks });

/** Every Monday from 22 Dec 2025 (a week of ISO 2025) to `last`, each fulfilled. */
function allFulfilled(last: string): TrainingDaysReply {
  const weeks: Week[] = [];
  for (let at = Date.UTC(2025, 11, 22); ; at += 7 * 86_400_000) {
    const start = new Date(at).toISOString().slice(0, 10);
    weeks.push({ start, count: 2, fulfilled: true, days: [start] });
    if (start >= last) return reply(...weeks);
  }
}

interface Setup {
  records?: PulledRecord[];
  now?: number;
  width?: number;
  api?: Partial<ApiClient>;
}

async function open({ records = seedRecords, now = NOON_23_DEC, width = 1280, api: overrides = {} }: Setup = {}) {
  setTestWidth(width);
  const api = fakeApi({
    changes: () => Promise.resolve({ records, next: 9999, more: false, db_id: 'd' }),
    trainingDays: () => Promise.resolve(reply(week('2026-12-21', ['2026-12-21']))),
    ...overrides,
  });
  const replica = new Replica(api);
  await replica.load().catch(() => {});
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => now}>
        <ReplicaProvider replica={replica}>
          <DashboardPage />
          <ServerBanner />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { api, replica, user: userEvent.setup() };
}

/** The column or section whose label is `name`. */
const block = (name: string) => screen.getByRole('region', { name });

test('the mockup numbers', async () => {
  await open({ records: [...seedRecords, ...session21Dec()] });
  expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent('DASHBOARD');
  expect(block('THIS WEEK')).toHaveTextContent('1 / 2');
  expect(block('THIS WEEK')).toHaveTextContent('1 more training day by Sunday');
  expect(within(block('NEXT')).getByText('Routine B')).toBeInTheDocument();
  expect(within(block('NEXT')).getByText('B1')).toBeInTheDocument();
  expect(block('NEXT')).toHaveTextContent('Next in rotation');
  expect(block('LAST SESSION')).toHaveTextContent('2 DAYS AGO');
  expect(block('LAST SESSION')).toHaveTextContent('Routine A · A1');
});

test('the next routine shows the muscles of its next session, front and back', async () => {
  await open({ records: [...seedRecords, ...session21Dec()] });
  const icon = within(block('NEXT')).getByRole('img');
  // Primary groups first, each once; a group that is primary anywhere is not listed again.
  const next = seedOf('routine', 'Routine B').data as {
    items: { exercise_id?: string }[];
    variants: { exercise_id: string }[][];
  };
  // The session's order: the variant sits where the variant block is.
  const listed = next.items.flatMap((item) => (item.exercise_id ? [item] : next.variants[0]!));
  const trained = listed.flatMap((item) => {
    const exercise = seedRecords.find((r) => r.id === item.exercise_id)?.data;
    return exercise ? [exercise as { primary: MuscleGroup; secondary: MuscleGroup[] }] : [];
  });
  const primary = [...new Set(trained.map((e) => e.primary))];
  const all = [...new Set([...primary, ...trained.flatMap((e) => e.secondary)])];
  expect(icon).toHaveAccessibleName(`Trains ${all.map((group) => copy.groups[group]).join(', ')}`);
  const svgs = [...icon.querySelectorAll('svg')];
  expect(svgs.map((svg) => svg.getAttribute('data-view'))).toEqual(['front', 'back']);
  // WebDashboard draws size 72, which its component turns into figures of 0.6 of that.
  expect(svgs.map((svg) => svg.getAttribute('height'))).toEqual(['43', '43']);
  const solid = [...icon.querySelectorAll<SVGPathElement>('path')].filter(
    (path) => path.style.fill !== 'none' && path.style.fillOpacity === '',
  );
  expect(new Set(solid.map((path) => path.dataset.region))).toEqual(new Set(primary));
});

test('an empty database', async () => {
  await open({ api: { trainingDays: () => Promise.resolve(reply(week('2026-12-21'))) } });
  expect(block('LAST SESSION')).toHaveTextContent('No session yet');
  expect(within(block('NEXT')).getByText('Routine A')).toBeInTheDocument();
  expect(within(block('NEXT')).getByText('A1')).toBeInTheDocument();
  expect(block('NEXT')).toHaveTextContent('Next in rotation');
  expect(block('THIS WEEK')).toHaveTextContent('0 / 2');
  expect(block('THIS WEEK')).toHaveTextContent('2 more training days by Sunday');
});

test('no routine at all', async () => {
  await open({ records: [] });
  expect(block('NEXT')).toHaveTextContent('No routines yet');
  expect(within(block('NEXT')).queryByRole('img')).not.toBeInTheDocument();
});

test('the target met, and a session today or yesterday', async () => {
  const records = [...seedRecords, ...session21Dec()];
  const met = () => Promise.resolve(reply(week('2026-12-21', ['2026-12-21', '2026-12-22'])));
  await open({ records, now: new Date(2026, 11, 22, 12, 0).getTime(), api: { trainingDays: met } });
  expect(block('THIS WEEK')).toHaveTextContent('Target met this week');
  expect(block('LAST SESSION')).toHaveTextContent('1 DAY AGO');
});

test('a session today', async () => {
  await open({ records: [...seedRecords, ...session21Dec()], now: new Date(2026, 11, 21, 20, 0).getTime() });
  expect(block('LAST SESSION')).toHaveTextContent('TODAY');
  expect(block('LAST SESSION')).not.toHaveTextContent('AGO');
});

test('the reasons read as on the device', () => {
  expect(reasonText({ kind: 'next_in_rotation' })).toBe('Next in rotation');
  expect(reasonText({ kind: 'next_in_rotation_add_core' })).toBe('Next in rotation, add core');
  expect(reasonText({ kind: 'rested', groups: ['core'], days: 3 })).toBe('Abs / core rested 3 days');
  expect(reasonText({ kind: 'rested', groups: ['chest', 'back'], days: 4 })).toBe('Chest and Back rested 4 days');
  expect(reasonText({ kind: 'not_done_yet' })).toBe('Not done yet');
  expect(reasonText({ kind: 'core_due' })).toBe('Core due');
  expect(reasonText({ kind: 'none' })).toBeNull();
});

test('stats_queries_send_the_local_date', async () => {
  const { api } = await open({ now: Date.UTC(2026, 11, 27, 23, 30) });
  expect(api.trainingDays).toHaveBeenCalledWith({ range: 'all', today: '2026-12-28' });
});

test.each([
  ['28 Dec 2026', new Date(2026, 11, 28, 12, 0), '2026-12-28'],
  ['1 Jan 2027', new Date(2027, 0, 1, 12, 0), '2026-12-28'],
])('on %s the year is still 2026, with 52 weeks behind it', async (_, date, last) => {
  await open({ now: date.getTime(), api: { trainingDays: () => Promise.resolve(allFulfilled(last)) } });
  expect(block('TRAINING DAYS')).toHaveTextContent('FULFILLED WEEKS THIS YEAR52 of 52');
});

const squares = (start: string, state: string) =>
  document.querySelectorAll(`[data-week="${start}"] rect[data-state="${state}"]`).length;

test('the map: a year of weeks when wide, the empty ones too, the future blank', async () => {
  await open();
  const map = block('TRAINING DAYS');
  const label = within(map).getByRole('group').getAttribute('aria-label');
  const shown = map.querySelectorAll('[data-week]').length;
  expect(shown).toBeGreaterThan(16);
  expect(label).toBe(`Training days, last ${shown} weeks by month, Monday first.`);
  // The table behind the map holds every week given.
  expect(within(map).getAllByRole('row')).toHaveLength(52 + 1);
  // Wednesday: Monday trained, two more days so far, the rest to come.
  expect(squares('2026-12-21', 'current')).toBe(1);
  expect(squares('2026-12-21', 'empty')).toBe(2);
  expect(squares('2026-12-14', 'empty')).toBe(7);
});

test('the map on a phone is given 16 weeks', async () => {
  await open({ width: 390 });
  expect(within(block('TRAINING DAYS')).getAllByRole('row')).toHaveLength(16 + 1);
});

test.each([
  ['offline', new ApiError(0, 'offline', 'no')],
  ['busy', new ApiError(503, 'busy', 'no')],
])('%s stats: the rest of the page stays, one notice, and RETRY asks again', async (_, error) => {
  const trainingDays = vi
    .fn<ApiClient['trainingDays']>()
    .mockRejectedValueOnce(error)
    .mockResolvedValue(reply(week('2026-12-21', ['2026-12-21'])));
  const { user } = await open({ api: { trainingDays } });
  expect(within(block('NEXT')).getByText('Routine A')).toBeInTheDocument();
  expect(screen.getByRole('alert')).toHaveTextContent(copy.banner.offline);
  await user.click(screen.getByRole('button', { name: copy.banner.retry }));
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
  expect(block('THIS WEEK')).toHaveTextContent('1 / 2');
});

test('the server gone: the banner alone says so', async () => {
  const gone = new ApiError(0, 'offline', 'no');
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce({ records: seedRecords, next: 9999, more: false, db_id: 'd' })
    .mockRejectedValue(gone);
  const { replica } = await open({ api: { changes, trainingDays: () => Promise.reject(gone) } });
  await act(() => replica.refresh().catch(() => {}));
  expect(screen.getAllByRole('alert')).toHaveLength(1);
});

test('the numbers are asked again with each refresh, and a failed one keeps them', async () => {
  const trainingDays = vi
    .fn<ApiClient['trainingDays']>()
    .mockResolvedValueOnce(reply(week('2026-12-21', ['2026-12-21'])))
    .mockResolvedValueOnce(reply(week('2026-12-21', ['2026-12-21', '2026-12-22'])))
    .mockRejectedValue(new ApiError(503, 'busy', 'no'));
  const { replica } = await open({ api: { trainingDays } });
  await act(() => replica.refresh());
  expect(block('THIS WEEK')).toHaveTextContent('2 / 2');
  await act(() => replica.refresh());
  expect(block('THIS WEEK')).toHaveTextContent('2 / 2');
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});
