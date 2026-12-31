/**
 * The session page's rules: the port of the device's `session/src/model/session_rules.cpp`, `rest_timer.cpp` and the
 * rules of `app/src/ui/session_controller.cpp`. Every time is the caller's `nowMs` (the server's time).
 */
import { isReadableExercise, isSetCounted } from './counted';
import { localDay } from './days';
import { isId, newId } from './ids';
import type { Exercise, ExerciseItem, LoggedSet, RestChange, Routine, Session } from './records';
import type { Snapshot } from './replica';
import { sessionItems, variantName } from './suggestion';
import { runningSession } from './summary';

export const WEIGHT_STEP_G = 250;
export const MAX_WEIGHT_G = 500_000;
export const MAX_REPS = 100;
export const REST_STEP_MS = 60_000;
/** How long past its end a rest is still shown. */
export const MAX_OVER_S = 599;
/** How long LOG SET is inert after a set, so a double tap logs one. */
export const LOG_HOLD_MS = 1000;

export interface SessionRow {
  exercise: Exercise;
  sets: number;
  reps: number;
  restS: number;
  /** The variant's name (`B1`) for an exercise of a variant. */
  tag: string | null;
  done: number;
}

/**
 * A session, or a session with its twins (L1; the shown live state's `id` and `twins`): their sets count as one
 * session's.
 */
export type SessionGroup = string | readonly string[];
const isOfGroup = (group: SessionGroup, sessionId: string) =>
  typeof group === 'string' ? group === sessionId : group.includes(sessionId);

/** L2: by logged time, then id; on every device alike. */
function isLoggedBefore(a: LoggedSet, b: LoggedSet): number {
  return a.loggedAtMs - b.loggedAtMs || (a.id < b.id ? -1 : a.id > b.id ? 1 : 0);
}

// A snapshot never changes: its sets are ordered once.
const ordered = new WeakMap<Snapshot, readonly LoggedSet[]>();

/** The sets in the order they were logged (L2), hidden ones included. Not to be changed. */
function setsOf(s: Snapshot): readonly LoggedSet[] {
  let found = ordered.get(s);
  if (found === undefined) {
    found = [...s.sets].sort(isLoggedBefore);
    ordered.set(s, found);
  }
  return found;
}

/** A deleted exercise is offered no more; the sets it has still count. */
function findOffered(s: Snapshot, exerciseId: string): Exercise | undefined {
  return s.exercises.find((e) => e.id === exerciseId && !e.hidden && isReadableExercise(e));
}

/**
 * The routine's items on that variant, then this session's exercises not among them (another variant's, with its tag),
 * so no logged set drops out of view. Without a routine, or with nothing of it to show: what the session logged, in the
 * order first logged, at each exercise's own numbers.
 */
export function sessionRows(
  s: Snapshot,
  routine: Routine | null,
  variantIndex: number,
  sessionId: SessionGroup | null,
): SessionRow[] {
  const rows: SessionRow[] = [];
  const add = (exerciseId: string, item: ExerciseItem | null, tag: string | null) => {
    const exercise = findOffered(s, exerciseId);
    if (!exercise) return;
    const { sets, reps, restS } = item ?? exercise;
    const done = sessionId === null ? 0 : countSetsDone(s, sessionId, exerciseId);
    rows.push({ exercise, sets, reps, restS, tag, done });
  };
  const logged = sessionId === null ? [] : loggedExerciseIds(s, sessionId);

  if (routine) {
    const variant = routine.variants[variantIndex] ?? [];
    for (const item of sessionItems(routine, variantIndex)) {
      add(item.exerciseId, item, variant.includes(item) ? variantName(routine, variantIndex) : null);
    }
  }
  if (!routine || rows.length === 0) {
    for (const id of logged) add(id, null, null);
    return rows;
  }
  const listed = new Set(rows.map((row) => row.exercise.id));
  for (const id of logged) {
    if (listed.has(id)) continue;
    // From the first variant that names it; the routine may no longer name it at all.
    const named = routine.variants.flatMap((items, at) => items.map((item) => ({ item, at })));
    const found = named.find(({ item }) => item.exerciseId === id);
    add(id, found?.item ?? null, found ? variantName(routine, found.at) : null);
  }
  return rows;
}

/** The row tapped, else the first with sets left, else the first (`find_selected`). */
export function findSelected(rows: SessionRow[], tappedId: string | null): number {
  const tapped = rows.findIndex((row) => row.exercise.id === tappedId);
  if (tapped >= 0) return tapped;
  return Math.max(0, rows.findIndex((row) => row.done < row.sets));
}

/**
 * What the form starts at (`get_prefill`): set `setNumber` of the newest other session with this exercise (its last set
 * when it had fewer), else this session's previous set of it, else the exercise's weight with the row's reps.
 */
export function prefill(
  s: Snapshot,
  row: SessionRow,
  sessionId: SessionGroup | null,
  setNumber: number,
): { weightG: number; reps: number } {
  const sets = setsOf(s).filter((set) => set.exerciseId === row.exercise.id);
  const counted = sets.filter((set) => isSetCounted(s, set));
  const other = counted.findLast((set) => sessionId === null || !isOfGroup(sessionId, set.sessionId));
  // Every visible set of a counted session counts.
  const source = other
    ? (sets.findLast((set) => !set.hidden && set.sessionId === other.sessionId && set.setNo === setNumber) ?? other)
    : counted.at(-1);
  return source ? { weightG: source.weightG, reps: source.reps } : { weightG: row.exercise.weightG, reps: row.reps };
}

export function countSetsDone(s: Snapshot, sessionId: SessionGroup, exerciseId: string): number {
  return s.sets.filter((set) => !set.hidden && isOfGroup(sessionId, set.sessionId) && set.exerciseId === exerciseId)
    .length;
}

/** In first-logged order. Undone sets too: an exercise whose only set was undone stays, to be logged again. */
export function loggedExerciseIds(s: Snapshot, sessionId: SessionGroup): string[] {
  return [...new Set(setsOf(s).flatMap((set) => (isOfGroup(sessionId, set.sessionId) ? [set.exerciseId] : [])))];
}

export interface LogSetRequest {
  routineId: string | null;
  /** From 0; -1 for none. */
  variantIndex: number;
  exerciseId: string;
  weightG: number;
  reps: number;
  /**
   * The session to join, decided by the shown live state (`sessionToJoin`; `null`: a new one). Without it: the running
   * session when its routine is the request's.
   */
  joinSessionId?: string | null;
  /** The joined session's twins, when it is the shown session: the set's number counts their sets too. */
  twins?: readonly string[];
}

/** A record to enqueue; a new one's patch is its whole data. */
export interface NewRecord {
  id: string;
  kind: 'set' | 'session' | 'rest_change';
  patch: Record<string, unknown>;
}

/**
 * The records that log a set (`plan_log_set`): it joins the running session of the same routine, else it starts one,
 * whose day is the local date of `nowMs`.
 */
export function planLogSet(
  s: Snapshot,
  request: LogSetRequest,
  nowMs: number,
  makeId: () => string = newId,
): { session: NewRecord | null; set: NewRecord } {
  const running = request.joinSessionId === undefined ? runningSession(s, nowMs) : null;
  const joined =
    request.joinSessionId !== undefined
      ? request.joinSessionId
      : running && running.routineId === request.routineId
        ? running.sessionId
        : null;
  const session: NewRecord | null =
    joined === null
      ? {
          id: makeId(),
          kind: 'session',
          patch: {
            routine_id: request.routineId,
            variant: request.variantIndex < 0 ? null : request.variantIndex + 1,
            started_at_ms: nowMs,
            day: localDay(nowMs),
          },
        }
      : null;
  const sessionId = joined ?? session!.id;
  // A joined session counts with its twins (L5).
  const group = [sessionId, ...(joined === null ? [] : (request.twins ?? []))];
  const set: NewRecord = {
    id: makeId(),
    kind: 'set',
    patch: {
      session_id: sessionId,
      exercise_id: request.exerciseId,
      set_no: countSetsDone(s, group, request.exerciseId) + 1,
      weight_g: request.weightG,
      reps: request.reps,
      logged_at_ms: nowMs,
    },
  };
  return { session, set };
}

/** The session's last counted set, of any exercise: the one its rest runs from (`restEndMs`). */
export function lastCountedSetOf(s: Snapshot, sessionId: string): LoggedSet | null {
  return setsOf(s).findLast((set) => set.sessionId === sessionId && isSetCounted(s, set)) ?? null;
}

/** The exercise's last visible set in the session: what UNDO hides. */
export function lastSetOf(s: Snapshot, sessionId: SessionGroup, exerciseId: string): LoggedSet | null {
  const last = setsOf(s).findLast(
    (set) => !set.hidden && isOfGroup(sessionId, set.sessionId) && set.exerciseId === exerciseId,
  );
  return last ?? null;
}

/**
 * L3's rest after a set of the exercise (`get_rest_s`): the routine's item at the variant, else any variant's entry,
 * else the exercise's own (hidden ones too); 0 when none is known.
 */
export function restOf(s: Snapshot, routine: Routine | null, variantIndex: number, exerciseId: string): number {
  const item =
    (routine ? sessionItems(routine, variantIndex) : []).find((each) => each.exerciseId === exerciseId) ??
    routine?.variants.flat().find((each) => each.exerciseId === exerciseId);
  return item?.restS ?? s.exercises.find((e) => e.id === exerciseId)?.restS ?? 0;
}

/** The records rules' ranges: a pushed record is never content-checked, so the end reads its numbers within them. */
export const MAX_REST_S = 600;
export const MIN_ADD_MS = 1000;
export const MAX_ADD_MS = 600_000;
const clamp = (value: number, low: number, high: number) => Math.min(Math.max(value, low), high);

/**
 * L3 (GLOSSARY "Rest end"): the set's time, plus its rest, plus every shown rest change for it (`changes`: newest
 * versions); the legacy `rest` of the set's own session counts only above that, and only while it names the set.
 */
export function restEndMs(last: LoggedSet, ownSession: Session, restS: number, changes: RestChange[]): number {
  let end = last.loggedAtMs + clamp(restS, 0, MAX_REST_S) * 1000;
  for (const change of changes) {
    if (!change.hidden && change.setId === last.id) end += clamp(change.addMs, MIN_ADD_MS, MAX_ADD_MS);
  }
  return ownSession.rest?.setId === last.id ? Math.max(end, ownSession.rest.endsAtMs) : end;
}

/** The live session state (the `live` message, camel-cased): the server's decision, L1-L7. */
export interface LiveState {
  dbId: string;
  changeNo: number;
  session: null | {
    id: string;
    twins: string[];
    routineId: string | null;
    variant: number | null;
    startedAtMs: number;
    endsAtMs: number;
    lastSet: { id: string; exerciseId: string; loggedAtMs: number };
    rest: null | { setId: string; endsAtMs: number; totalMs: number };
    next: null | { exerciseId: string; setNo: number };
  };
}

/** L1: a set at most this far ahead of now is a candidate. */
export const FUTURE_SLACK_MS = 60_000;
/** L1: the most recently started twins kept. */
export const MAX_TWINS = 8;
const DEFAULT_GAP_MIN = 120;

/** As the server reads a session for the decision: a `routine_id` only as an id, a `variant` only 1–9. */
const routineOf = (session: Session) => (isId(session.routineId) ? session.routineId : null);
const variantOf = (session: Session) =>
  session.variant !== null && session.variant >= 1 && session.variant <= MAX_VARIANTS ? session.variant : null;
const MAX_VARIANTS = 9;

/** L5: the last set's exercise while its row is open, else the first open row; null when none is open. */
export function nextExerciseId(
  rows: Array<{ exerciseId: string; done: number; sets: number; hidden: boolean }>,
  lastExerciseId: string,
): string | null {
  const isOpen = (row: (typeof rows)[number]) => !row.hidden && row.done < row.sets;
  return (rows.find((row) => row.exerciseId === lastExerciseId && isOpen(row)) ?? rows.find(isOpen))?.exerciseId ?? null;
}

/**
 * L1's joining: the live session when its routine is `routineId` (null matches null), else that routine's running
 * session, else null (a new session).
 */
export function sessionToJoin(
  live: LiveState['session'],
  runningOfRoutine: string | null,
  routineId: string | null,
): string | null {
  if (live && live.routineId === routineId) return live.id;
  return runningOfRoutine;
}

/** L1-L7 at `nowMs` over the snapshot, as the server decides it (`server/src/slices/live_session/index.rs`). */
export function liveStateOf(s: Snapshot, nowMs: number): LiveState['session'] {
  const gapMs = (s.settings.sessionGapMin > 0 ? s.settings.sessionGapMin : DEFAULT_GAP_MIN) * 60_000;
  const latest = nowMs + FUTURE_SLACK_MS;
  const sets = setsOf(s).filter((set) => set.loggedAtMs <= latest && isSetCounted(s, set));
  const last = sets.at(-1);
  if (!last || nowMs >= last.loggedAtMs + gapMs) return null; // L7
  const sessionOf = (id: string) => s.sessions.find((each) => each.id === id);
  const running = sessionOf(last.sessionId);
  if (!running) return null;

  // L1: the twins. Going back from the last set, a session's first set is its newest: its span's end.
  const runStart = running.startedAtMs ?? 0;
  const runEnd = last.loggedAtMs + gapMs;
  // The scan stops a gap before the running session's first set too (a start far in the past must not walk the whole
  // history); every side stops at the same place.
  const runFirst = sets.find((set) => set.sessionId === running.id)?.loggedAtMs ?? last.loggedAtMs;
  const floor = Math.max(runStart, runFirst - gapMs);
  const group: Session[] = [running];
  const seen = new Set([running.id]);
  for (let i = sets.length - 1; i >= 0; i--) {
    const set = sets[i]!;
    if (set.loggedAtMs + gapMs < floor) break;
    if (seen.has(set.sessionId)) continue;
    seen.add(set.sessionId);
    const other = sessionOf(set.sessionId);
    if (!other || routineOf(other) !== routineOf(running)) continue;
    if ((other.startedAtMs ?? 0) <= runEnd && runStart <= set.loggedAtMs + gapMs) group.push(other);
  }
  const started = (each: Session) => each.startedAtMs ?? 0;
  group.sort((a, b) => started(a) - started(b) || (a.id < b.id ? -1 : a.id > b.id ? 1 : 0));
  const canonical = group[0]!;
  const ids = new Set(group.map((each) => each.id));

  const done = new Map<string, number>();
  for (const set of sets) if (ids.has(set.sessionId)) done.set(set.exerciseId, (done.get(set.exerciseId) ?? 0) + 1);
  const doneOf = (exerciseId: string) => done.get(exerciseId) ?? 0;

  const variant = variantOf(canonical);
  const variantIndex = variant === null ? -1 : variant - 1;
  const routineId = routineOf(canonical);
  const routine = routineId === null ? null : (s.routines.find((r) => r.id === routineId) ?? null);
  const restS = restOf(s, routine, variantIndex, last.exerciseId);
  const end = restEndMs(last, running, restS, s.restChanges);

  let next: string | null = last.exerciseId;
  if (routine) {
    const rows = sessionItems(routine, variantIndex).map((item) => {
      const exercise = s.exercises.find((e) => e.id === item.exerciseId);
      return { exerciseId: item.exerciseId, done: doneOf(item.exerciseId), sets: item.sets, hidden: !exercise || exercise.hidden };
    });
    next = nextExerciseId(rows, last.exerciseId);
  }
  return {
    id: canonical.id,
    twins: group.slice(1).map((each) => each.id).slice(-MAX_TWINS),
    routineId,
    variant,
    startedAtMs: canonical.startedAtMs ?? 0,
    endsAtMs: runEnd,
    lastSet: { id: last.id, exerciseId: last.exerciseId, loggedAtMs: last.loggedAtMs },
    rest: end > last.loggedAtMs ? { setId: last.id, endsAtMs: end, totalMs: end - last.loggedAtMs } : null,
    next: next === null ? null : { exerciseId: next, setNo: doneOf(next) + 1 },
  };
}

export interface RestView {
  shown: boolean;
  over: boolean;
  /** Left, a started second counted; once over, the whole seconds past the end. */
  seconds: number;
  /** How much of the rest has passed, 0 to 1000. */
  permille: number;
}

/** The rest block at `nowMs` of a rest of `totalMs` that ends at `endMs` (`get_rest`). */
export function restView(endMs: number, totalMs: number, nowMs: number): RestView {
  const elapsedMs = Math.max(totalMs - (endMs - nowMs), 0); // the clock may have been set back
  if (elapsedMs < totalMs) {
    return {
      shown: true,
      over: false,
      seconds: Math.ceil((totalMs - elapsedMs) / 1000),
      permille: Math.floor((elapsedMs * 1000) / totalMs),
    };
  }
  const overS = Math.floor((elapsedMs - totalMs) / 1000);
  if (overS > MAX_OVER_S) return { shown: false, over: false, seconds: 0, permille: 0 };
  return { shown: true, over: true, seconds: overS, permille: 1000 };
}

/**
 * The two writes of a set correction, for one `enqueue`: the old set hidden with its data untouched, and a new set with
 * the same data but the new weight and reps, `corrects` naming the old one.
 */
export function correction(
  old: LoggedSet,
  weightG: number,
  reps: number,
  makeId: () => string = newId,
): Array<{ id: string; kind: 'set'; patch: Record<string, unknown>; hidden?: boolean }> {
  return [
    { id: old.id, kind: 'set', patch: {}, hidden: true },
    {
      id: makeId(),
      kind: 'set',
      patch: {
        ...old.raw,
        // As read, so a record that lacked one keeps its number and its time.
        set_no: old.setNo,
        logged_at_ms: old.loggedAtMs,
        weight_g: weightG,
        reps,
        corrects: old.id,
      },
    },
  ];
}
