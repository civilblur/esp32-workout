/** What the routine pages read off a routine for the screen. */
import type { Exercise, ExerciseItem, Routine } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { nextVariant, suggestNext, variantName } from '../../../model/suggestion';
import { copy } from '../../copy';
import { moveItem, type ItemRef, type RoutineDraft } from './routineDraft';

const types: Record<string, string> = copy.routines.types;

/** A type the web does not offer keeps its own text (W22). */
export const typeLabel = (type: string): string => (Object.hasOwn(types, type) ? types[type]! : type);

/** `B2` as the draft will store it: a blank short is the name's first letter. */
export function draftVariantName(routine: Routine, index: number): string {
  return variantName({ ...routine, short: routine.short?.trim() || null }, index);
}

/** The snapshot with the draft's edited exercises in place of the stored ones. */
export function draftSnapshot(d: RoutineDraft, s: Snapshot): Snapshot {
  if (Object.keys(d.exercises).length === 0) return s;
  return { ...s, exercises: s.exercises.map((e) => d.exercises[e.id] ?? e) };
}

export interface Row {
  /** Its place on screen follows it, so the focus moves with a moved row. */
  key: string;
  ref: ItemRef;
  item: ExerciseItem;
  exercise: Exercise;
}

/** The exercises of one list that show: a hidden or unknown one stays in the record and off the screen. */
export function exerciseRows(d: RoutineDraft, s: Snapshot, list: 'main' | number): Row[] {
  const items = list === 'main' ? d.routine.items : (d.routine.variants[list] ?? []);
  const seen = new Map<string, number>();
  return items.flatMap((item, index) => {
    if (item.kind !== 'exercise') return [];
    const nth = seen.get(item.exerciseId) ?? 0;
    seen.set(item.exerciseId, nth + 1);
    const exercise = s.exercises.find((e) => e.id === item.exerciseId);
    if (exercise === undefined || exercise.hidden) return [];
    const ref: ItemRef = list === 'main' ? { list: 'main', index } : { list: 'variant', variant: list, index };
    return [{ key: `${list}:${item.exerciseId}:${nth}`, ref, item, exercise }];
  });
}

export interface Turn {
  label: string;
  next: boolean;
}

const gcd = (a: number, b: number): number => (b === 0 ? a : gcd(b, a % b));

/**
 * The rotation as the sessions it gives, until it repeats: each routine's variants in turn, from the one it would be
 * done with next. The suggested one is marked.
 */
export function rotationTurns(s: Snapshot, nowMs: number): Turn[] {
  const routines = (s.rotation?.routineIds ?? []).flatMap(
    (id) => s.routines.find((r) => r.id === id && !r.hidden) ?? [],
  );
  const suggested = suggestNext(s, nowMs)?.routineId;
  const at = routines.findIndex((r) => r.id === suggested);
  const rounds = routines.reduce((n, r) => (r.variants.length > 0 ? (n / gcd(n, r.variants.length)) * r.variants.length : n), 1);
  return Array.from({ length: rounds }, (_, round) =>
    routines.map((routine, i) => {
      const count = routine.variants.length;
      const next = round === 0 && i === at;
      if (count === 0) return { label: routine.short || (Array.from(routine.name)[0] ?? '').toUpperCase(), next };
      // A routine before the suggested one had its turn in this round already: it shows the one before its next.
      const variant = (nextVariant(s, routine) + round - (i < at ? 1 : 0) + count) % count;
      return { label: variantName(routine, variant), next };
    }),
  ).flat();
}

/** The places a row of the main list can move to: the rows that show, the variant block being one. */
export function mainPlaces(d: RoutineDraft, rows: Row[]): number[] {
  const block = d.routine.items.findIndex((item) => item.kind === 'variant_block');
  return [...rows.map((row) => row.ref.index), ...(block >= 0 ? [block] : [])].sort((a, b) => a - b);
}

/** To the list's place `to`, step by step: the model moves by one. */
export function moveTo(d: RoutineDraft, from: ItemRef, to: number): RoutineDraft {
  const delta = to > from.index ? 1 : -1;
  let next = d;
  for (let index = from.index; index !== to; index += delta) next = moveItem(next, { ...from, index }, delta);
  return next;
}
