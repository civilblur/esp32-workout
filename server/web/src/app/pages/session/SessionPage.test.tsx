import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { useEffect } from 'react';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import type { PulledRecord } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { memoryStore, type LocalStore } from '../../../model/localStore';
import { Replica } from '../../../model/replica';
import { ReplicaProvider, useOutbox } from '../../../model/ReplicaProvider';
import { resetServerClockForTest, restoreServerOffset, serverNow } from '../../../model/serverClock';
import type { Outbox } from '../../../model/outbox';
import { AppServicesProvider } from '../../context';
import { copy } from '../../copy';
import { hrefOf, useRoute } from '../../router';
import { SessionPage } from './SessionPage';

const NOON_23_DEC = new Date(2026, 11, 23, 12, 0).getTime();
const MINUTE = 60_000;
const ROUTINE_B = '6d2f1c399b65dab6321179a97a869753';
const DEADLIFTS = '7f6db4d370618c2a31f406ace3ceb0b4';
const SHOULDER_PRESS = 'e75c82f3c33f217157114e9adbcd6c45';
const SKULL_CRUSHERS = '3c4f3e0f8bfe72f5c6bfe113f0676abb';

const id = (n: number) => String(n).padStart(32, '0');

function stored(no: number, kind: string, data: Record<string, unknown>, at = NOON_23_DEC): PulledRecord {
  return { id: id(no), kind, changed_at_ms: at, approx: false, writer: 'w', hidden: false, data, change_no: 1000 + no };
}

/** A session of Routine B (record `n`) on `variant`, started at `at`, with the sets given, a minute apart. */
function sessionOf(
  n: number,
  at: number,
  sets: { exercise: string; weightG?: number; reps?: number }[],
  variant = 1,
  routineId = ROUTINE_B,
): PulledRecord[] {
  const day = new Date(at);
  const local = `${day.getFullYear()}-${String(day.getMonth() + 1).padStart(2, '0')}-${String(day.getDate()).padStart(2, '0')}`;
  const counts = new Map<string, number>();
  return [
    stored(n, 'session', { routine_id: routineId, variant, started_at_ms: at, day: local }, at),
    ...sets.map(({ exercise, weightG = 10_000, reps = 8 }, k) => {
      counts.set(exercise, (counts.get(exercise) ?? 0) + 1);
      const data = {
        session_id: id(n),
        exercise_id: exercise,
        set_no: counts.get(exercise),
        weight_g: weightG,
        reps,
        logged_at_ms: at + k * MINUTE,
      };
      return stored(n + 1 + k, 'set', data, at);
    }),
  ];
}

/** A session running now: its last set two minutes ago. */
const runningNow = (sets: { exercise: string; weightG?: number; reps?: number }[], variant = 1) =>
  sessionOf(500, NOON_23_DEC - (sets.length + 1) * MINUTE, sets, variant);

function Routed() {
  const route = useRoute();
  return route.name === 'session' ? <SessionPage route={route} /> : <p>{route.name}</p>;
}

interface Setup {
  records?: PulledRecord[];
  href?: string;
  width?: number;
  store?: LocalStore;
}

let outbox: Outbox;

/** Hands the page's outbox to the test. */
function OutboxOut() {
  const found = useOutbox();
  useEffect(() => {
    outbox = found;
  }, [found]);
  return null;
}

async function open({
  records = [],
  href = hrefOf({ name: 'session', routineId: ROUTINE_B, variant: 1 }),
  width = 1280,
  store = memoryStore(),
}: Setup = {}) {
  setTestWidth(width);
  history.replaceState(null, '', href);
  const api = fakeApi({
    changes: () => Promise.resolve({ records: [...seedRecords, ...records], next: 9999, more: false, db_id: 'd' }),
    // Never answered: what is logged stays a pending write.
    writeRecords: () => new Promise(() => {}),
  });
  const replica = new Replica(api, { store });
  await replica.load().catch(() => {});
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => Date.now()}>
        <ReplicaProvider replica={replica}>
          <OutboxOut />
          <Routed />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { replica, user: userEvent.setup({ advanceTimers: vi.advanceTimersByTime }) };
}

const words = copy.session;
const logButton = (n: number) => screen.getByRole('button', { name: words.logSet(n) });
const trigger = () => screen.getByRole('button', { name: words.moreForSet });
const row = (name: RegExp | string) => screen.getByRole('button', { name });
const weight = () => screen.getByRole('spinbutton', { name: words.weight });
const pending = () => outbox.pending();

beforeEach(() => {
  vi.useFakeTimers({ now: NOON_23_DEC });
  // The testing library advances fake timers through its waits only where it sees Jest's: it does here.
  vi.stubGlobal('jest', { advanceTimersByTime: (ms: number) => vi.advanceTimersByTime(ms) });
  resetServerClockForTest();
});

afterEach(() => {
  vi.useRealTimers();
  vi.unstubAllGlobals();
  vi.restoreAllMocks();
  history.replaceState(null, '', '/');
});

test('opens the suggested routine not started', async () => {
  await open();
  expect(screen.getByText(words.notStarted)).toBeInTheDocument();
  expect(screen.queryByText(words.inProgress)).not.toBeInTheDocument();
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
  // The first exercise with sets left.
  expect(screen.getByRole('heading', { level: 2, name: 'Deadlifts' })).toBeInTheDocument();
  expect(row('Deadlifts, 0 of 3 sets, shown')).toHaveAttribute('aria-current', 'true');
  expect(screen.getByText('SET 1 OF 3')).toBeInTheDocument();
  expect(logButton(1)).toBeEnabled();
  expect(trigger()).toHaveAttribute('aria-disabled', 'true');
  expect(screen.getByRole('radio', { name: 'B1' })).toBeChecked();
  // The variant's exercises, tagged.
  expect(row('Skull crushers, B1, 0 of 3 sets')).toBeInTheDocument();
});

test('LOG SET writes a session and a set through the outbox, at server time', async () => {
  // This browser's clock is 90 s behind the server's.
  restoreServerOffset(90_000);
  const { user } = await open();
  await user.click(row('Shoulder press, 0 of 3 sets'));
  await user.click(screen.getByRole('button', { name: words.raiseWeight }));
  await user.click(logButton(1));
  const writes = pending();
  expect(writes.map((w) => w.kind)).toEqual(['session', 'set']);
  const [session, set] = writes;
  const at = NOON_23_DEC + 90_000;
  expect(serverNow()).toBe(at);
  expect(session!.patch).toMatchObject({ routine_id: ROUTINE_B, variant: 1, started_at_ms: at, day: '2026-12-23' });
  expect(set!.patch).toMatchObject({
    session_id: session!.id,
    exercise_id: SHOULDER_PRESS,
    set_no: 1,
    weight_g: 250,
    reps: 10,
    logged_at_ms: at,
  });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  expect(screen.getByText('SET 2 OF 3')).toBeInTheDocument();
  expect(logButton(2)).toBeInTheDocument();
  expect(trigger()).not.toHaveAttribute('aria-disabled');
  // Typed values stay with the exercise.
  expect(weight()).toHaveAttribute('aria-valuenow', '250');
});

test('a double tap on LOG SET logs one set', async () => {
  const { user } = await open();
  await user.click(logButton(1));
  act(() => vi.advanceTimersByTime(300));
  await user.click(logButton(2));
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(1);
  act(() => vi.advanceTimersByTime(699));
  await user.click(logButton(2));
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(1);
  act(() => vi.advanceTimersByTime(1));
  await user.click(logButton(2));
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(2);
});

test('LOG SET is inert while its write is on its way to the store', async () => {
  const store = memoryStore();
  let release = () => {};
  const merge = store.mergePending.bind(store);
  const held = vi.spyOn(store, 'mergePending').mockImplementation(
    (writes, nowMs) => new Promise((resolve) => (release = () => resolve(merge(writes, nowMs)))),
  );
  const { user } = await open({ store });
  await user.click(logButton(1));
  await user.click(logButton(1));
  expect(held).toHaveBeenCalledTimes(1);
  await act(async () => release());
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(1);
});

test('a write the store refuses logs nothing and keeps the form', async () => {
  const store = memoryStore();
  const refusal = new Error('closed');
  vi.spyOn(store, 'mergePending').mockRejectedValue(refusal);
  const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
  const { user } = await open({ store });
  await user.click(screen.getByRole('button', { name: words.raiseWeight }));
  await user.click(logButton(1));
  expect(pending()).toHaveLength(0);
  expect(screen.getByText(words.notStarted)).toBeInTheDocument();
  expect(weight()).toHaveAttribute('aria-valuenow', '250');
  expect(logButton(1)).toBeEnabled();
  expect(warn).toHaveBeenCalledWith(expect.any(String), refusal);
});

test('the form starts at the carried weight', async () => {
  const yesterday = NOON_23_DEC - 86_400_000;
  await open({ records: sessionOf(100, yesterday, [{ exercise: DEADLIFTS, weightG: 14_000, reps: 6 }]) });
  expect(weight()).toHaveAttribute('aria-valuenow', '14000');
  expect(weight()).toHaveTextContent('14');
  expect(screen.getByRole('spinbutton', { name: words.reps })).toHaveAttribute('aria-valuenow', '6');
});

test("UNDO SET 2 hides the exercise's last set", async () => {
  const records = runningNow([
    { exercise: DEADLIFTS, weightG: 10_000, reps: 8 },
    { exercise: DEADLIFTS, weightG: 12_000, reps: 7 },
  ]);
  const { user } = await open({ records, href: '/session' });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  await user.click(row('Deadlifts, 2 of 3 sets, shown'));
  expect(screen.getByText('SET 3 OF 3')).toBeInTheDocument();
  await user.click(trigger());
  await user.click(screen.getByRole('menuitem', { name: 'Undo set 2, 12 kg × 7' }));
  expect(pending()).toEqual([expect.objectContaining({ id: id(502), kind: 'set', patch: {}, hidden: true })]);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
  expect(screen.getByText('SET 2 OF 3')).toBeInTheDocument();
});

test('a session that waits only in the outbox is the running one when the page opens', async () => {
  // Logged with no signal, then the tab reloaded: the replica holds none of it, the store's outbox all of it.
  const store = memoryStore();
  const [session, ...sets] = runningNow([{ exercise: DEADLIFTS }]);
  await store.mergePending(
    [session!, ...sets].map((r) => ({ id: r.id, kind: r.kind as 'set' | 'session', patch: r.data })),
    NOON_23_DEC - MINUTE,
  );
  await open({ store, href: '/session' });
  expect(location.pathname).toBe('/session');
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  expect(row('Deadlifts, 1 of 3 sets, shown')).toBeInTheDocument();
});

test("the running session's routine opens the running session, on its own variant", async () => {
  const records = runningNow([{ exercise: DEADLIFTS }], 2);
  await open({ records, href: hrefOf({ name: 'session', routineId: ROUTINE_B, variant: 1 }) });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  expect(screen.getByRole('radio', { name: 'B2' })).toBeChecked();
  expect(row('Deadlifts, 1 of 3 sets, shown')).toBeInTheDocument();
  expect(row('Decline press, B2, 0 of 3 sets')).toBeInTheDocument();
});

test("the variant before the first set picks the session's variant", async () => {
  const { user } = await open();
  await user.click(screen.getByRole('radio', { name: 'B2' }));
  expect(location.search).toBe(`?routine=${ROUTINE_B}&variant=2`);
  expect(screen.getByRole('radio', { name: 'B2' })).toBeChecked();
  expect(row('Decline press, B2, 0 of 3 sets')).toBeInTheDocument();
  expect(screen.queryByRole('button', { name: /^Skull crushers/ })).not.toBeInTheDocument();
  await user.click(logButton(1));
  expect(pending()[0]!.patch).toMatchObject({ variant: 2 });
});

test('the variant of a running session writes it', async () => {
  const { user } = await open({ records: runningNow([{ exercise: DEADLIFTS }]), href: '/session' });
  await user.click(screen.getByRole('radio', { name: 'B2' }));
  expect(pending()).toEqual([expect.objectContaining({ id: id(500), kind: 'session', patch: { variant: 2 } })]);
  expect(screen.getByRole('radio', { name: 'B2' })).toBeChecked();
  expect(row('Decline press, B2, 0 of 3 sets')).toBeInTheDocument();
});

test('a logged exercise of the other variant stays last with its tag', async () => {
  const records = runningNow([{ exercise: SKULL_CRUSHERS }, { exercise: SKULL_CRUSHERS }], 2);
  await open({ records, href: '/session' });
  const names = within(screen.getByRole('list')).getAllByRole('button').map((each) => each.getAttribute('aria-label'));
  expect(names).toEqual([
    'Deadlifts, 0 of 3 sets, shown',
    'Shoulder press, 0 of 3 sets',
    'Decline press, B2, 0 of 3 sets',
    'Bent-over rows, B2, 0 of 3 sets',
    'Sit-ups, B2, 0 of 3 sets',
    'Dumbbell reverse raises, 0 of 3 sets',
    'Standing calf raises, 0 of 3 sets',
    'Skull crushers, B1, 2 of 3 sets',
  ]);
});

test('a routine gone lists the logged exercises', async () => {
  const routine = seedRecords.find((r) => r.id === ROUTINE_B)!;
  const deleted = { ...routine, hidden: true, change_no: 5000 };
  await open({ records: [deleted, ...runningNow([{ exercise: SHOULDER_PRESS }, { exercise: DEADLIFTS }])], href: '/session' });
  const names = within(screen.getByRole('list')).getAllByRole('button').map((each) => each.getAttribute('aria-label'));
  expect(names).toEqual(['Shoulder press, 1 of 3 sets, shown', 'Deadlifts, 1 of 3 sets']);
  expect(screen.queryByRole('radiogroup')).not.toBeInTheDocument();
  // A deleted routine still names the session.
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
});

test('a routine the records do not hold: the state is the title', async () => {
  await open({ records: sessionOf(500, NOON_23_DEC - 2 * MINUTE, [{ exercise: DEADLIFTS }], 1, id(9)), href: '/session' });
  expect(screen.getByRole('heading', { level: 1, name: words.inProgress })).toBeInTheDocument();
  expect(screen.getAllByText(words.inProgress)).toHaveLength(1);
  expect(row('Deadlifts, 1 of 3 sets, shown')).toBeInTheDocument();
});

test('/session with no running session goes to the dashboard', async () => {
  // Its last set is past the session gap (2 h).
  await open({ records: sessionOf(100, NOON_23_DEC - 3 * 3_600_000, [{ exercise: DEADLIFTS }]), href: '/session' });
  expect(location.pathname).toBe('/');
  expect(screen.getByText('dashboard')).toBeInTheDocument();
});

test('the running session ends when the gap passes: /session goes to the dashboard', async () => {
  await open({ records: runningNow([{ exercise: DEADLIFTS }]), href: '/session' });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  await act(() => vi.advanceTimersByTimeAsync(2 * 3_600_000));
  expect(location.pathname).toBe('/');
});

test('past the plan the label reads SET 4', async () => {
  const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
  const { user } = await open({ records, href: '/session' });
  // Done: the first with sets left is shown, until Deadlifts is tapped.
  expect(row('Shoulder press, 0 of 3 sets, shown')).toBeInTheDocument();
  await user.click(row('Deadlifts, 3 of 3 sets'));
  expect(screen.getByText('SET 4')).toBeInTheDocument();
  expect(logButton(4)).toBeInTheDocument();
});

describe('widths', () => {
  test.each([390, 1280])('%i px: one segmented variant switch in the header', async (width) => {
    await open({ width });
    const switches = screen.getAllByRole('radiogroup');
    expect(switches).toHaveLength(1);
    const header = document.querySelector(width === 390 ? '[data-part="bar"]' : '[data-part="header"]')!;
    expect(header).toContainElement(switches[0]!);
    expect(switches[0]).toHaveAccessibleName(width === 390 ? words.variantLabel : words.variant);
  });

  test("the phone header's ‹ HOME is read out \"Home\" before the first set", async () => {
    const { user } = await open({ width: 390 });
    const bar = document.querySelector<HTMLElement>('[data-part="bar"]')!;
    const home = within(bar).getByRole('link', { name: words.homeLabelNotStarted });
    expect(home).toHaveAttribute('href', '/');
    expect(home).toHaveTextContent(words.home);
    expect(within(bar).getByText(words.notStarted)).toBeInTheDocument();
    expect(within(bar).getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
    await user.click(logButton(1));
    expect(within(bar).getByRole('link', { name: words.homeLabel })).toBeInTheDocument();
  });

  test('390 px: the list scrolls in the room left and the form stays under it', async () => {
    await open({ width: 390 });
    const page = document.querySelector('[data-component="SbPage"]')!;
    expect(page).toHaveAttribute('data-height', 'full');
    const layout = page.querySelector('[data-layout="stacked"]')!;
    const scroller = layout.querySelector('[data-component="SbScroll"]')!;
    expect(scroller).toContainElement(screen.getByRole('list', { name: words.exercisesLabel }));
    expect(scroller.nextElementSibling).toContainElement(logButton(1));
  });

  test.each([908, 1024, 1280])('%i px keeps the list and the form side by side', async (width) => {
    await open({ width });
    const layout = document.querySelector('[data-layout]')!;
    expect(layout).toHaveAttribute('data-layout', 'columns');
    expect(layout.children).toHaveLength(2);
    expect(layout.children[0]).toContainElement(screen.getByRole('heading', { level: 2, name: words.exercises }));
    expect(layout.children[1]).toContainElement(logButton(1));
  });
});
