/**
 * The next routine and its reason (GLOSSARY "Suggestion"): the port of the device's
 * `suggestion/src/model/suggestion.cpp`, with its order of checks and its ties. Days are the browser's (W11), and "list
 * order" is the snapshot's.
 */
import { countedSessions, isReadableExercise } from './counted';
import { daysBetween, localDay, weekStart } from './days';
import type { ExerciseItem, MuscleGroup, Routine, Session } from './records';
import type { Snapshot } from './replica';

export type SuggestionReason =
  | { kind: 'next_in_rotation' }
  /** Core is due and the routine trains none. */
  | { kind: 'next_in_rotation_add_core' }
  /**
   * The one or two groups rested longest, the longest first, and the smaller of their calendar days since the session
   * that last trained them. A group never trained is not named.
   */
  | { kind: 'rested'; groups: MuscleGroup[]; days: number }
  /** The routine has no counted session. */
  | { kind: 'not_done_yet' }
  /** Picked over an equally rested routine for its core. */
  | { kind: 'core_due' }
  /** No rested group with a day count. */
  | { kind: 'none' };

export interface Suggestion {
  routineId: string;
  /** -1 without variants. */
  variantIndex: number;
  reason: SuggestionReason;
}

const RESTED_MS = 2 * 86_400_000; // GLOSSARY "Rested"
const CORE_PER_WEEK = 2; // GLOSSARY "Core due"

interface DoneSession {
  session: Session;
  lastSetMs: number;
}

/** The newest set of a muscle group as a primary one. */
interface GroupLast {
  setMs: number;
  /** Its session's day. */
  day: string;
}

/** What the counted sets say. */
interface Past {
  /** The counted sessions with a set, by id. */
  sessions: DoneSession[];
  groupLast: Map<MuscleGroup, GroupLast>;
  isCoreDue: boolean;
}

/** A routine with the variant it would be done with next. */
interface Candidate {
  routine: Routine;
  last: DoneSession | null;
  variantIndex: number;
  /** Primary, each once, in list order. */
  groups: MuscleGroup[];
}

function findShown(s: Snapshot, item: ExerciseItem) {
  return s.exercises.find((e) => e.id === item.exerciseId && !e.hidden && isReadableExercise(e));
}

const entries = (routine: Routine) => routine.items.filter((item) => item.kind === 'exercise');

/** Whether a session of it would have an exercise: the items or a variant name a visible one. */
export function isStartable(s: Snapshot, routine: Routine): boolean {
  return [entries(routine), ...routine.variants].some((items) => items.some((item) => findShown(s, item)));
}

/** The exercises of a session on that variant, in list order: the variant sits where the variant block is. */
export function sessionItems(routine: Routine, variantIndex: number): ExerciseItem[] {
  const items = entries(routine);
  const block = routine.items.findIndex((item) => item.kind === 'variant_block');
  items.splice(block < 0 ? items.length : block, 0, ...(routine.variants[variantIndex] ?? []));
  return items;
}

/** What a session on that variant trains, each group once; a group that is primary anywhere is not secondary. */
export function sessionMuscles(s: Snapshot, routine: Routine, variantIndex: number) {
  const trained = sessionItems(routine, variantIndex).flatMap((item) => findShown(s, item) ?? []);
  const primary = [...new Set(trained.flatMap((e) => e.primary ?? []))];
  const secondary = [...new Set(trained.flatMap((e) => e.secondary))].filter((group) => !primary.includes(group));
  return { primary, secondary };
}

function readPast(s: Snapshot, nowMs: number): Past {
  const counted = new Map(countedSessions(s).map((session) => [session.id, session]));
  const exercises = new Map(s.exercises.filter(isReadableExercise).map((e) => [e.id, e]));
  const monday = weekStart(localDay(nowMs));
  const done = new Map<string, DoneSession>();
  const groupLast = new Map<MuscleGroup, GroupLast>();
  const coreSessions = new Set<string>(); // this week's
  for (const set of [...s.sets].sort((a, b) => a.loggedAtMs - b.loggedAtMs)) {
    const session = counted.get(set.sessionId);
    if (set.hidden || session === undefined) continue;
    const held = done.get(session.id);
    done.set(session.id, { session, lastSetMs: Math.max(held?.lastSetMs ?? 0, set.loggedAtMs) });

    const primary = exercises.get(set.exerciseId)?.primary;
    if (!primary) continue;
    // A counted session has a day.
    const day = session.day!;
    const last = groupLast.get(primary);
    if (!last || set.loggedAtMs > last.setMs) groupLast.set(primary, { setMs: set.loggedAtMs, day });
    if (primary === 'core' && day >= monday) coreSessions.add(session.id);
  }
  return {
    sessions: [...counted.keys()].flatMap((id) => done.get(id) ?? []),
    groupLast,
    isCoreDue: coreSessions.size < CORE_PER_WEEK,
  };
}

/** The routine's newest session. */
function findLastOf(past: Past, routineId: string): DoneSession | null {
  let last: DoneSession | null = null;
  for (const done of past.sessions) {
    if (done.session.routineId !== routineId) continue;
    if (last === null || done.lastSetMs > last.lastSetMs) last = done;
  }
  return last;
}

function makeCandidate(s: Snapshot, past: Past, routine: Routine): Candidate {
  const last = findLastOf(past, routine.id);
  const count = routine.variants.length;
  let variantIndex = -1;
  if (count > 0) {
    // A session's variant is 1-based: the one after it, counted from 0.
    const due = last === null ? 0 : (last.session.variant ?? 0) % count;
    variantIndex = due;
    // A variant whose exercises were all deleted is passed over: START would open nothing.
    for (let step = 0; step < count; ++step) {
      const variant = (due + step) % count;
      if (!sessionItems(routine, variant).some((item) => findShown(s, item))) continue;
      variantIndex = variant;
      break;
    }
  }
  const groups = new Set(sessionItems(routine, variantIndex).flatMap((item) => findShown(s, item)?.primary ?? []));
  return { routine, last, variantIndex, groups: [...groups] };
}

/** The variant the routine would be done with next: the one after its last session's; -1 without variants. */
export function nextVariant(s: Snapshot, routine: Routine): number {
  // Only the sessions are read, which no time changes.
  return makeCandidate(s, readPast(s, 0), routine).variantIndex;
}

/** The visible routine after the one of the last session in the rotation; `null` when the rotation has none. */
function findNextInRotation(s: Snapshot, past: Past): Routine | null {
  const ids = s.rotation?.routineIds ?? [];
  let start = 0;
  let lastMs: number | null = null;
  for (const done of past.sessions) {
    if (done.session.routineId === null || (lastMs !== null && done.lastSetMs <= lastMs)) continue;
    const at = ids.indexOf(done.session.routineId);
    if (at < 0) continue;
    start = at + 1;
    lastMs = done.lastSetMs;
  }
  for (let i = 0; i < ids.length; ++i) {
    const id = ids[(start + i) % ids.length];
    const routine = s.routines.find((r) => r.id === id);
    if (routine && !routine.hidden && isStartable(s, routine)) return routine;
  }
  return null;
}

function isRested(past: Past, group: MuscleGroup, nowMs: number): boolean {
  const last = past.groupLast.get(group);
  return !last || nowMs - last.setMs >= RESTED_MS;
}

/** Never done comes before any time. */
function isDoneLongerAgo(a: Candidate, b: Candidate): boolean {
  if (b.last === null) return false;
  return a.last === null || a.last.lastSetMs < b.last.lastSetMs;
}

function restedReason(past: Past, pick: Candidate, nowMs: number): SuggestionReason {
  const rested = pick.groups
    .flatMap((group) => {
      const last = past.groupLast.get(group);
      return last && isRested(past, group, nowMs) ? [{ group, ...last }] : [];
    })
    .sort((a, b) => a.setMs - b.setMs)
    .slice(0, 2);
  const newest = rested.at(-1);
  if (!newest) return { kind: 'none' };
  const days = Math.max(0, daysBetween(newest.day, localDay(nowMs)));
  return { kind: 'rested', groups: rested.map((each) => each.group), days };
}

function suggestMostRested(s: Snapshot, past: Past, visible: Routine[], nowMs: number): Suggestion {
  let top: Candidate[] = []; // the routines with the most rested groups
  let most = -1;
  for (const routine of visible) {
    const candidate = makeCandidate(s, past, routine);
    const count = candidate.groups.filter((group) => isRested(past, group, nowMs)).length;
    if (count < most) continue;
    if (count > most) top = [];
    most = count;
    top.push(candidate);
  }

  // The first of equals: the list order.
  const longestAgo = top.reduce((best, each) => (isDoneLongerAgo(each, best) ? each : best));
  const hasCore = (candidate: Candidate) => candidate.groups.includes('core');
  let pick = longestAgo;
  if (past.isCoreDue && !hasCore(pick)) {
    for (const each of top) {
      if (hasCore(each) && (!hasCore(pick) || isDoneLongerAgo(each, pick))) pick = each;
    }
  }

  let reason: SuggestionReason;
  if (pick.last === null) reason = { kind: 'not_done_yet' };
  else if (pick !== longestAgo) reason = { kind: 'core_due' };
  else reason = restedReason(past, pick, nowMs);
  return { routineId: pick.routine.id, variantIndex: pick.variantIndex, reason };
}

/** `null` when no routine is visible and startable. */
export function suggestNext(s: Snapshot, nowMs: number): Suggestion | null {
  const visible = s.routines.filter((routine) => !routine.hidden && isStartable(s, routine));
  if (visible.length === 0) return null;

  const past = readPast(s, nowMs);
  const next = findNextInRotation(s, past);
  if (next === null) return suggestMostRested(s, past, visible, nowMs);

  const { variantIndex, groups } = makeCandidate(s, past, next);
  const addCore = past.isCoreDue && !groups.includes('core');
  return {
    routineId: next.id,
    variantIndex,
    reason: { kind: addCore ? 'next_in_rotation_add_core' : 'next_in_rotation' },
  };
}

/** `B2`: the short name, else the name's first letter, and the 1-based number (W23); empty without a variant. */
export function variantName(routine: Routine, index: number): string {
  if (index < 0) return '';
  const short = routine.short || (Array.from(routine.name)[0] ?? '').toUpperCase();
  return `${short}${index + 1}`;
}
