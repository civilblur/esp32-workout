/**
 * The device's `session_rules_test.cpp` and `rest_timer_test.cpp` with their values, and the web's own cases. The tests
 * run with `TZ=Europe/Stockholm`.
 */
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';

import { snapshotOf } from '../../test/snapshot';
import type { PulledRecord } from '../api/types';
import { isSessionCounted, isSetCounted } from './counted';
import { parseRecord, type Exercise, type LoggedSet, type Routine, type Session } from './records';
import { buildSnapshot, type Snapshot } from './replica';
import {
  correction,
  countSetsDone,
  findSelected,
  lastCountedSetOf,
  lastSetOf,
  LOG_HOLD_MS,
  loggedExerciseIds,
  MAX_OVER_S,
  MAX_REPS,
  MAX_WEIGHT_G,
  planLogSet,
  prefill,
  REST_STEP_MS,
  liveStateOf,
  nextExerciseId,
  restEndMs,
  restOf,
  sessionToJoin,
  restView,
  sessionRows,
  WEIGHT_STEP_G,
  type LogSetRequest,
  type NewRecord,
} from './session';
import { runningSession } from './summary';

const T = 1798100000000;
const GAP = 7_200_000;

const id = (n: number) => n.toString(16).padStart(32, '0');
const [ROUTINE_A, ROUTINE_B, CURL, PRESS, ROW] = [id(1), id(2), id(3), id(4), id(5)];

function record(kind: string, recordId: string, data: Record<string, unknown>, changedAtMs = 0): PulledRecord {
  const stored = { hidden: false, change_no: 0, changed_at_ms: changedAtMs, approx: false, writer: '' };
  return { id: recordId, kind, data, ...stored };
}

function value<T>(r: PulledRecord): T {
  return parseRecord(r)!.value as T;
}

const exercise = (recordId: string, data: Record<string, unknown> = {}) =>
  value<Exercise>(record('exercise', recordId, { name: recordId, primary: 'biceps', equipment: 'dumbbell', ...data }));

const item = (exerciseId: string, sets = 3, reps = 10, restS = 90) => ({
  exercise_id: exerciseId,
  sets,
  reps,
  rest_s: restS,
});

const routine = (recordId: string, items: unknown[], variants: unknown[][] = []) =>
  value<Routine>(record('routine', recordId, { name: 'Routine B', short: 'B', items, variants }));

const EXERCISES = [exercise(CURL, { weight_g: 5000, reps: 12, sets: 4, rest_s: 60 }), exercise(PRESS), exercise(ROW)];

const emptyState = () => snapshotOf({ exercises: EXERCISES, routines: [], sessions: [], sets: [] });

interface LogOptions {
  weightG?: number;
  reps?: number;
  routineId?: string | null;
  exerciseId?: string;
  variantIndex?: number;
}

/** A state that keeps what `planLogSet` plans. */
class Log {
  state: Snapshot = emptyState();
  private next = 100;
  readonly makeId = () => id(++this.next);

  request(options: LogOptions = {}): LogSetRequest {
    return { routineId: ROUTINE_A, variantIndex: -1, exerciseId: CURL, weightG: 8000, reps: 10, ...options };
  }

  plan(nowMs: number, options: LogOptions = {}) {
    return planLogSet(this.state, this.request(options), nowMs, this.makeId);
  }

  log(nowMs: number, options: LogOptions = {}): LoggedSet {
    const planned = this.plan(nowMs, options);
    const read = <V>(r: NewRecord) => value<V>(record(r.kind, r.id, r.patch, nowMs));
    const set = read<LoggedSet>(planned.set);
    this.state = {
      ...this.state,
      sessions: planned.session ? [...this.state.sessions, read<Session>(planned.session)] : this.state.sessions,
      sets: [...this.state.sets, set],
    };
    return set;
  }

  changeSet(at: number, patch: Partial<LoggedSet>) {
    this.state = { ...this.state, sets: this.state.sets.with(at, { ...this.state.sets[at]!, ...patch }) };
  }

  changeSession(at: number, patch: Partial<Session>) {
    this.state = { ...this.state, sessions: this.state.sessions.with(at, { ...this.state.sessions[at]!, ...patch }) };
  }

  running(nowMs: number) {
    return runningSession(this.state, nowMs)?.sessionId ?? null;
  }
}

test('the numbers are the device ones', () => {
  const numbers = [WEIGHT_STEP_G, MAX_WEIGHT_G, MAX_REPS, REST_STEP_MS, MAX_OVER_S, LOG_HOLD_MS];
  expect(numbers).toEqual([250, 500_000, 100, 60_000, 599, 1000]);
});

describe('plan_log_set', () => {
  test('the same session until the gap', () => {
    const log = new Log();
    const first = log.log(T);

    const within = log.plan(T + 7_199_000, { reps: 9 });
    expect(within.session).toBeNull();
    expect(within.set).toMatchObject({
      kind: 'set',
      patch: {
        session_id: first.sessionId,
        exercise_id: CURL,
        set_no: 2,
        weight_g: 8000,
        reps: 9,
        logged_at_ms: T + 7_199_000,
      },
    });

    const after = log.plan(T + 7_200_000);
    expect(after.session).not.toBeNull();
    expect(after.session!.id).not.toBe(first.sessionId);
    expect(after.set.patch).toMatchObject({ session_id: after.session!.id, set_no: 1 });
    expect(after.session!.patch).toMatchObject({ routine_id: ROUTINE_A, started_at_ms: T + 7_200_000 });
  });

  test('another routine starts a new session', () => {
    const log = new Log();
    log.log(T);
    const planned = log.plan(T + 1000, { routineId: ROUTINE_B, variantIndex: 1 });
    expect(planned.session!.patch).toMatchObject({ routine_id: ROUTINE_B, variant: 2 });
    // No routine is another one too.
    const none = log.plan(T + 1000, { routineId: null });
    expect(none.session!.patch).toMatchObject({ routine_id: null, variant: null });
  });

  test('a set is logged at server time', () => {
    const planned = new Log().plan(1797872520000);
    expect(planned.session).toEqual({
      id: id(101),
      kind: 'session',
      patch: { routine_id: ROUTINE_A, variant: null, started_at_ms: 1797872520000, day: '2026-12-21' },
    });
    expect(planned.set.id).toBe(id(102));
    expect(planned.set.patch.logged_at_ms).toBe(1797872520000);
  });

  test('a set after midnight joins the session and keeps its day', () => {
    const log = new Log();
    log.log(new Date(2026, 11, 28, 23, 50).getTime());
    const set = log.log(new Date(2026, 11, 29, 0, 20).getTime());
    expect(set.sessionId).toBe(log.state.sessions[0]!.id);
    expect(log.state.sessions).toHaveLength(1);
    expect(log.state.sessions[0]!.day).toBe('2026-12-28');
  });

  // 00:30 in Stockholm is 23:30 the day before in UTC: the session is the local day's.
  test('a set logged after local midnight belongs to the new day', () => {
    const log = new Log();
    log.log(new Date(2026, 11, 24, 0, 30).getTime());
    expect(log.state.sessions[0]!.day).toBe('2026-12-24');
  });
});

describe('count_sets_done and get_logged_exercise_ids', () => {
  test('set numbers count visible sets', () => {
    const log = new Log();
    const first = log.log(T);
    log.log(T + 1000, { exerciseId: PRESS });
    expect(log.log(T + 2000).setNo).toBe(2);
    expect(countSetsDone(log.state, first.sessionId, CURL)).toBe(2);
    log.changeSet(2, { hidden: true });
    expect(countSetsDone(log.state, first.sessionId, CURL)).toBe(1);
    expect(log.log(T + 3000).setNo).toBe(2);
  });

  test('logged exercises in first-logged order', () => {
    const log = new Log();
    const first = log.log(T);
    log.log(T + 1000, { exerciseId: PRESS });
    log.log(T + 2000);
    log.log(T + 3000, { routineId: ROUTINE_B, exerciseId: PRESS }); // another session
    // Whatever order the records came in.
    log.state = { ...log.state, sets: [...log.state.sets].reverse() };
    expect(loggedExerciseIds(log.state, first.sessionId)).toEqual([CURL, PRESS]);
    log.changeSet(2, { hidden: true }); // the press is undone: it stays listed, to be logged again
    expect(loggedExerciseIds(log.state, first.sessionId)).toEqual([CURL, PRESS]);
    expect(countSetsDone(log.state, first.sessionId, PRESS)).toBe(0);
  });

  test('what UNDO hides is the last visible set of the exercise in the session', () => {
    const log = new Log();
    const first = log.log(T);
    const second = log.log(T + 1000);
    log.log(T + 2000, { exerciseId: PRESS });
    expect(lastSetOf(log.state, first.sessionId, CURL)?.id).toBe(second.id);
    log.changeSet(1, { hidden: true });
    expect(lastSetOf(log.state, first.sessionId, CURL)?.id).toBe(first.id);
    expect(lastSetOf(log.state, first.sessionId, ROW)).toBeNull();
  });
});

describe('counted sessions and sets', () => {
  test("the session's last counted set, of any exercise", () => {
    const log = new Log();
    const first = log.log(T);
    const second = log.log(T + 1000, { exerciseId: PRESS });
    log.log(T + 2000, { routineId: ROUTINE_B }); // another session
    log.state = { ...log.state, sets: [...log.state.sets].reverse() };
    expect(lastCountedSetOf(log.state, first.sessionId)?.id).toBe(second.id);
    log.changeSet(1, { hidden: true }); // the press, as the sets are reversed
    expect(lastCountedSetOf(log.state, first.sessionId)?.id).toBe(first.id);
    log.changeSet(2, { hidden: true });
    expect(lastCountedSetOf(log.state, first.sessionId)).toBeNull();
  });

  test('a session whose only set was undone is not running', () => {
    const log = new Log();
    log.log(T);
    expect(log.running(T + 1000)).toBe(log.state.sessions[0]!.id);
    log.changeSet(0, { hidden: true });
    expect(log.running(T + 1000)).toBeNull();
    expect(log.plan(T + 1000).session).not.toBeNull();
    expect(isSessionCounted(log.state, log.state.sessions[0]!)).toBe(true);
    expect(isSetCounted(log.state, log.state.sets[0]!)).toBe(false);
  });

  test('the newest session is the running one', () => {
    const log = new Log();
    log.log(T);
    const second = log.log(T + 1000, { routineId: ROUTINE_B });
    expect(log.running(T + 2000)).toBe(second.sessionId);
    expect(log.running(T + 1000 + GAP)).toBeNull();
  });

  test('a hidden session counts again after a later set', () => {
    const log = new Log();
    log.log(T);
    log.log(T + 1000);
    const hiddenAt = T + 5000;
    log.changeSession(0, { hidden: true, changedAtMs: hiddenAt });
    const counted = () => isSessionCounted(log.state, log.state.sessions[0]!);

    expect(counted()).toBe(false);
    expect(isSetCounted(log.state, log.state.sets[0]!)).toBe(false);
    expect(log.running(T + 6000)).toBeNull();

    log.changeSet(1, { changedAtMs: hiddenAt - 1 });
    expect(counted()).toBe(false);

    log.changeSet(1, { changedAtMs: hiddenAt + 1 });
    expect(counted()).toBe(true);
    expect(isSetCounted(log.state, log.state.sets[0]!)).toBe(true);
    expect(log.running(T + 6000)).toBe(log.state.sessions[0]!.id);

    log.changeSet(1, { hidden: true }); // the later change was a delete
    expect(counted()).toBe(false);
  });

  test('a set without its session does not count', () => {
    const log = new Log();
    log.log(T);
    log.state = { ...log.state, sessions: [] };
    expect(isSetCounted(log.state, log.state.sets[0]!)).toBe(false);
    expect(log.running(T + 1000)).toBeNull();
  });
});

describe('get_prefill', () => {
  const rowsOf = (s: Snapshot) => sessionRows(s, routine(ROUTINE_A, [item(CURL, 3, 8)]), -1, null);

  test('per set number', () => {
    const log = new Log();
    log.log(T - 100 * GAP, { weightG: 20000, reps: 5 }); // an older session
    log.log(T, { weightG: 15000, reps: 10, routineId: ROUTINE_B }); // last time, in another routine
    log.log(T + 1000, { weightG: 14000, reps: 9, routineId: ROUTINE_B });
    log.log(T + 2000, { weightG: 30000, reps: 1, routineId: ROUTINE_B, exerciseId: PRESS });
    const at = (current: string | null, setNumber: number) =>
      prefill(log.state, rowsOf(log.state)[0]!, current, setNumber);

    expect(at(null, 1)).toEqual({ weightG: 15000, reps: 10 });
    expect(at(null, 2).weightG).toBe(14000);
    expect(at(null, 3)).toEqual({ weightG: 14000, reps: 9 }); // it had fewer: its last set

    // The running session is not "last time", whatever was logged in it.
    const today = log.log(T + 3 * GAP, { weightG: 17000, reps: 7 });
    expect(at(today.sessionId, 1).weightG).toBe(15000);
    expect(at(today.sessionId, 2).weightG).toBe(14000);

    log.changeSet(2, { hidden: true }); // hidden sets carry nothing
    expect(at(today.sessionId, 2).weightG).toBe(15000);
  });

  test('before the first session', () => {
    const log = new Log();
    const row = rowsOf(log.state)[0]!;
    expect(prefill(log.state, row, null, 1)).toEqual({ weightG: 5000, reps: 8 });
    // Without a routine the row has the exercise's own reps.
    log.log(T);
    const own = sessionRows(log.state, null, -1, log.state.sessions[0]!.id)[0]!;
    expect(prefill(emptyState(), own, null, 1).reps).toBe(12);

    // Only this session has the exercise: its previous set.
    log.log(T + 500, { weightG: 6000, reps: 11 });
    const last = log.log(T + 1000, { weightG: 7000, reps: 6 });
    expect(prefill(log.state, row, last.sessionId, 3)).toEqual({ weightG: 7000, reps: 6 });
  });

  test('a hidden newest set gives way to the one before', () => {
    const log = new Log();
    const older = log.log(T, { weightG: 6000, reps: 11 });
    log.log(T + 1000, { weightG: 7000, reps: 6, routineId: ROUTINE_B });
    log.changeSet(1, { hidden: true });
    expect(log.running(T + 2000)).toBe(older.sessionId);
    expect(prefill(log.state, rowsOf(log.state)[0]!, null, 1).weightG).toBe(6000);
  });
});

describe('the list and the selected exercise', () => {
  const two = routine(
    ROUTINE_B,
    [item(PRESS), { variant_block: true }],
    [[item(CURL, 2, 8, 45)], [item(ROW, 5, 5, 120)]],
  );
  const short = (s: Snapshot, r: Routine | null, variant: number, sessionId: string | null) =>
    sessionRows(s, r, variant, sessionId).map((row) => [row.exercise.id, row.tag, row.done, row.sets]);

  test("the routine's items on the variant, the variant's tagged", () => {
    expect(short(emptyState(), two, 0, null)).toEqual([[PRESS, null, 0, 3], [CURL, 'B1', 0, 2]]);
    expect(short(emptyState(), two, -1, null)).toEqual([[PRESS, null, 0, 3]]);
  });

  test("another variant's logged exercise stays in the rows with its tag", () => {
    const log = new Log();
    const set = log.log(T, { routineId: ROUTINE_B, variantIndex: 0 });
    expect(short(log.state, two, 1, set.sessionId)).toEqual([
      [PRESS, null, 0, 3],
      [ROW, 'B2', 0, 5],
      [CURL, 'B1', 1, 2],
    ]);
  });

  test('a logged exercise the routine no longer names stays, at its own numbers', () => {
    const log = new Log();
    const set = log.log(T, { routineId: ROUTINE_B, exerciseId: ROW });
    const without = routine(ROUTINE_B, [item(PRESS)]);
    expect(short(log.state, without, -1, set.sessionId)).toEqual([[PRESS, null, 0, 3], [ROW, null, 1, 3]]);
  });

  test('a deleted exercise is offered no more', () => {
    const state = emptyState();
    state.exercises = [{ ...EXERCISES[0]!, hidden: true }, EXERCISES[1]!];
    expect(short(state, two, 0, null)).toEqual([[PRESS, null, 0, 3]]);
  });

  test('no routine, or nothing of it to show: what the session logged', () => {
    const log = new Log();
    const set = log.log(T, { exerciseId: PRESS });
    log.log(T + 1000);
    const expected = [[PRESS, null, 1, 3], [CURL, null, 1, 4]];
    expect(short(log.state, null, -1, set.sessionId)).toEqual(expected);
    expect(short(log.state, routine(ROUTINE_A, []), -1, set.sessionId)).toEqual(expected);
    expect(sessionRows(log.state, null, -1, set.sessionId)[1]).toMatchObject({ reps: 12, restS: 60 });
    expect(sessionRows(log.state, null, -1, null)).toEqual([]);
  });

  test('the tapped one is selected, else the first with sets left, else the first', () => {
    const rows = sessionRows(emptyState(), two, 0, null);
    expect(findSelected(rows, CURL)).toBe(1);
    expect(findSelected(rows, ROW)).toBe(0);
    expect(findSelected([{ ...rows[0]!, done: 3 }, rows[1]!], null)).toBe(1);
    expect(findSelected([{ ...rows[0]!, done: 3 }, { ...rows[1]!, done: 2 }], null)).toBe(0);
    expect(findSelected([], null)).toBe(0);
  });

  test("the rest is the routine's, whichever variant, else the exercise's own", () => {
    expect(restOf(emptyState(), two, 0, CURL)).toBe(45);
    expect(restOf(emptyState(), two, 0, ROW)).toBe(120);
    expect(restOf(emptyState(), null, -1, CURL)).toBe(60);
    expect(restOf(emptyState(), null, -1, id(99))).toBe(0);
  });
});

describe('get_rest', () => {
  const rest = (restS: number, afterMs: number) => restView(T + restS * 1000, restS * 1000, T + afterMs);

  test('counts down', () => {
    expect(rest(90, 38_000)).toEqual({ shown: true, over: false, seconds: 52, permille: 422 });
    expect(rest(90, 38_500).seconds).toBe(52); // a started second still counts
    expect(rest(90, 0).seconds).toBe(90);
  });

  test('counts up when over', () => {
    expect(rest(90, 98_000)).toEqual({ shown: true, over: true, seconds: 8, permille: 1000 });
    expect(rest(90, 90_000)).toMatchObject({ over: true, seconds: 0 });
  });

  test('extra time moves the end', () => {
    expect(rest(90 + REST_STEP_MS / 1000, 98_000)).toMatchObject({ over: false, seconds: 52, permille: 653 });
  });

  test('hidden long after the end', () => {
    expect(rest(90, 689_000)).toMatchObject({ shown: true, seconds: 599 });
    expect(rest(90, 690_000).shown).toBe(false);
    expect(rest(150, 690_000).shown).toBe(true);
  });

  test('a clock set back, and no rest', () => {
    expect(rest(90, -5000).seconds).toBe(90);
    expect(rest(0, 0)).toMatchObject({ over: true, permille: 1000 });
  });

  test('the legacy rest.ends_at_ms counts only for the last set, and only above the rest', () => {
    const log = new Log();
    const first = log.log(T);
    const session = log.state.sessions[0]!;
    expect(restEndMs(first, session, 90, [])).toBe(T + 90_000);
    const longer = { ...session, rest: { setId: first.id, endsAtMs: T + 150_000 } };
    expect(restEndMs(first, longer, 90, [])).toBe(T + 150_000);
    expect(restEndMs(log.log(T + 100_000), longer, 90, [])).toBe(T + 190_000);
    const shorter = { ...session, rest: { setId: first.id, endsAtMs: T + 30_000 } };
    expect(restEndMs(first, shorter, 90, [])).toBe(T + 90_000);
  });
});

test('correction hides the old set and adds one that corrects it', () => {
  const data = {
    session_id: id(7),
    exercise_id: CURL,
    set_no: 2,
    weight_g: 60000,
    reps: 8,
    logged_at_ms: T,
    future: { x: 1 },
  };
  const old = value<LoggedSet>(record('set', id(8), data));
  expect(correction(old, 62500, 7, () => id(9))).toEqual([
    { id: id(8), kind: 'set', patch: {}, hidden: true },
    { id: id(9), kind: 'set', patch: { ...data, weight_g: 62500, reps: 7, corrects: id(8) } },
  ]);
});

// The shared live state fixture (L1-L7), as the server and the board run it.
describe('live state', () => {
  interface FixtureRecord {
    id: string;
    kind: string;
    changed_at_ms: number;
    hidden?: boolean;
    data: Record<string, unknown>;
  }
  // eslint-disable-next-line @typescript-eslint/no-explicit-any
  type Any = any;
  const fixture: Any = JSON.parse(
    readFileSync(resolve(process.cwd(), '../../protocol/fixtures/live-state.json'), 'utf8'),
  );
  const hex = (prefix: string, n: number) => prefix + n.toString(16).padStart(32 - prefix.length, '0');
  const T0 = 1797872520000;

  /** The fixture's base records, a settings record with the gap, then `own`: each id's last version kept. */
  function world(own: FixtureRecord[], gapMin = 120): Snapshot {
    const all: FixtureRecord[] = [
      ...(fixture.base_records as FixtureRecord[]),
      { id: hex('f', 1), kind: 'settings', changed_at_ms: 1, data: { weekly_target: 2, session_gap_min: gapMin } },
      ...own,
    ];
    const byId = new Map<string, PulledRecord>();
    all.forEach((r, n) =>
      byId.set(r.id, { ...r, hidden: r.hidden ?? false, approx: false, writer: 'd1'.repeat(16), change_no: n + 1 }),
    );
    return buildSnapshot(byId.values());
  }
  const session = (n: number, routineId: string | null, startedAtMs: number, rest: unknown = null): FixtureRecord => ({
    id: hex('5', n),
    kind: 'session',
    changed_at_ms: startedAtMs,
    data: { routine_id: routineId, variant: null, started_at_ms: startedAtMs, day: '2026-12-21', ...(rest ? { rest } : {}) },
  });
  const set = (setId: string, sessionId: string, exerciseId: string, at: number, hidden = false): FixtureRecord => ({
    id: setId,
    kind: 'set',
    changed_at_ms: at,
    hidden,
    data: { session_id: sessionId, exercise_id: exerciseId, set_no: 1, weight_g: 50000, reps: 10, logged_at_ms: at },
  });

  test("the protocol fixture's state cases", () => {
    for (const c of fixture.state_cases as Any[]) {
      expect(liveStateOf(world(c.records, c.gap_min), c.now_ms), c.name).toEqual(camel(c.session));
    }
  });

  test("the protocol fixture's end cases", () => {
    const e1 = hex('e', 1);
    for (const c of fixture.end_cases as Any[]) {
      const own: FixtureRecord[] = [
        {
          id: e1,
          kind: 'exercise',
          changed_at_ms: 1,
          data: { name: 'Bench', primary: 'chest', secondary: [], equipment: 'barbell', sets: 3, reps: 10, rest_s: c.rest_s },
        },
        session(1, null, T0, c.legacy),
      ];
      let last = 0;
      for (const s of c.sets as Any[]) {
        if (!s.hidden) last = Math.max(last, s.logged_at_ms);
        own.push(set(s.id, hex('5', 1), e1, s.logged_at_ms, s.hidden));
      }
      const changes = [...(c.changes as Any[])].sort((a, b) => a.changed_at_ms - b.changed_at_ms);
      for (const ch of changes) {
        own.push({
          id: ch.id,
          kind: 'rest_change',
          changed_at_ms: ch.changed_at_ms,
          hidden: ch.hidden,
          data: { session_id: ch.session_id, set_id: ch.set_id, add_ms: ch.add_ms },
        });
      }
      expect(liveStateOf(world(own), last + 1)?.rest?.endsAtMs ?? null, c.name).toBe(c.end_ms);
    }
  });

  test("the protocol fixture's order cases", () => {
    for (const c of fixture.order_cases as Any[]) {
      const own = [session(1, null, T0), ...(c.sets as Any[]).map((s) => set(s.id, hex('5', 1), hex('e', 1), s.logged_at_ms))];
      expect(liveStateOf(world(own), T0 + 10)?.lastSet.id, c.name).toBe(c.last_id);
    }
  });

  test("the protocol fixture's next cases", () => {
    for (const c of fixture.next_cases as Any[]) {
      const rows = (c.rows as Any[]).map((r) => ({ exerciseId: r.exercise_id, done: r.done, sets: r.sets, hidden: r.hidden }));
      expect(nextExerciseId(rows, c.last_exercise_id), c.name).toBe(c.next);
    }
  });

  test("the protocol fixture's twin cases", () => {
    for (const c of fixture.twin_cases as Any[]) {
      const own = (c.sessions as Any[]).flatMap((s, i): FixtureRecord[] => [
        { ...session(0, s.routine_id, s.started_at_ms), id: s.id, changed_at_ms: 0, data: { routine_id: s.routine_id, variant: 1, started_at_ms: s.started_at_ms, day: '2026-12-21' } },
        set(hex('5e', i + 1), s.id, hex('e', 1), s.last_set_ms),
      ]);
      const got = liveStateOf(world(own, c.gap_min), c.now_ms);
      expect(got?.id, c.name).toBe(c.canonical_id);
      expect(got?.twins, c.name).toEqual(c.twins);
    }
  });

  test("the protocol fixture's join cases", () => {
    for (const c of fixture.join_cases as Any[]) {
      const live = c.live === null ? null : ({ ...camel({ ...c.live }) } as Any);
      expect(sessionToJoin(live, c.running_of_routine, c.routine_id), c.name).toBe(c.joins);
    }
  });

  test('rest view: the readout cases', () => {
    for (const c of fixture.readout_cases as Any[]) {
      const view = restView(c.end_ms, c.total_s * 1000, c.now_ms);
      expect(view.shown, c.name).toBe(c.shown);
      if (!view.shown) continue;
      expect(view, c.name).toEqual({ shown: true, over: c.over, seconds: c.seconds, permille: c.permille });
    }
  });

  test("restOf: a hidden exercise keeps its routine entry's rest", () => {
    const s = world([
      {
        id: hex('e', 1),
        kind: 'exercise',
        changed_at_ms: 9,
        hidden: true,
        data: { name: 'Bench', primary: 'chest', secondary: [], equipment: 'barbell', sets: 3, reps: 10, rest_s: 30 },
      },
    ]);
    const routineA = s.routines.find((r) => r.id === hex('a', 1))!;
    expect(restOf(s, routineA, 0, hex('e', 1))).toBe(90);
    expect(restOf(s, null, -1, hex('e', 1))).toBe(30);
  });

  /** snake_case keys to camelCase, deeply. */
  function camel(value: Any): Any {
    if (Array.isArray(value)) return value.map(camel);
    if (value === null || typeof value !== 'object') return value;
    return Object.fromEntries(
      Object.entries(value).map(([k, v]) => [k.replace(/_([a-z])/g, (_, c: string) => c.toUpperCase()), camel(v)]),
    );
  }
});
