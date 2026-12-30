import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../test/fakeApi';
import { setTestWidth } from '../../../test/setup';
import { seedRecords } from '../../../test/snapshot';
import { ApiError, type ApiClient } from '../../api/client';
import type { PulledRecord, TrainingDaysReply } from '../../api/types';
import { SbProvider } from '../../ds';
import { memoryStore, type LocalStore } from '../../model/localStore';
import { Replica } from '../../model/replica';
import { ReplicaProvider } from '../../model/ReplicaProvider';
import { AppServicesProvider } from '../context';
import { copy } from '../copy';
import { ServerBanner } from '../ServerBanner';
import { DashboardPage, reasonText } from './DashboardPage';

const words = copy.dashboard;
const NOON_23_DEC = new Date(2026, 11, 23, 12, 0).getTime();

const seedOf = (kind: string, name: string) => seedRecords.find((r) => r.kind === kind && r.data.name === name)!;

/**
 * One session of the routine (Routine A without one), variant 1, at `at`, with `sets` sets a minute apart, the last at
 * `at`; its records are numbered from `n`.
 */
function sessionAt(at: number, { routine = 'Routine A', sets = 1, n = 1 } = {}): PulledRecord[] {
  const record = (no: number, kind: string, data: Record<string, unknown>): PulledRecord => ({
    id: String(no).padStart(32, '0'),
    kind,
    changed_at_ms: at,
    approx: false,
    writer: 'w',
    hidden: false,
    data,
    change_no: 1000 + no,
  });
  const found = seedOf('routine', routine);
  const items = found.data.items as { exercise_id?: string }[];
  const exercise = items.find((item) => item.exercise_id)!.exercise_id;
  const day = new Date(at);
  const local = `${day.getFullYear()}-${String(day.getMonth() + 1).padStart(2, '0')}-${String(day.getDate()).padStart(2, '0')}`;
  return [
    record(n, 'session', { routine_id: found.id, variant: 1, started_at_ms: at - (sets - 1) * 60_000, day: local }),
    ...Array.from({ length: sets }, (_, k) =>
      record(n + 1 + k, 'set', {
        session_id: String(n).padStart(32, '0'),
        exercise_id: exercise,
        set_no: k + 1,
        weight_g: 10_000,
        reps: 10,
        logged_at_ms: at - (sets - 1 - k) * 60_000,
      }),
    ),
  ];
}

afterEach(() => {
  vi.useRealTimers();
  history.replaceState(null, '', '/');
});

/** One session of Routine A, variant 1, on 2026-12-21, with one set. */
const session21Dec = () => sessionAt(new Date(2026, 11, 21, 18, 0).getTime());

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
  now?: number | (() => number);
  width?: number;
  api?: Partial<ApiClient>;
  store?: LocalStore;
}

async function open({ records = seedRecords, now = NOON_23_DEC, width = 1280, api: overrides = {}, store }: Setup = {}) {
  setTestWidth(width);
  // The server's time (no offset known here) is this browser's: the running session's gap is counted by it.
  vi.setSystemTime(typeof now === 'function' ? now() : now);
  const api = fakeApi({
    changes: () => Promise.resolve({ records, next: 9999, more: false, db_id: 'd' }),
    trainingDays: () => Promise.resolve(reply(week('2026-12-21', ['2026-12-21']))),
    ...overrides,
  });
  const replica = new Replica(api, { store: store ?? memoryStore() });
  await replica.load().catch(() => {});
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={typeof now === 'function' ? now : () => now}>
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
  expect(block('LAST SESSION')).toHaveTextContent('2 DAYS AGO');
  expect(block('LAST SESSION')).toHaveTextContent('Routine A · A1');
});

test('THIS WEEK is the one big number, LAST SESSION a smaller one beside it', async () => {
  await open({ records: [...seedRecords, ...session21Dec()] });
  const size = (name: string) => block(name).querySelector('[data-component="SbReadout"]')?.getAttribute('data-size');
  expect(size('THIS WEEK')).toBe('3xl');
  expect(size('LAST SESSION')).toBe('2xl');
});

test('NEXT is one slim bar at the foot: START and the chevron part, no muscle figure', async () => {
  const { user } = await open({ records: [...seedRecords, ...session21Dec()] });
  const next = block('NEXT');
  // The foot: after the training days.
  expect(block('TRAINING DAYS').compareDocumentPosition(next) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  expect(within(next).queryByRole('img')).not.toBeInTheDocument();
  expect(within(next).getAllByRole('button')).toHaveLength(1);
  const link = within(next).getByRole('link');
  expect(link).toHaveTextContent('NEXT');
  await user.click(link);
  expect(location.pathname).toBe('/session');
});

const id = (name: string) => seedOf('routine', name).id;
const chevron = () => screen.queryByRole('button', { name: words.otherRoutine.label });

test("the bar's main part opens the suggested routine's session page", async () => {
  await open({ records: [...seedRecords, ...session21Dec()] });
  const link = within(block('NEXT')).getByRole('link');
  expect(link).toHaveAttribute('href', `/session?routine=${id('Routine B')}&variant=1`);
  // It starts something: no forward chevron, which says a page opens.
  expect(link.querySelector('[data-component="SbIcon"]')).toBeNull();
});

test('the chevron part opens OTHER ROUTINE with the other startable routines and their next variant', async () => {
  const { user } = await open({ records: [...seedRecords, ...session21Dec()] });
  expect(chevron()).toHaveAttribute('aria-expanded', 'false');
  expect(chevron()).toHaveAttribute('aria-haspopup', 'dialog');
  await user.click(chevron()!);
  const layer = within(screen.getByRole('dialog', { name: words.otherRoutine.label }));
  expect(chevron()).toHaveAttribute('aria-expanded', 'true');
  expect(layer.getByRole('heading')).toHaveTextContent('OTHER ROUTINE');
  const rows = layer.getAllByRole('listitem');
  expect(rows).toHaveLength(1);
  expect(rows[0]).toHaveTextContent('Routine A A2');
  expect(layer.queryByText('Routine B')).not.toBeInTheDocument();
  await user.click(layer.getByRole('link', { name: 'Routine A, variant A2' }));
  expect(location.pathname + location.search).toBe(`/session?routine=${id('Routine A')}&variant=2`);
});

test('OTHER ROUTINE closes by its ×', async () => {
  const { user } = await open({ records: [...seedRecords, ...session21Dec()] });
  await user.click(chevron()!);
  await user.click(screen.getByRole('button', { name: words.otherRoutine.close }));
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
});

test('no chevron part without another startable routine', async () => {
  const records = seedRecords.map((r) => (r.id === id('Routine A') ? { ...r, hidden: true } : r));
  await open({ records });
  expect(within(block('NEXT')).getByRole('link')).toBeInTheDocument();
  expect(chevron()).not.toBeInTheDocument();
});

test("until the outbox's first read the bar takes no tap: it may hold a running session", async () => {
  const store = memoryStore();
  store.outbox = () => new Promise(() => {});
  await open({ store });
  const next = block('NEXT');
  expect(next).toHaveTextContent('Routine A');
  expect(within(next).queryByRole('link')).not.toBeInTheDocument();
  expect(chevron()).not.toBeInTheDocument();
});

test('the plain rotation has no reason on the bar: NEXT says it already', async () => {
  await open({ records: [...seedRecords, ...session21Dec()] });
  expect(block('NEXT')).not.toHaveTextContent(copy.dashboard.reasonRotation);
});

test('a reason that says more than NEXT is on its label line', async () => {
  // Without a rotation the most rested routine is picked; Routine B was never done.
  const records = [...seedRecords, ...session21Dec()].filter((record) => record.kind !== 'rotation');
  await open({ records });
  const next = block('NEXT');
  const name = within(next).getByText('Routine B');
  const reason = within(next).getByText(copy.dashboard.reasonNew);
  // One line with the label, above the routine.
  expect(reason.parentElement).toBe(within(next).getByText(copy.dashboard.next).parentElement);
  expect(reason.compareDocumentPosition(name) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
});

describe('a running session (GLOSSARY): IN PROGRESS in place of NEXT', () => {
  const at = NOON_23_DEC - 30 * 60_000;

  test('IN PROGRESS opens /session and has no chevron part', async () => {
    const { user } = await open({ records: [...seedRecords, ...session21Dec(), ...sessionAt(at, { routine: 'Routine B', sets: 3, n: 10 })] });
    expect(screen.queryByRole('region', { name: 'NEXT' })).not.toBeInTheDocument();
    const bar = block('IN PROGRESS');
    const sets = within(bar).getByText('3 sets logged');
    expect(sets.parentElement).toBe(within(bar).getByText(copy.dashboard.inProgress).parentElement);
    expect(within(bar).getByText('Routine B')).toBeInTheDocument();
    expect(within(bar).getByText('B1')).toBeInTheDocument();
    expect(within(bar).queryByRole('button')).not.toBeInTheDocument();
    expect(within(bar).getByRole('link')).toHaveAttribute('href', '/session');
    await user.click(within(bar).getByRole('link'));
    expect(location.pathname).toBe('/session');
  });

  test('one set', async () => {
    await open({ records: [...seedRecords, ...sessionAt(at, { n: 10 })] });
    expect(block('IN PROGRESS')).toHaveTextContent('1 set logged');
  });

  test('at 2 h after its newest set it is NEXT again, without another refresh', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'Date'] });
    try {
      let now = NOON_23_DEC;
      await open({ records: [...seedRecords, ...sessionAt(at, { n: 10 })], now: () => now });
      expect(block('IN PROGRESS')).toBeInTheDocument();
      now = at + 2 * 3_600_000;
      vi.setSystemTime(now);
      await act(() => vi.advanceTimersByTime(now - NOON_23_DEC));
      expect(block('NEXT')).toBeInTheDocument();
      expect(screen.queryByRole('region', { name: 'IN PROGRESS' })).not.toBeInTheDocument();
    } finally {
      vi.useRealTimers();
    }
  });

  const gone = (records: PulledRecord[], ...ids: string[]) =>
    records.map((r) => (ids.includes(r.id) ? { ...r, hidden: true } : r));

  test('of a routine deleted since: its sets over Back to session, which opens /session', async () => {
    const records = [...seedRecords, ...sessionAt(at, { routine: 'Routine B', sets: 2, n: 10 })];
    await open({ records: gone(records, seedOf('routine', 'Routine B').id) });
    const bar = block('IN PROGRESS');
    expect(bar).toHaveTextContent('2 sets logged');
    expect(bar).toHaveTextContent('Back to session');
    expect(bar).not.toHaveTextContent('Routine B');
    expect(within(bar).getByRole('link')).toHaveAttribute('href', '/session');
  });

  test('a running session whose routine is gone and has no exercise left takes no tap', async () => {
    const records = [...seedRecords, ...sessionAt(at, { routine: 'Routine B', sets: 2, n: 10 })];
    const exercises = seedRecords.filter((r) => r.kind === 'exercise').map((r) => r.id);
    await open({ records: gone(records, seedOf('routine', 'Routine B').id, ...exercises) });
    const bar = block('IN PROGRESS');
    expect(bar).toHaveTextContent('2 sets logged');
    expect(bar).not.toHaveTextContent('Back to session');
    expect(within(bar).queryByRole('link')).not.toBeInTheDocument();
    expect(within(bar).queryByRole('button')).not.toBeInTheDocument();
  });
});

test('an empty database', async () => {
  await open({ api: { trainingDays: () => Promise.resolve(reply(week('2026-12-21'))) } });
  expect(block('LAST SESSION')).toHaveTextContent('No session yet');
  expect(within(block('NEXT')).getByText('Routine A')).toBeInTheDocument();
  expect(within(block('NEXT')).getByText('A1')).toBeInTheDocument();
  expect(block('THIS WEEK')).toHaveTextContent('0 / 2');
  expect(block('THIS WEEK')).toHaveTextContent('2 more training days by Sunday');
});

test('no routine at all', async () => {
  await open({ records: [] });
  expect(block('NEXT')).toHaveTextContent('No routines yet');
  expect(within(block('NEXT')).queryByRole('link')).not.toBeInTheDocument();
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

test("the numbers are asked again with each refresh, and a failed one shows the replica's own", async () => {
  const trainingDays = vi
    .fn<ApiClient['trainingDays']>()
    .mockResolvedValueOnce(reply(week('2026-12-21', ['2026-12-21'])))
    .mockResolvedValueOnce(reply(week('2026-12-21', ['2026-12-21', '2026-12-22'])))
    .mockRejectedValue(new ApiError(503, 'busy', 'no'));
  const { replica } = await open({ records: [...seedRecords, ...session21Dec()], api: { trainingDays } });
  await act(() => replica.refresh());
  expect(block('THIS WEEK')).toHaveTextContent('2 / 2');
  await act(() => replica.refresh());
  // The replica holds one training day this week.
  expect(block('THIS WEEK')).toHaveTextContent('1 / 2');
});

test('offline, THIS WEEK and TRAINING DAYS come from the replica, its waiting sets too (F04)', async () => {
  const gone = new ApiError(0, 'offline', 'no');
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce({ records: [...seedRecords, ...session21Dec()], next: 9999, more: false, db_id: 'd' })
    .mockRejectedValue(gone);
  // A set logged today on this browser, not sent yet.
  const store = memoryStore();
  const today = sessionAt(NOON_23_DEC - 60_000, { n: 50 });
  await store.mergePending(
    today.map((record) => ({ id: record.id, kind: record.kind as 'set' | 'session', patch: record.data })),
    NOON_23_DEC,
  );
  const { replica } = await open({
    store,
    api: { changes, trainingDays: () => Promise.reject(gone), writeRecords: () => Promise.reject(gone) },
  });
  await act(() => replica.refresh().catch(() => {}));
  expect(replica.offline()).toBe(true);
  expect(block('THIS WEEK')).toHaveTextContent('2 / 2');
  const trained = block('TRAINING DAYS').querySelectorAll('[data-state="current"], [data-state="done"]');
  expect(trained).toHaveLength(2);
});

test('offline, TRAINING DAYS is not asked again on every probe, and again once the server answers (review M7)', async () => {
  const gone = () => Promise.reject(new ApiError(0, 'offline', 'no'));
  const trainingDays = vi.fn<ApiClient['trainingDays']>(gone);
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

test('wide: the OTHER ROUTINE chevron does not run past the content column', async () => {
  await open();
  expect(chevron()!.className).not.toMatch(/(^| )-me-/);
});
