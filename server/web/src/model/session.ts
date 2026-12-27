/**
 * The session page's rules: the port of the device's `session/src/model/session_rules.cpp`, `rest_timer.cpp` and the
 * rules of `app/src/ui/session_controller.cpp`. Every time is the caller's `nowMs` (the server's time).
 */
import { isReadableExercise, isSetCounted } from './counted';
import { localDay } from './days';
import { newId } from './ids';
import type { Exercise, ExerciseItem, LoggedSet, Routine, Session } from './records';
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

/** The sets in the order they were logged, hidden ones included. */
function setsOf(s: Snapshot): LoggedSet[] {
  return [...s.sets].sort((a, b) => a.loggedAtMs - b.loggedAtMs);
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
  sessionId: string | null,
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
  sessionId: string | null,
  setNumber: number,
): { weightG: number; reps: number } {
  const sets = setsOf(s).filter((set) => set.exerciseId === row.exercise.id);
  const counted = sets.filter((set) => isSetCounted(s, set));
  const other = counted.findLast((set) => set.sessionId !== sessionId);
  // Every visible set of a counted session counts.
  const source = other
    ? (sets.findLast((set) => !set.hidden && set.sessionId === other.sessionId && set.setNo === setNumber) ?? other)
    : counted.at(-1);
  return source ? { weightG: source.weightG, reps: source.reps } : { weightG: row.exercise.weightG, reps: row.reps };
}

export function countSetsDone(s: Snapshot, sessionId: string, exerciseId: string): number {
  return s.sets.filter((set) => !set.hidden && set.sessionId === sessionId && set.exerciseId === exerciseId).length;
}

/** In first-logged order. Undone sets too: an exercise whose only set was undone stays, to be logged again. */
export function loggedExerciseIds(s: Snapshot, sessionId: string): string[] {
  return [...new Set(setsOf(s).flatMap((set) => set.sessionId === sessionId ? [set.exerciseId] : []))];
}

export interface LogSetRequest {
  routineId: string | null;
  /** From 0; -1 for none. */
  variantIndex: number;
  exerciseId: string;
  weightG: number;
  reps: number;
}

/** A record to enqueue; a new one's patch is its whole data. */
export interface NewRecord {
  id: string;
  kind: 'set' | 'session';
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
  const running = runningSession(s, nowMs);
  const joined = running && running.routineId === request.routineId ? running.sessionId : null;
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
  const set: NewRecord = {
    id: makeId(),
    kind: 'set',
    patch: {
      session_id: sessionId,
      exercise_id: request.exerciseId,
      set_no: countSetsDone(s, sessionId, request.exerciseId) + 1,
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
export function lastSetOf(s: Snapshot, sessionId: string, exerciseId: string): LoggedSet | null {
  const last = setsOf(s).findLast((set) => !set.hidden && set.sessionId === sessionId && set.exerciseId === exerciseId);
  return last ?? null;
}

/** The rest after a set of the exercise (`get_rest_s`): the routine's, whichever variant; else the exercise's own. */
export function restOf(s: Snapshot, routine: Routine | null, rows: SessionRow[], exerciseId: string): number {
  const row = rows.find((each) => each.exercise.id === exerciseId);
  if (row) return row.restS;
  const item = routine?.variants.flat().find((each) => each.exerciseId === exerciseId);
  return item?.restS ?? s.exercises.find((e) => e.id === exerciseId)?.restS ?? 0;
}

/** GLOSSARY "Rest end": where `+1 MIN` moved it, when that was after this set; else the set's time plus its rest. */
export function restEndMs(session: Session, last: LoggedSet, restS: number): number {
  return session.rest?.setId === last.id ? session.rest.endsAtMs : last.loggedAtMs + restS * 1000;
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
