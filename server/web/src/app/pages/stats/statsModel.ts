/** What the stats page works out from the server's stats and the replica. */
import type { ExerciseSeriesReply, StatsRange } from '../../../api/types';
import { formatDayMonth } from '../../../model/days';
import { formatKg } from '../../../model/kg';
import type { Equipment } from '../../../model/records';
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
