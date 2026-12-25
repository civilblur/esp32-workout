/** What the dashboard says about the last session, this week and the year. */
import type { TrainingDaysReply } from '../api/types';
import { countedSessions, isSetCounted } from './counted';
import { addDays, daysBetween, isoWeek, weekStart } from './days';
import type { LoggedSet } from './records';
import type { Snapshot } from './replica';
import { variantName } from './suggestion';

export interface LastSession {
  sessionId: string;
  day: string;
  daysAgo: number;
  routineName: string | null;
  variantName: string | null;
}

/** The counted session with a counted set of the newest day, on one day the one with the latest set. */
export function lastSession(s: Snapshot, today: string): LastSession | null {
  const lastSetMs = new Map<string, number>();
  for (const set of s.sets) {
    if (!isSetCounted(s, set)) continue;
    lastSetMs.set(set.sessionId, Math.max(lastSetMs.get(set.sessionId) ?? 0, set.loggedAtMs));
  }
  const newest = countedSessions(s)
    .flatMap((session) => {
      const setMs = lastSetMs.get(session.id);
      // A counted session has a day.
      return setMs === undefined ? [] : [{ session, day: session.day!, setMs }];
    })
    .sort((a, b) => a.day.localeCompare(b.day) || a.setMs - b.setMs)
    .at(-1);
  if (!newest) return null;

  const { session, day } = newest;
  // A routine deleted since still names what was done.
  const routine = s.routines.find((r) => r.id === session.routineId);
  return {
    sessionId: session.id,
    day,
    daysAgo: Math.max(0, daysBetween(day, today)),
    routineName: routine?.name ?? null,
    variantName: routine && session.variant !== null ? variantName(routine, session.variant - 1) : null,
  };
}

export interface RunningSession {
  sessionId: string;
  routineId: string | null;
  /** From 0; -1 for none. */
  variantIndex: number;
  /** Its sets that are not hidden, as the device counts them. */
  setCount: number;
  /** When it stops running without another set. */
  endsAtMs: number;
}

/**
 * GLOSSARY "Running session": the session of the newest counted set while that set is less than the settings' session
 * gap old (the device's `find_running_session` and `make_running_summary`).
 */
export function runningSession(s: Snapshot, nowMs: number): RunningSession | null {
  let newest: LoggedSet | null = null;
  for (const set of s.sets) {
    if (isSetCounted(s, set) && (newest === null || set.loggedAtMs >= newest.loggedAtMs)) newest = set;
  }
  const gapMs = s.settings.sessionGapMin * 60_000;
  if (newest === null || nowMs - newest.loggedAtMs >= gapMs) return null;
  const session = s.sessions.find((each) => each.id === newest.sessionId);
  if (session === undefined) return null;
  const sets = s.sets.filter((set) => !set.hidden && set.sessionId === session.id);
  return {
    sessionId: session.id,
    routineId: session.routineId,
    variantIndex: session.variant === null ? -1 : session.variant - 1,
    setCount: sets.length,
    // The newest counted set, not the newest set: an uncounted one keeps nothing running.
    endsAtMs: newest.loggedAtMs + gapMs,
  };
}

export function thisWeek(reply: TrainingDaysReply, today: string): { count: number; target: number } {
  const monday = weekStart(today);
  return { count: reply.weeks.find((week) => week.start === monday)?.count ?? 0, target: reply.target };
}

/** A week is of the ISO year of its Thursday. */
const isoYear = (monday: string) => addDays(monday, 3).slice(0, 4);

/**
 * The ISO year's weeks before today's, and how many of them were fulfilled. Every such week counts, those before
 * training began too. Ask the stats for `all` for this count: `1y` is 52 weeks with the current one, so in week 53 it
 * lacks week 1.
 */
export function fulfilledThisYear(reply: TrainingDaysReply, today: string): { fulfilled: number; weeks: number } {
  const monday = weekStart(today);
  const past = reply.weeks.filter((week) => week.start < monday && isoYear(week.start) === isoYear(monday));
  return { fulfilled: past.filter((week) => week.fulfilled).length, weeks: isoWeek(today) - 1 };
}
