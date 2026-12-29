/**
 * What stats, days and rules see (GLOSSARY "Counted"): the port of the device's
 * `history/src/model/training_state.cpp`, the same rule as the server's `slices/stats/history.rs`.
 */
import { EQUIPMENT, MUSCLE_GROUPS, type Exercise, type LoggedSet, type Session } from './records';
import type { Snapshot } from './replica';

interface Counted {
  /** The exercises that have a record the device can read, hidden ones included. */
  exercises: Set<string>;
  sessions: Set<string>;
}

const isOneOf = (all: readonly string[], value: unknown) => typeof value === 'string' && all.includes(value);

/**
 * Whether the device reads an exercise from the record at all (`decode_exercise`; the server's rule too). It is asked
 * of the stored data: the parsed fields would hold defaults.
 */
export function isReadableExercise({ raw }: Exercise): boolean {
  const { name, primary, secondary, equipment } = raw;
  return (
    typeof name === 'string' &&
    isOneOf(MUSCLE_GROUPS, primary) &&
    // Absent is none; anything else must be a list of groups.
    (secondary === undefined || (Array.isArray(secondary) && secondary.every((g) => isOneOf(MUSCLE_GROUPS, g)))) &&
    isOneOf(EQUIPMENT, equipment)
  );
}

// A snapshot never changes, so it is worked out once.
const cache = new WeakMap<Snapshot, Counted>();

function counted(s: Snapshot): Counted {
  let found = cache.get(s);
  if (found !== undefined) return found;
  const exercises = new Set(s.exercises.filter(isReadableExercise).map((e) => e.id));
  // A session without a day is none: neither the device nor the server can place it.
  const dated = new Map(s.sessions.flatMap((session) => (session.day === null ? [] : [[session.id, session]])));
  const sessions = new Set([...dated.values()].filter((session) => !session.hidden).map((session) => session.id));
  // R22: a set of a deleted session that changed after the delete brings the session back.
  for (const set of s.sets) {
    const session = dated.get(set.sessionId);
    if (session?.hidden && !set.hidden && set.changedAtMs > session.changedAtMs && exercises.has(set.exerciseId)) {
      sessions.add(session.id);
    }
  }
  found = { exercises, sessions };
  cache.set(s, found);
  return found;
}

export function isSessionCounted(s: Snapshot, session: Session): boolean {
  return counted(s).sessions.has(session.id);
}

export function isSetCounted(s: Snapshot, set: LoggedSet): boolean {
  const { exercises, sessions } = counted(s);
  return !set.hidden && exercises.has(set.exerciseId) && sessions.has(set.sessionId);
}

/** By id, as the device lists them. */
export function countedSessions(s: Snapshot): Session[] {
  const { sessions } = counted(s);
  return s.sessions.filter((session) => sessions.has(session.id)).sort((a, b) => (a.id < b.id ? -1 : 1));
}
