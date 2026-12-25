/** What the stats page works out from the server's stats and the replica. */
import type { ExerciseSeriesReply, MuscleGroupsReply, StatsRange, TrainingDaysReply } from '../../../api/types';
import type { SbBarItem } from '../../../ds';
import { countedSessions, isReadableExercise, isSessionCounted, isSetCounted } from '../../../model/counted';
import { addDays, isoWeek, weekday, weekStart } from '../../../model/days';
import { formatDayMonth } from '../../dates';
import { formatKg } from '../../../model/kg';
import { MUSCLE_GROUPS, type Equipment, type LoggedSet, type MuscleGroup } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { sessionItems, variantName } from '../../../model/suggestion';
import { copy } from '../../copy';

const words = copy.stats;

const year = (day: string) => day.slice(0, 4);

/** Two days as `3 Nov` and `23 Dec`, each with its year where the years differ. */
export function spanDays(first: string, last: string): [string, string] {
  const text = (day: string) =>
    year(first) === year(last) ? formatDayMonth(day) : `${formatDayMonth(day)} ${year(day)}`;
  return [text(first), text(last)];
}

/** `28 Sep to 23 Dec 2026`; both years where they differ. */
export function rangeLabel(_range: StatsRange, today: string, firstWeek: string): string {
  const [first, last] = spanDays(firstWeek, today);
  return words.span(first, year(firstWeek) === year(today) ? `${last} ${year(today)}` : last);
}

export interface CardNumbers {
  big: string;
  unit: string;
  reps: string;
  change: string;
  changeUnit: string;
  count: string;
}

/**
 * The latest point against the first in the range (none with one point, as on the device); `null` without points. A bodyweight exercise never loaded counts
 * reps: `big` holds them, `reps` is empty and both units read `REPS`.
 */
export function exerciseCard(series: ExerciseSeriesReply, equipment: Equipment | null): CardNumbers | null {
  const first = series.points[0];
  const latest = series.points.at(-1);
  if (first === undefined || latest === undefined) return null;
  const inReps = equipment === 'bodyweight' && series.points.every((point) => point.weight_g === 0);
  const difference = inReps ? latest.reps - first.reps : latest.weight_g - first.weight_g;
  const amount = Math.abs(difference);
  const changed = series.points.length > 1;
  return {
    big: inReps ? String(latest.reps) : formatKg(latest.weight_g),
    unit: inReps ? words.reps : equipment === 'dumbbell' ? words.kgEach : words.kg,
    reps: inReps ? '' : String(latest.reps),
    change: changed ? `${difference < 0 ? '−' : '+'}${inReps ? amount : formatKg(amount)}` : words.noValue,
    changeUnit: !changed ? '' : inReps ? words.reps : words.kg,
    count: String(series.sessions),
  };
}

/**
 * The mockup's order: as the routines in rotation have them (then the other routines), variant by variant, a shared
 * exercise at its first place; what no routine holds comes last, as listed.
 */
export function exerciseOrder<T extends { exercise_id: string }>(s: Snapshot, listed: T[]): T[] {
  const shown = s.routines.filter((routine) => !routine.hidden);
  const rotation = (s.rotation?.routineIds ?? []).flatMap((id) => shown.filter((routine) => routine.id === id));
  const routines = [...new Set([...rotation, ...shown])];
  const ids = routines.flatMap((routine) => {
    const variants = routine.variants.length > 0 ? routine.variants.map((_, i) => i) : [-1];
    return variants.flatMap((variant) => sessionItems(routine, variant).map((item) => item.exerciseId));
  });
  const place = new Map([...new Set(ids)].map((id, i) => [id, i]));
  const placeOf = (entry: T) => place.get(entry.exercise_id) ?? place.size;
  return [...listed].sort((a, b) => placeOf(a) - placeOf(b));
}

/** `Routine B, variant B2` for a point's session; `undefined` where there is no one session to name. */
export function pointDetail(s: Snapshot, sessionId: string | null): string | undefined {
  const session = s.sessions.find((held) => held.id === sessionId);
  if (session === undefined) return undefined;
  if (session.routineId === null) return words.free;
  const routine = s.routines.find((held) => held.id === session.routineId);
  if (routine === undefined) return undefined;
  // The record's variant counts from 1.
  return words.pointDetail(routine.name, session.variant === null ? '' : variantName(routine, session.variant - 1));
}

export type MuscleMetric = 'sets' | 'volume';

export interface MuscleRow {
  /** `null` in the row of all groups. */
  group: MuscleGroup | null;
  bars: SbBarItem[];
  last: string;
  avg: string;
}

/** A week's numbers for one row; `volume_g` is of the main sets. */
interface Amount {
  main: number;
  helping: number;
  volume_g: number;
}

/** The complete weeks a range counts before this one, as the device's `get_muscle_stats` (W44); 6M likewise. */
const COMPLETE_WEEKS = { '4w': 4, '12w': 12, '6m': 26, '1y': 52 } as const;

/** The range whose reply holds those weeks: the server's own begins one week later, its last week being this one. */
export const weeksRange: Record<StatsRange, StatsRange> = {
  '4w': '12w',
  '12w': '6m',
  '6m': '1y',
  '1y': 'all',
  all: 'all',
};

/**
 * The counted weeks of `range` out of a reply for `weeksRange[range]`: its complete ones and this one, those the reply
 * does not hold as `empty`. ALL is the reply's own, from the first training day's week.
 */
export function rangeWeeks<W extends { start: string }>(
  weeks: W[],
  range: StatsRange,
  today: string,
  empty: (start: string) => W,
): W[] {
  if (range === 'all') return weeks;
  const count = COMPLETE_WEEKS[range];
  const held = new Map(weeks.map((week) => [week.start, week]));
  return Array.from({ length: count + 1 }, (_, i) => {
    const start = addDays(weekStart(today), 7 * (i - count));
    return held.get(start) ?? empty(start);
  });
}

/** `rangeWeeks` of the training days. */
export function trainingWeeks(reply: TrainingDaysReply, range: StatsRange, today: string) {
  return rangeWeeks(reply.weeks, range, today, (start) => ({ start, count: 0, fulfilled: false, days: [] }));
}

/** A week is of the ISO year of its Thursday. */
const isoYear = (monday: string) => year(addDays(monday, 3));

/**
 * A row a group and one of them all, a bar a complete week of the range (`rangeWeeks`): this week is left out of the
 * bars and the average.
 * `last` is the week before today's. Volume is in whole kg and has no helping part.
 */
export function muscleRows(
  reply: MuscleGroupsReply,
  metric: MuscleMetric,
  today: string,
  range: StatsRange,
): { total: MuscleRow; rows: MuscleRow[] } {
  const monday = weekStart(today);
  const before = addDays(monday, -7);
  const weeks = rangeWeeks<MuscleGroupsReply['weeks'][number]>(reply.weeks, range, today, (start) => ({ start, groups: {} })).filter(
    (week) => week.start < monday,
  );
  const years = new Set(weeks.map((week) => isoYear(week.start))).size > 1;
  const labels = weeks.map((week) => {
    const label = words.week(isoWeek(week.start));
    return years ? `${label} ${isoYear(week.start)}` : label;
  });
  const inKg = (volume_g: number) => Math.round(volume_g / 1000);

  const row = (group: MuscleGroup | null, amounts: Amount[]): MuscleRow => {
    const raw = amounts.map((amount) => (metric === 'sets' ? amount.main : amount.volume_g));
    const sum = raw.reduce((held, value) => held + value, 0);
    const n = Math.max(1, raw.length);
    const shown = (value: number) => (metric === 'sets' ? value : inKg(value));
    const at = weeks.findIndex((week) => week.start === before);
    return {
      group,
      bars: weeks.map((week, i) => ({
        key: week.start,
        label: labels[i]!,
        main: shown(raw[i]!),
        helping: metric === 'sets' ? amounts[i]!.helping : 0,
        current: week.start === before,
      })),
      last: String(shown(raw[at] ?? 0)),
      // As the device: in whole tenths, a half up.
      avg: metric === 'sets' ? (Math.floor((sum * 10 + Math.floor(n / 2)) / n) / 10).toFixed(1) : String(inKg(sum / n)),
    };
  };
  const none: Amount = { main: 0, helping: 0, volume_g: 0 };
  return {
    total: row(
      null,
      weeks.map((week) =>
        Object.values(week.groups).reduce<Amount>(
          (sum, group) => ({
            main: sum.main + group!.main,
            // A set helps several groups, so their sum would count it more than once.
            helping: 0,
            volume_g: sum.volume_g + group!.volume_g,
          }),
          none,
        ),
      ),
    ),
    rows: MUSCLE_GROUPS.map((group) =>
      row(
        group,
        weeks.map((week) => week.groups[group] ?? none),
      ),
    ),
  };
}

export interface SessionRow {
  sessionId: string;
  date: string;
  routine: string;
  /** Empty without variants. */
  variant: string;
  sets: number;
  duration: string;
  /** Out of every count. */
  hidden: boolean;
}

/**
 * The sessions of the days `first` to `last` that have a set, the hidden ones too, newest first. A hidden session's
 * sets are counted here as if it were shown.
 */
export function sessionLog(s: Snapshot, first: string, last: string): SessionRow[] {
  const known = new Set(s.exercises.filter(isReadableExercise).map((exercise) => exercise.id));
  const setsOf = new Map<string, LoggedSet[]>();
  for (const set of s.sets) {
    if (set.hidden || !known.has(set.exerciseId)) continue;
    const held = setsOf.get(set.sessionId);
    if (held) held.push(set);
    else setsOf.set(set.sessionId, [set]);
  }
  const listed = s.sessions
    .flatMap((session) => {
      const { day } = session;
      const sets = setsOf.get(session.id);
      if (day === null || day < first || day > last || !sets) return [];
      const times = sets.map((set) => set.loggedAtMs);
      return [{ session, day, sets: sets.length, from: Math.min(...times), to: Math.max(...times) }];
    })
    .sort((a, b) => b.day.localeCompare(a.day) || b.from - a.from);
  // Every date says its year once one of them is of another year than the range's end.
  const years = listed.some(({ day }) => year(day) !== year(last));
  return listed
    .map(({ session, day, sets, from, to }) => {
      const routine = s.routines.find((held) => held.id === session.routineId);
      const date = `${copy.weekdays[weekday(day)]!} ${formatDayMonth(day)}`;
      return {
        sessionId: session.id,
        date: years ? `${date} ${year(day)}` : date,
        routine: session.routineId === null ? words.free : (routine?.name ?? words.noValue),
        variant: routine && session.variant !== null ? variantName(routine, session.variant - 1) : '',
        sets,
        duration: sets > 1 ? words.minutes(Math.round((to - from) / 60_000)) : words.noDuration,
        hidden: !isSessionCounted(s, session),
      };
    });
}

/**
 * The numbers of the range's counted weeks (`rangeWeeks`): the fulfilled ones of those complete, the training days
 * and the counted sessions that have a set, this week's included.
 */
export function consistency(reply: TrainingDaysReply, s: Snapshot, today: string, range: StatsRange) {
  const monday = weekStart(today);
  const weeks = trainingWeeks(reply, range, today);
  const first = weeks[0]?.start ?? monday;
  const last = addDays(monday, 6);
  const complete = weeks.filter((week) => week.start < monday);
  const trained = new Set(s.sets.filter((set) => isSetCounted(s, set)).map((set) => set.sessionId));
  return {
    fulfilled: complete.filter((week) => week.fulfilled).length,
    completeWeeks: complete.length,
    trainingDays: weeks.reduce((sum, week) => sum + week.days.length, 0),
    sessions: countedSessions(s).filter(({ id, day }) => trained.has(id) && day! >= first && day! <= last).length,
    target: reply.target,
  };
}
