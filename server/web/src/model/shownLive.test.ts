/**
 * The shown live state (spec "Devices"): the server's `live` state with this browser's own writes on top while the
 * stream is open, the page's own decision otherwise. Records over the protocol fixture's base records.
 */
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';

import type { PulledRecord } from '../api/types';
import type { PendingWrite } from './localStore';
import { buildSnapshot, type Snapshot } from './replica';
import { liveStateOf, type LiveState } from './session';
import { runningOf, shownLiveState, type ShownInput } from './shownLive';

interface FixtureRecord {
  id: string;
  kind: string;
  changed_at_ms: number;
  hidden?: boolean;
  data: Record<string, unknown>;
}

const fixture = JSON.parse(readFileSync(resolve(process.cwd(), '../../protocol/fixtures/live-state.json'), 'utf8')) as {
  base_records: FixtureRecord[];
};
const hex = (prefix: string, n: number) => prefix + n.toString(16).padStart(32 - prefix.length, '0');
const T0 = 1797872520000;
const DB = 'd'.repeat(32);
const [ROUTINE_A, BENCH, ROW] = [hex('a', 1), hex('e', 1), hex('e', 2)];
const SESSION = hex('5', 1);

/** Pulled records: the base records, then `own` with change numbers from 1 (or as given). */
function pulled(own: Array<FixtureRecord & { change_no?: number }>): PulledRecord[] {
  return [...fixture.base_records, ...own].map((r, n) => ({
    approx: false,
    writer: 'd1'.repeat(16),
    change_no: n + 1,
    ...r,
    hidden: r.hidden ?? false,
  }));
}

const session = (startedAtMs = T0): FixtureRecord => ({
  id: SESSION,
  kind: 'session',
  changed_at_ms: startedAtMs,
  data: {
    routine_id: ROUTINE_A,
    variant: 1,
    started_at_ms: startedAtMs,
    day: '2026-12-21',
  },
});
const set = (setId: string, exerciseId: string, at: number, hidden = false): FixtureRecord => ({
  id: setId,
  kind: 'set',
  changed_at_ms: at,
  hidden,
  data: {
    session_id: SESSION,
    exercise_id: exerciseId,
    set_no: 1,
    weight_g: 50000,
    reps: 10,
    logged_at_ms: at,
  },
});

/** The snapshot of `records` with `pending` shown over them, as the replica shows its outbox. */
function snapshotOf(records: PulledRecord[], pending: PendingWrite[] = []): Snapshot {
  const byId = new Map(records.map((r) => [r.id, r]));
  for (const write of pending) {
    const held = byId.get(write.id);
    byId.set(write.id, {
      ...(held ?? {
        id: write.id,
        changed_at_ms: write.queuedAtMs,
        approx: false,
        writer: '',
        change_no: 0,
      }),
      kind: write.kind,
      hidden: write.hidden ?? held?.hidden ?? false,
      data: { ...held?.data, ...write.patch },
    });
  }
  return buildSnapshot(byId.values());
}

const write = (
  id: string,
  kind: PendingWrite['kind'],
  patch: Record<string, unknown>,
  hidden?: boolean,
): PendingWrite => ({
  id,
  kind,
  patch,
  ...(hidden === undefined ? {} : { hidden }),
  rev: 1,
  queuedAtMs: T0,
});

function input(records: PulledRecord[], live: LiveState | null, rest: Partial<ShownInput> = {}): ShownInput {
  const pending = rest.pending ?? [];
  return {
    snapshot: snapshotOf(records, [...pending]),
    live,
    open: true,
    dbId: DB,
    cursor: records.length,
    confirmedChangeNo: 0,
    pending,
    nowMs: T0 + 100_000,
    ...rest,
  };
}

/** The server's decision over `records`, as its `live` message gives it at `changeNo`. */
function liveOf(records: PulledRecord[], changeNo: number, nowMs = T0 + 100_000): LiveState {
  return {
    dbId: DB,
    changeNo,
    session: liveStateOf(snapshotOf(records), nowMs),
  };
}

test("shown state: the live state online, the page's own offline", () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  // The server knows a set of the board's that this page has not pulled yet.
  const withBoard = pulled([session(), set(hex('5e', 1), BENCH, T0), set(hex('5e', 2), BENCH, T0 + 60_000)]);
  const live = liveOf(withBoard, withBoard.length);
  const online = shownLiveState(input(records, live));
  expect(online).toEqual({ session: live.session, online: true });
  expect(online.session?.lastSet.id).toBe(hex('5e', 2));
  // The stream closed: the page decides alone, from what it holds.
  const offline = shownLiveState(input(records, live, { open: false }));
  expect(offline.online).toBe(false);
  expect(offline.session?.lastSet.id).toBe(hex('5e', 1));
  expect(shownLiveState(input(records, null))).toEqual({
    session: liveStateOf(snapshotOf(records), T0 + 100_000),
    online: false,
  });
});

test('a live message of another db_id is ignored', () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  const live = { ...liveOf(pulled([session()]), 99), dbId: 'f'.repeat(32) };
  const shown = shownLiveState(input(records, live));
  expect(shown.online).toBe(false);
  expect(shown.session?.lastSet.id).toBe(hex('5e', 1));
});

test('once the page has pulled what the live state covers, its own decision over the same records is shown', () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  const live = liveOf(records, records.length);
  const pending = [
    write(hex('5e', 9), 'set', {
      ...set(hex('5e', 9), BENCH, T0 + 90_000).data,
    }),
  ];
  const shown = shownLiveState(input(records, live, { pending }));
  expect(shown.online).toBe(true);
  expect(shown.session?.lastSet.id).toBe(hex('5e', 9));
});

test("LOG SET right after a live message, before its pull, shows the new set's rest without flashing back", () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  const withBoard = pulled([session(), set(hex('5e', 1), BENCH, T0), set(hex('5e', 2), BENCH, T0 + 60_000)]);
  const live = liveOf(withBoard, withBoard.length);
  // This page logs set 3 at T0 + 95 s, before it has pulled the board's set 2.
  const pending = [
    write(hex('5e', 9), 'set', {
      ...set(hex('5e', 9), BENCH, T0 + 95_000).data,
    }),
  ];
  const shown = shownLiveState(input(records, live, { cursor: records.length, pending }));
  expect(shown.session?.lastSet.id).toBe(hex('5e', 9));
  expect(shown.session?.rest).toEqual({
    setId: hex('5e', 9),
    endsAtMs: T0 + 95_000 + 90_000,
    totalMs: 90_000,
  });
  // The board's set counts too: set 3 of Bench is done, so next is the routine's next exercise.
  expect(shown.session?.next?.exerciseId).not.toBe(BENCH);
  // Confirmed at a change number above the live state's, it still shows the same until a live message covers it.
  const confirmed = [
    ...records,
    {
      ...pulled([set(hex('5e', 9), BENCH, T0 + 95_000)]).at(-1)!,
      change_no: 50,
    },
  ];
  const after = shownLiveState(input(confirmed, live, { cursor: records.length, confirmedChangeNo: 50 }));
  expect(after.session?.rest).toEqual(shown.session?.rest);
});

test('two taps within 200 ms (LOG SET, then +1 MIN) never flash back', () => {
  const base = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  // LOG SET confirmed at 20; the live message for 20 came. +1 MIN confirmed at 21 before the live message for 21.
  const logged = {
    ...pulled([set(hex('5e', 9), BENCH, T0 + 95_000)]).at(-1)!,
    change_no: 20,
  };
  const change: PulledRecord = {
    ...pulled([]).at(-1)!,
    id: hex('c', 1),
    kind: 'rest_change',
    changed_at_ms: T0 + 95_100,
    data: { session_id: SESSION, set_id: hex('5e', 9), add_ms: 60_000 },
    change_no: 21,
  };
  const live = liveOf([...base, logged], 20);
  const shown = shownLiveState(
    input([...base, logged, change], live, {
      cursor: base.length,
      confirmedChangeNo: 21,
    }),
  );
  expect(shown.session?.rest?.endsAtMs).toBe(T0 + 95_000 + 150_000);
  // Before the reply: the same, from the pending write.
  const pending = [write(hex('c', 1), 'rest_change', change.data)];
  const before = shownLiveState(
    input([...base, logged], live, {
      cursor: base.length,
      confirmedChangeNo: 20,
      pending,
    }),
  );
  expect(before.session?.rest?.endsAtMs).toBe(T0 + 95_000 + 150_000);
  // The live message for 21: the server's own.
  const covered = liveOf([...base, logged, change], 21);
  expect(
    shownLiveState(
      input([...base, logged, change], covered, {
        cursor: base.length,
        confirmedChangeNo: 21,
      }),
    ).session,
  ).toEqual(covered.session);
});

test("a pending +1 MIN on the board's set not pulled yet adds to the server's rest", () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  const withBoard = pulled([session(), set(hex('5e', 1), BENCH, T0), set(hex('5e', 2), BENCH, T0 + 60_000)]);
  const live = liveOf(withBoard, withBoard.length);
  const pending = [
    write(hex('c', 1), 'rest_change', {
      session_id: SESSION,
      set_id: hex('5e', 2),
      add_ms: 60_000,
    }),
  ];
  const shown = shownLiveState(input(records, live, { pending }));
  expect(shown.session?.lastSet.id).toBe(hex('5e', 2));
  expect(shown.session?.rest).toEqual({
    setId: hex('5e', 2),
    endsAtMs: live.session!.rest!.endsAtMs + 60_000,
    totalMs: 150_000,
  });
  expect(shown.session?.next).toEqual(live.session!.next);
});

test("a pending undo of a set that is not the last set lowers next's set_no", () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0), set(hex('5e', 2), BENCH, T0 + 60_000)]);
  const live = liveOf(records, records.length + 1);
  expect(live.session?.next).toEqual({ exerciseId: BENCH, setNo: 3 });
  const pending = [write(hex('5e', 1), 'set', {}, true)];
  const shown = shownLiveState(input(records, live, { pending }));
  expect(shown.session?.lastSet.id).toBe(hex('5e', 2));
  expect(shown.session?.next).toEqual({ exerciseId: BENCH, setNo: 2 });
});

test('a pending set earlier than the last set raises it', () => {
  const records = pulled([session(), set(hex('5e', 2), BENCH, T0 + 60_000)]);
  const live = liveOf(records, records.length + 1);
  expect(live.session?.next).toEqual({ exerciseId: BENCH, setNo: 2 });
  const pending = [
    write(hex('5e', 1), 'set', {
      ...set(hex('5e', 1), BENCH, T0 + 30_000).data,
    }),
  ];
  const shown = shownLiveState(input(records, live, { pending }));
  expect(shown.session?.lastSet.id).toBe(hex('5e', 2));
  expect(shown.session?.next).toEqual({ exerciseId: BENCH, setNo: 3 });
});

test("the shown session as the pill reads it: its sets, the twins' too, and its end by the live state", () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0), set(hex('5e', 2), ROW, T0 + 60_000)]);
  const snapshot = snapshotOf(records);
  const shown = liveStateOf(snapshot, T0 + 100_000)!;
  expect(runningOf({ ...shown, endsAtMs: 123 }, snapshot)).toEqual({
    sessionId: SESSION,
    routineId: ROUTINE_A,
    variantIndex: 0,
    setCount: 2,
    endsAtMs: 123,
  });
  expect(runningOf(null, snapshot)).toBe(null);
});

test("the server's rest counts rest changes this page has not pulled, and an own +1 MIN adds to it", () => {
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0)]);
  // The iPad's +1 MIN, on the server only.
  const ipad: FixtureRecord = {
    id: hex('c', 2),
    kind: 'rest_change',
    changed_at_ms: T0 + 5_000,
    data: { session_id: SESSION, set_id: hex('5e', 1), add_ms: 60_000 },
  };
  const live = liveOf(pulled([session(), set(hex('5e', 1), BENCH, T0), ipad]), records.length + 1);
  expect(live.session?.rest?.endsAtMs).toBe(T0 + 150_000);
  const pending = [
    write(hex('c', 1), 'rest_change', {
      session_id: SESSION,
      set_id: hex('5e', 1),
      add_ms: 60_000,
    }),
  ];
  expect(shownLiveState(input(records, live, { pending })).session?.rest).toEqual({
    setId: hex('5e', 1),
    endsAtMs: T0 + 210_000,
    totalMs: 210_000,
  });
});

test("with nothing own uncovered, the server's state is shown even when the page has pulled further (SL7)", () => {
  // The page holds a set the server's last message has not decided from yet: the server's answer stays until its next.
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0), set(hex('5e', 2), BENCH, T0 + 60_000)]);
  const live = liveOf(records.slice(0, -1), records.length - 1);
  const shown = shownLiveState(input(records, live, { cursor: records.length }));
  expect(shown).toEqual({ session: live.session, online: true });
  // L7 still applies to it.
  const ended = shownLiveState(input(records, live, { cursor: records.length, nowMs: live.session!.endsAtMs }));
  expect(ended).toEqual({ session: null, online: true });
});

test('a +1 MIN still waiting here that the server already stored (another tab sent it, or its reply was lost) counts once', () => {
  const minute: FixtureRecord = {
    id: hex('c', 3),
    kind: 'rest_change',
    changed_at_ms: T0 + 5_000,
    data: { session_id: SESSION, set_id: hex('5e', 1), add_ms: 60_000 },
  };
  // The server holds the minute; the replica has pulled it; this tab's outbox still lists it.
  const records = pulled([session(), set(hex('5e', 1), BENCH, T0), minute]);
  const live = liveOf(records, records.length);
  expect(live.session?.rest?.endsAtMs).toBe(T0 + 150_000);
  const pending = [write(hex('c', 3), 'rest_change', minute.data)];
  const held = (id: string) => records.find((r) => r.id === id);
  expect(shownLiveState(input(records, live, { pending, held })).session?.rest?.endsAtMs).toBe(T0 + 150_000);
  // A live message from before the stored version covers nothing: the waiting minute adds on top.
  const older = { ...liveOf(records.slice(0, -1), records.length - 1) };
  expect(shownLiveState(input(records, older, { pending, held })).session?.rest?.endsAtMs).toBe(T0 + 150_000);
  // Without the held version (not pulled yet), the waiting minute is still laid on top.
  expect(shownLiveState(input(records, live, { pending })).session?.rest?.endsAtMs).toBe(T0 + 210_000);
});
