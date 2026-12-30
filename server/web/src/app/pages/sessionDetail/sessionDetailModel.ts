/** What the session detail page shows of one logged session. */
import { isSessionCounted } from '../../../model/counted';
import { localDay, weekday } from '../../../model/days';
import type { Exercise, LoggedSet, Session } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { sessionItems, variantName } from '../../../model/suggestion';
import { copy } from '../../copy';
import { formatDayMonth, formatDayShort } from '../../dates';

export interface SetGroup {
  /** `null` when the records hold none. */
  exercise: Exercise | null;
  /** The variant's name (`A1`) for an exercise of a variant. */
  tag: string | null;
  sets: LoggedSet[];
  /**
   * Each set's number as shown: 1, 2, 3 … in the order shown, so two devices' sets with the same `set_no` (merged after
   * both were offline) are not both SET 2. A hidden set has a place of its own (HIDE renumbers no other row), unless a
   * later visible set has its `set_no`: then it was undone and logged again, and both read the same number.
   */
  numberOf: ReadonlyMap<string, number>;
}

function numbered(sets: LoggedSet[]): Map<string, number> {
  const numbers = new Map<string, number>();
  let n = 0;
  sets.forEach((set, at) => {
    const redone = set.hidden && sets.slice(at + 1).some((later) => !later.hidden && later.setNo === set.setNo);
    numbers.set(set.id, redone ? n + 1 : ++n);
  });
  return numbers;
}

/** The ids a visible set corrects, directly or through corrections of its own. */
function correctedIds(sets: LoggedSet[]): Set<string> {
  const byId = new Map(sets.map((set) => [set.id, set]));
  const corrected = new Set<string>();
  for (const set of sets) {
    if (set.hidden) continue;
    let id = set.corrects;
    while (id !== null && !corrected.has(id)) {
      corrected.add(id);
      id = byId.get(id)?.corrects ?? null;
    }
  }
  return corrected;
}

/** First logged first; a correction has its old set's time, and follows it, the original of them all first. */
function sortByLogged(sets: LoggedSet[]): LoggedSet[] {
  const byId = new Map(sets.map((set) => [set.id, set]));
  /** How many sets it corrects, one behind the other; never more than there are. */
  const depth = (set: LoggedSet) => {
    let n = 0;
    for (let id = set.corrects; id !== null && n < sets.length; id = byId.get(id)?.corrects ?? null) n++;
    return n;
  };
  return sets.sort((a, b) => a.loggedAtMs - b.loggedAtMs || depth(a) - depth(b));
}

function tagOf(s: Snapshot, session: Session, exerciseId: string): string | null {
  const routine = s.routines.find((held) => held.id === session.routineId);
  if (!routine) return null;
  const own = (session.variant ?? 0) - 1;
  const names = (at: number) => routine.variants[at]?.some((item) => item.exerciseId === exerciseId);
  if (names(own)) return variantName(routine, own);
  if (sessionItems(routine, -1).some((item) => item.exerciseId === exerciseId)) return null;
  const at = routine.variants.findIndex((_, i) => names(i));
  return at < 0 ? null : variantName(routine, at);
}

/**
 * The session's sets by exercise, in the order first logged. A hidden set is left out while a visible set corrects it.
 * `null` when the records hold no such session.
 */
export function sessionDetail(s: Snapshot, sessionId: string): { session: Session; groups: SetGroup[] } | null {
  const session = s.sessions.find((held) => held.id === sessionId);
  if (!session) return null;
  const sets = sortByLogged(s.sets.filter((set) => set.sessionId === sessionId));
  const corrected = correctedIds(sets);
  const groups = new Map<string, SetGroup>();
  for (const set of sets) {
    if (set.hidden && corrected.has(set.id)) continue;
    const group = groups.get(set.exerciseId);
    if (group) group.sets.push(set);
    else {
      const exercise = s.exercises.find((e) => e.id === set.exerciseId) ?? null;
      groups.set(set.exerciseId, {
        exercise,
        tag: tagOf(s, session, set.exerciseId),
        sets: [set],
        numberOf: new Map(),
      });
    }
  }
  return { session, groups: [...groups.values()].map((group) => ({ ...group, numberOf: numbered(group.sets) })) };
}

export interface SessionHead {
  /** `TUE 22 DEC`. */
  title: string;
  /** `Tue 22 Dec`, as the Stats log writes it. */
  date: string;
  /** The routine and its variant. */
  routine: string;
  /** Out of every count. */
  hidden: boolean;
}

export function sessionHead(s: Snapshot, session: Session): SessionHead {
  const words = copy.stats;
  // A session without a day is none to the counts; here it still says when it was.
  const day = session.day ?? localDay(session.startedAtMs ?? 0);
  const routine = s.routines.find((held) => held.id === session.routineId);
  const name = session.routineId === null ? words.free : (routine?.name ?? words.noValue);
  const variant = routine && session.variant !== null ? variantName(routine, session.variant - 1) : '';
  return {
    title: formatDayShort(day),
    date: `${copy.weekdays[weekday(day)]!} ${formatDayMonth(day)}`,
    routine: words.routineVariant(name, variant),
    hidden: session.day === null ? session.hidden : !isSessionCounted(s, session),
  };
}
