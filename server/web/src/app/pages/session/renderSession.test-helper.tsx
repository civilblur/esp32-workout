/** The session page over a fake server, for its tests: records, the page at an address, and its controls. */
import { act, render, screen } from '@testing-library/react';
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
import { resetServerClockForTest } from '../../../model/serverClock';
import type { Outbox } from '../../../model/outbox';
import { AppServicesProvider } from '../../context';
import { copy } from '../../copy';
import { hrefOf, useRoute } from '../../router';
import { SessionPage } from './SessionPage';

export const NOON_23_DEC = new Date(2026, 11, 23, 12, 0).getTime();
export const MINUTE = 60_000;
export const ROUTINE_B = '6d2f1c399b65dab6321179a97a869753';
export const DEADLIFTS = '7f6db4d370618c2a31f406ace3ceb0b4';
export const SHOULDER_PRESS = 'e75c82f3c33f217157114e9adbcd6c45';
export const SKULL_CRUSHERS = '3c4f3e0f8bfe72f5c6bfe113f0676abb';

export const id = (n: number) => String(n).padStart(32, '0');

export function stored(no: number, kind: string, data: Record<string, unknown>, at = NOON_23_DEC): PulledRecord {
  return { id: id(no), kind, changed_at_ms: at, approx: false, writer: 'w', hidden: false, data, change_no: 1000 + no };
}

/** A session of Routine B (record `n`) on `variant`, started at `at`, with the sets given, a minute apart. */
export function sessionOf(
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
export const runningNow = (sets: { exercise: string; weightG?: number; reps?: number }[], variant = 1) =>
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

export let outbox: Outbox;

/** Hands the page's outbox to the test. */
function OutboxOut() {
  const found = useOutbox();
  useEffect(() => {
    outbox = found;
  }, [found]);
  return null;
}

export async function open({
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
  const view = render(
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
  return { replica, unmount: view.unmount, user: userEvent.setup({ advanceTimers: vi.advanceTimersByTime }) };
}

export const words = copy.session;
export const logButton = (n: number) => screen.getByRole('button', { name: words.logSet(n) });
export const trigger = () => screen.getByRole('button', { name: words.moreForSet });
export const row = (name: RegExp | string) => screen.getByRole('button', { name });
export const weight = () => screen.getByRole('spinbutton', { name: words.weight });
export const pending = () => outbox.pending();

/** Fake timers from noon, 23 December, and nothing left of them after. */
export function sessionClock(): void {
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
}
