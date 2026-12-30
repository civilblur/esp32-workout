/**
 * The stats worked out from the replica, for when the server's stats routes can't be reached (F04): the same replies
 * as the server's `slices/stats` (`training_days.rs`, `muscle_groups.rs`, `exercises.rs`, `history.rs`), from the
 * records the page holds, its pending writes included. The counted sets are the same rule's (`counted.ts`, R22).
 */
import type {
  ExerciseListReply,
  ExerciseSeriesReply,
  MuscleGroupsReply,
  StatsQuery,
  StatsRange,
  TrainingDaysReply,
} from '../api/types';
import { isReadableExercise, isSetCounted } from './counted';
import { addDays, daysBetween, weekStart } from './days';
import { MUSCLE_GROUPS, type Exercise } from './records';
import type { Snapshot } from './replica';

/** ALL reaches back at most this many weeks (the server's `MAX_WEEKS`). */
const MAX_WEEKS = 520;
/** Above this many points a series groups by calendar month (R21). */
const MAX_POINTS = 100;
const RANGE_WEEKS: Record<Exclude<StatsRange, 'all'>, number> = { '4w': 4, '12w': 12, '6m': 26, '1y': 52 };

interface CountedSet {
  exerciseId: string;
  sessionId: string;
  day: string;
  weightG: number;
  reps: number;
  loggedAtMs: number;
}

interface History {
  /** The exercises the device can read, hidden ones too. */
  exercises: Map<string, Exercise>;
  sets: CountedSet[];
  target: number;
}

// A snapshot never changes, so it is worked out once.
const histories = new WeakMap<Snapshot, History>();

function historyOf(s: Snapshot): History {
  const held = histories.get(s);
  if (held) return held;
  const days = new Map(s.sessions.flatMap((session) => (session.day === null ? [] : [[session.id, session.day]])));
  const sets = s.sets.flatMap((set) =>
    isSetCounted(s, set)
      ? [
          {
            exerciseId: set.exerciseId,
            sessionId: set.sessionId,
            day: days.get(set.sessionId)!,
            weightG: set.weightG,
            reps: set.reps,
            loggedAtMs: set.loggedAtMs,
          },
        ]
      : [],
  );
  const exercises = new Map(s.exercises.filter(isReadableExercise).map((e) => [e.id, e]));
  const history = { exercises, sets, target: s.settings.weeklyTarget > 0 ? s.settings.weeklyTarget : 2 };
  histories.set(s, history);
  return history;
}

/** How many weights one rep lifts (R45). */
const multiplier = (e: Exercise) => (e.dumbbells !== null && e.dumbbells > 0 ? e.dumbbells : e.equipment === 'dumbbell' ? 2 : 1);
const volumeOf = (e: Exercise, set: CountedSet) => set.weightG * set.reps * multiplier(e);

/** The Monday of the range's first week; the range ends with the current week (R21). */
function firstWeek(h: History, range: StatsRange, today: string): string {
  const thisWeek = weekStart(today);
  if (range !== 'all') return addDays(thisWeek, -7 * (RANGE_WEEKS[range] - 1));
  const first = h.sets.reduce<string | null>((min, set) => (min === null || set.day < min ? set.day : min), null);
  if (first === null) return thisWeek;
  const oldest = addDays(thisWeek, -7 * (MAX_WEEKS - 1));
  const start = weekStart(first);
  return start < oldest ? oldest : start > thisWeek ? thisWeek : start;
}

function weekStarts(h: History, range: StatsRange, today: string): string[] {
  const last = weekStart(today);
  const weeks: string[] = [];
  for (let week = firstWeek(h, range, today); week <= last; week = addDays(week, 7)) weeks.push(week);
  return weeks;
}

function span(h: History, range: StatsRange, today: string): [string, string] {
  return [firstWeek(h, range, today), addDays(weekStart(today), 6)];
}

export function localTrainingDays(s: Snapshot, { range, today }: StatsQuery): TrainingDaysReply {
  const h = historyOf(s);
  const all = [...new Set(h.sets.map((set) => set.day))].sort();
  const weeks = weekStarts(h, range, today).map((start) => {
    const end = addDays(start, 6);
    const days = all.filter((day) => day >= start && day <= end);
    return { start, count: days.length, fulfilled: days.length >= h.target, days };
  });
  return { range, target: h.target, weeks };
}

export function localMuscleGroups(s: Snapshot, { range, today }: StatsQuery): MuscleGroupsReply {
  const h = historyOf(s);
  const [first, last] = span(h, range, today);
  const weeks: MuscleGroupsReply['weeks'] = weekStarts(h, range, today).map((start) => ({ start, groups: {} }));
  const isGroup = (g: string | null): g is string => g !== null && (MUSCLE_GROUPS as readonly string[]).includes(g);
  for (const set of h.sets) {
    if (set.day < first || set.day > last) continue;
    const exercise = h.exercises.get(set.exerciseId);
    const week = weeks[daysBetween(first, weekStart(set.day)) / 7];
    if (!exercise || !week) continue;
    const entry = (group: string) => (week.groups[group] ??= { main: 0, helping: 0, volume_g: 0 });
    const primary = isGroup(exercise.primary) ? exercise.primary : null;
    if (primary !== null) {
      entry(primary).main += 1;
      entry(primary).volume_g += volumeOf(exercise, set);
    }
    for (const group of new Set(exercise.secondary.filter(isGroup))) {
      if (group !== primary) entry(group).helping += 1;
    }
  }
  return { range, weeks };
}

/** One session of one exercise. */
interface SessionTop {
  day: string;
  firstLoggedMs: number;
  sessionId: string;
  top: CountedSet;
  volumeG: number;
  best: boolean;
}

/** Highest weight, then more reps, then earlier logging. */
const isBetter = (a: CountedSet, b: CountedSet) =>
  a.weightG !== b.weightG ? a.weightG > b.weightG : a.reps !== b.reps ? a.reps > b.reps : a.loggedAtMs < b.loggedAtMs;

const compare = <T extends string | number>(a: T, b: T) => (a < b ? -1 : a > b ? 1 : 0);

/** Every session of the exercise in time order (R46), with bests marked over all history (R22). */
function sessionsOf(h: History, id: string): SessionTop[] {
  const exercise = h.exercises.get(id);
  if (!exercise) return [];
  const bySession = new Map<string, CountedSet[]>();
  for (const set of h.sets) {
    if (set.exerciseId !== id) continue;
    const sets = bySession.get(set.sessionId);
    if (sets) sets.push(set);
    else bySession.set(set.sessionId, [set]);
  }
  const tops = [...bySession].map(([sessionId, sets]): SessionTop => {
    const top = sets.reduce((best, set) => (isBetter(set, best) ? set : best));
    return {
      day: top.day,
      firstLoggedMs: Math.min(...sets.map((set) => set.loggedAtMs)),
      sessionId,
      top,
      volumeG: sets.reduce((sum, set) => sum + volumeOf(exercise, set), 0),
      best: false,
    };
  });
  tops.sort(
    (a, b) => compare(a.day, b.day) || a.firstLoggedMs - b.firstLoggedMs || compare(a.sessionId, b.sessionId),
  );
  let heaviest: number | null = null;
  for (const top of tops) {
    top.best = heaviest !== null && top.top.weightG > heaviest;
    heaviest = heaviest === null ? top.top.weightG : Math.max(heaviest, top.top.weightG);
  }
  return tops;
}

export function localExerciseList(s: Snapshot, { range, today }: StatsQuery): ExerciseListReply {
  const h = historyOf(s);
  const [first, last] = span(h, range, today);
  const exercises = [...h.exercises].flatMap(([id, exercise]) => {
    const inRange = sessionsOf(h, id).filter((top) => top.day >= first && top.day <= last);
    if (exercise.hidden && inRange.length === 0) return [];
    const newest = inRange.at(-1);
    return [
      {
        exercise_id: id,
        name: exercise.name,
        sessions: inRange.length,
        last: newest ? { day: newest.day, weight_g: newest.top.weightG, reps: newest.top.reps } : null,
      },
    ];
  });
  exercises.sort((a, b) => compare(a.name, b.name) || compare(a.exercise_id, b.exercise_id));
  return { range, exercises };
}

export function localExerciseSeries(s: Snapshot, id: string, { range, today }: StatsQuery): ExerciseSeriesReply | null {
  const h = historyOf(s);
  const exercise = h.exercises.get(id);
  if (!exercise) return null;
  const [first, last] = span(h, range, today);
  const sessions = sessionsOf(h, id).filter((top) => top.day >= first && top.day <= last);
  const monthly = sessions.length > MAX_POINTS;
  let points: ExerciseSeriesReply['points'];
  if (monthly) {
    const months = new Map<string, { top: CountedSet; volumeG: number; best: boolean }>();
    for (const one of sessions) {
      const month = `${one.day.slice(0, 7)}-01`;
      const held = months.get(month);
      if (!held) months.set(month, { top: one.top, volumeG: one.volumeG, best: one.best });
      else {
        if (isBetter(one.top, held.top)) held.top = one.top;
        held.volumeG += one.volumeG;
        held.best ||= one.best;
      }
    }
    points = [...months].map(([day, { top, volumeG, best }]) => ({
      day,
      weight_g: top.weightG,
      reps: top.reps,
      volume_g: volumeG,
      best,
      session_id: null,
    }));
  } else {
    points = sessions.map((one) => ({
      day: one.day,
      weight_g: one.top.weightG,
      reps: one.top.reps,
      volume_g: one.volumeG,
      best: one.best,
      session_id: one.sessionId,
    }));
  }
  return {
    exercise_id: id,
    name: exercise.name,
    range,
    sessions: sessions.length,
    bucket: monthly ? 'month' : 'session',
    points,
  };
}
