/**
 * The device tests' `history_test_support.h` for the web: the seeds or an empty state, and sessions logged into it at
 * Stockholm wall times (the tests run with `TZ=Europe/Stockholm`).
 */
import { localDay } from '../src/model/days';
import type { ExerciseItem, LoggedSet, MuscleGroup, Routine, Session } from '../src/model/records';
import type { Snapshot } from '../src/model/replica';
import { snapshotOf } from './snapshot';

export const decemberMs = (day: number, hour = 12, minute = 0) => new Date(2026, 11, day, hour, minute).getTime();

/** Ids that sort in the order they were made. */
const makeId = (n: number) => `ee${String(n).padStart(30, '0')}`;

const base = (id: string, changedAtMs = 0) => ({
  id,
  hidden: false,
  changeNo: 0,
  changedAtMs,
  extra: {},
  raw: {},
});

export const itemOf = (exerciseId: string): ExerciseItem => ({
  kind: 'exercise',
  exerciseId,
  sets: 3,
  reps: 10,
  restS: 90,
  extra: {},
});

/** The exercises of a session on that variant (-1: none), in list order; the device's `get_session_items`. */
function sessionItems(routine: Routine, variantIndex: number): ExerciseItem[] {
  const at = routine.items.findIndex((item) => item.kind === 'variant_block');
  const items = routine.items.filter((item) => item.kind === 'exercise');
  items.splice(at < 0 ? items.length : at, 0, ...(routine.variants[variantIndex] ?? []));
  return items;
}

/** A state a test changes; `snapshot()` gives what the rules read, a new one each time. */
export class TrainingLog {
  readonly state: Snapshot;

  constructor(state: Snapshot = snapshotOf()) {
    this.state = state;
  }

  /** No seed exercises, routines or rotation. */
  static bare(): TrainingLog {
    return new TrainingLog(snapshotOf({ exercises: [], routines: [], rotation: null }));
  }

  snapshot(): Snapshot {
    return { ...this.state };
  }

  addExercise(primary: MuscleGroup): string {
    const id = makeId(1000 + this.state.exercises.length);
    this.state.exercises.push({
      ...base(id),
      raw: { name: id },
      name: id,
      short: null,
      primary,
      secondary: [],
      equipment: 'machine',
      dumbbells: null,
      weightG: 0,
      sets: 3,
      reps: 10,
      restS: 90,
      note: '',
      picture: null,
      handleId: null,
    });
    return id;
  }

  /** A routine with one new exercise per group. */
  addRoutine(...groups: MuscleGroup[]): string {
    const id = makeId(2000 + this.state.routines.length);
    const items = groups.map((group) => itemOf(this.addExercise(group)));
    this.state.routines.push({ ...base(id), name: id, short: null, type: '', note: '', items, variants: [] });
    return id;
  }

  /** A session without sets; its day is the local day of `startedAtMs`. */
  addSession(startedAtMs: number, routineId: string | null = null, variantIndex = -1): Session {
    const session: Session = {
      ...base(makeId(3000 + this.state.sessions.length), startedAtMs),
      routineId,
      variant: variantIndex < 0 ? null : variantIndex + 1,
      startedAtMs,
      day: localDay(startedAtMs),
    };
    this.state.sessions.push(session);
    return session;
  }

  addSet(session: Session, exerciseId: string, loggedAtMs: number): LoggedSet {
    const set: LoggedSet = {
      ...base(makeId(4000 + this.state.sets.length), loggedAtMs),
      sessionId: session.id,
      exerciseId,
      setNo: 1,
      weightG: 0,
      reps: 10,
      loggedAtMs,
    };
    this.state.sets.push(set);
    return set;
  }

  /** A session of the routine with one set of every exercise of the variant. */
  addDone(routineId: string, variantIndex: number, atMs: number): Session {
    const session = this.addSession(atMs, routineId, variantIndex);
    const routine = this.state.routines.find((r) => r.id === routineId)!;
    for (const item of sessionItems(routine, variantIndex)) this.addSet(session, item.exerciseId, atMs);
    return session;
  }
}
