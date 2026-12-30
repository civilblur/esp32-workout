/**
 * The routine editor's draft (GLOSSARY "Draft"), as the device's (`routine_draft.cpp`, rulings W23, W24, W29, W39):
 * every edit changes the draft alone, and one that changes nothing gives the same draft back.
 */
import type { WebWrite } from '../../../api/types';
import { newId } from '../../../model/ids';
import {
  exerciseWrite,
  hiddenWrite,
  parseRecord,
  rotationWrite,
  routineWrite,
  SEED_ROTATION_ID,
  utf8Length,
  type Exercise,
  type ExerciseItem,
  type Rotation,
  type Routine,
} from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { dropEmptyVariants } from '../../../model/routineRules';
import { cleanName } from '../../../model/text';
import { copy } from '../../copy';
import { isExerciseDirty, renameExercise, setEquipment, validateExercise } from '../exercises/exerciseDraft';

const NAME_BYTES = 40;
const SHORT_LETTERS = 5;
export const MAX_SETS = 10;
export const MAX_REPS = 100;
export const MAX_REST_S = 600;
export const REST_STEP_S = 15;

/** An item of the main list (the variant block is one) or of a variant. */
export type ItemRef = { list: 'main'; index: number } | { list: 'variant'; variant: number; index: number };

export interface RoutineDraft {
  routine: Routine;
  /** Copies of the edited exercises only. */
  exercises: Record<string, Exercise>;
  isNew: boolean;
}

export const ROUTINE_TYPES = ['full_body', 'push', 'pull', 'legs', 'upper', 'lower'] as const;

function blankRoutine(id: string): Routine {
  return {
    id,
    hidden: false,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    name: '',
    short: null,
    type: ROUTINE_TYPES[0],
    note: '',
    items: [],
    variants: [],
  };
}

/** The routine of `id`; a new one when there is none. */
export function startRoutineDraft(s: Snapshot, id: string | 'new'): RoutineDraft {
  const stored = s.routines.find((routine) => routine.id === id);
  return { routine: stored ?? blankRoutine(newId()), exercises: {}, isNew: stored === undefined };
}

function withRoutine(d: RoutineDraft, change: Partial<Routine>): RoutineDraft {
  return { ...d, routine: { ...d.routine, ...change } };
}

export function setRoutineField(d: RoutineDraft, field: 'name' | 'short' | 'type' | 'note', value: string) {
  // No short is `null` on the record.
  return withRoutine(d, { [field]: field === 'short' && value === '' ? null : value });
}

const clamp = (value: number, min: number, max: number) => Math.min(Math.max(Math.trunc(value), min), max);

const limits = {
  sets: (value: number) => clamp(value, 1, MAX_SETS),
  reps: (value: number) => clamp(value, 1, MAX_REPS),
  restS: (value: number) =>
    Math.floor((clamp(value, 0, MAX_REST_S) + Math.floor(REST_STEP_S / 2)) / REST_STEP_S) * REST_STEP_S,
};

/** The draft's copy of an exercise, else the stored one. */
function exerciseOf(d: RoutineDraft, s: Snapshot, id: string): Exercise | undefined {
  return d.exercises[id] ?? s.exercises.find((exercise) => exercise.id === id);
}

export function addExercise(
  d: RoutineDraft,
  s: Snapshot,
  exerciseId: string,
  to: 'main' | { variant: number },
): RoutineDraft {
  const exercise = exerciseOf(d, s, exerciseId);
  if (exercise === undefined) return d;
  const item: ExerciseItem = {
    kind: 'exercise',
    exerciseId,
    sets: limits.sets(exercise.sets),
    reps: limits.reps(exercise.reps),
    restS: limits.restS(exercise.restS),
    extra: {},
  };
  const { items, variants } = d.routine;
  if (to === 'main') return withRoutine(d, { items: [...items, item] });
  if (variants[to.variant] === undefined) return d;
  return withRoutine(d, { variants: variants.map((list, i) => (i === to.variant ? [...list, item] : list)) });
}

/** The draft with `change` made to the list `ref` names; `null` from it, or no such list, changes nothing. */
function changeList(
  d: RoutineDraft,
  ref: ItemRef,
  change: <T extends Routine['items'][number]>(list: T[]) => T[] | null,
): RoutineDraft {
  if (ref.list === 'main') {
    const items = change(d.routine.items);
    return items === null ? d : withRoutine(d, { items });
  }
  const list = d.routine.variants[ref.variant];
  const changed = list === undefined ? null : change(list);
  if (changed === null) return d;
  return withRoutine(d, { variants: d.routine.variants.map((each, i) => (i === ref.variant ? changed : each)) });
}

export function removeItem(d: RoutineDraft, ref: ItemRef): RoutineDraft {
  return changeList(d, ref, (list) => {
    // The variant block is no entry: it goes with the last variant.
    if (list[ref.index]?.kind !== 'exercise') return null;
    return list.filter((_, i) => i !== ref.index);
  });
}

export function moveItem(d: RoutineDraft, ref: ItemRef, delta: -1 | 1): RoutineDraft {
  return changeList(d, ref, (list) => {
    const item = list[ref.index];
    const to = ref.index + delta;
    if (item === undefined || to < 0 || to >= list.length) return null;
    const moved = list.filter((_, i) => i !== ref.index);
    moved.splice(to, 0, item);
    return moved;
  });
}

export function setItemNumber(
  d: RoutineDraft,
  ref: ItemRef,
  field: 'sets' | 'reps' | 'restS',
  value: number,
): RoutineDraft {
  if (!Number.isFinite(value)) return d;
  const number = limits[field](value);
  return changeList(d, ref, (list) => {
    const item = list[ref.index];
    if (item?.kind !== 'exercise' || item[field] === number) return null;
    return list.map((each, i) => (i === ref.index ? { ...each, [field]: number } : each));
  });
}

export function addVariant(d: RoutineDraft): RoutineDraft {
  const { items, variants } = d.routine;
  const hasBlock = items.some((item) => item.kind === 'variant_block');
  return withRoutine(d, {
    items: hasBlock ? items : [...items, { kind: 'variant_block', extra: {} }],
    variants: [...variants, []],
  });
}

/** By the exercise editor's rules; an exercise that reads as stored again is no edit. */
export function editExercise(d: RoutineDraft, s: Snapshot, exerciseId: string, patch: Partial<Exercise>): RoutineDraft {
  const current = exerciseOf(d, s, exerciseId);
  if (current === undefined) return d;
  const renamed = patch.name === undefined ? current : renameExercise(current, patch.name);
  const equipped = setEquipment(renamed, {
    value: '',
    label: '',
    equipment: patch.equipment ?? renamed.equipment,
    handleId: patch.handleId === undefined ? renamed.handleId : patch.handleId,
  });
  const merged = { ...equipped, ...patch, id: exerciseId };
  const edited = { ...merged, secondary: merged.secondary.filter((group) => group !== merged.primary) };
  const others = Object.fromEntries(Object.entries(d.exercises).filter(([id]) => id !== exerciseId));
  return { ...d, exercises: isExerciseDirty(edited, s) ? { ...others, [exerciseId]: edited } : others };
}

/** As a SAVE stores it. A blank short is the name's first letter, as both screens name its variants. */
function toStore(routine: Routine): Routine {
  const name = cleanName(routine.name);
  const initial = (Array.from(name)[0] ?? '').toUpperCase();
  const short = routine.short?.trim() || initial || null;
  return dropEmptyVariants({ ...routine, name, short });
}

const routineData = (routine: Routine) => JSON.stringify(routineWrite(routine).data);

/** A record as the draft took it: its pulled data, parsed anew. */
export function asTaken<K extends 'routine' | 'exercise'>(kind: K, base: Routine | Exercise) {
  const { id, hidden, raw, changeNo, changedAtMs } = base;
  const pulled = { id, kind, hidden, data: raw, change_no: changeNo, changed_at_ms: changedAtMs };
  return parseRecord({ ...pulled, approx: false, writer: '' })!.value as K extends 'routine' ? Routine : Exercise;
}

/** The routine was changed here: a new one, or one that no longer reads as it was taken. */
function isRoutineChanged(d: RoutineDraft): boolean {
  return d.isNew || routineData(toStore(d.routine)) !== routineData(toStore(asTaken('routine', d.routine)));
}

/** Changed here, and not what is stored now: what another writer did to an untouched one is no edit. */
function isExerciseChanged(exercise: Exercise, s: Snapshot): boolean {
  const taken = { ...s, exercises: [asTaken('exercise', exercise)] };
  return isExerciseDirty(exercise, s) && (exercise.changeNo === 0 || isExerciseDirty(exercise, taken));
}

/**
 * The edited exercises a SAVE is about. One that is wrong and no longer in the routine is left out: its error could
 * not be shown, and it would block the SAVE for good.
 */
function editedExercises(d: RoutineDraft): Exercise[] {
  const { items, variants } = d.routine;
  const held = new Set([...items, ...variants.flat()].flatMap((i) => (i.kind === 'exercise' ? [i.exerciseId] : [])));
  return Object.values(d.exercises).filter((e) => held.has(e.id) || Object.keys(validateExercise(e)).length === 0);
}

/** The draft without what was not changed here: the stored versions show, and are not written back. */
export function withoutUntouched(d: RoutineDraft, s: Snapshot): RoutineDraft {
  const stored = s.routines.find((routine) => routine.id === d.routine.id);
  return {
    ...d,
    routine: stored && !isRoutineChanged(d) ? stored : d.routine,
    exercises: Object.fromEntries(
      Object.entries(d.exercises).filter(([, exercise]) => isExerciseChanged(exercise, s)),
    ),
  };
}

export function isRoutineDirty(d: RoutineDraft, s: Snapshot): boolean {
  if (!d.isNew) return routineDraftWrites(d, s).length > 0;
  return (
    routineData(toStore(d.routine)) !== routineData(toStore(blankRoutine(d.routine.id))) ||
    editedExercises(d).some((exercise) => isExerciseDirty(exercise, s))
  );
}

export function validateRoutine(d: RoutineDraft): {
  name?: string;
  short?: string;
  exercises?: Record<string, string>;
} {
  const short = Array.from(d.routine.short?.trim() ?? '').length;
  const length = utf8Length(cleanName(d.routine.name));
  const exercises = editedExercises(d).flatMap((exercise) => {
    const errors = validateExercise(exercise);
    const error = errors.name ?? errors.primary ?? errors.note ?? errors.how;
    return error === undefined ? [] : [[exercise.id, error] as const];
  });
  return {
    ...(length < 1 || length > NAME_BYTES ? { name: copy.routines.nameError } : {}),
    ...(short > SHORT_LETTERS ? { short: copy.routines.shortError } : {}),
    ...(exercises.length > 0 ? { exercises: Object.fromEntries(exercises) } : {}),
  };
}

/** Only what differs from the stored records (W6): an unchanged record is never written again. */
export function routineDraftWrites(d: RoutineDraft, s: Snapshot): WebWrite[] {
  const routine = toStore(d.routine);
  const stored = s.routines.find((each) => each.id === routine.id);
  const writeRoutine = isRoutineChanged(d) && (!stored || routineData(routine) !== routineData(toStore(stored)));
  return [
    ...(writeRoutine ? [routineWrite(routine)] : []),
    ...editedExercises(d)
      .filter((exercise) => isExerciseChanged(exercise, s))
      .map((exercise) => exerciseWrite({ ...exercise, name: cleanName(exercise.name) })),
  ];
}

/** The routine hidden, and the rotation without it: one batch (W24). */
export function deleteRoutineWrites(s: Snapshot, routineId: string): WebWrite[] {
  const routine = s.routines.find((each) => each.id === routineId);
  if (routine === undefined) return [];
  const ids = s.rotation?.routineIds ?? [];
  return [
    hiddenWrite('routine', routine, true),
    ...(ids.includes(routineId) ? rotationWrites(s, ids.filter((id) => id !== routineId)) : []),
  ];
}

export function rotationWrites(s: Snapshot, routineIds: string[]): WebWrite[] {
  const rotation: Rotation = s.rotation ?? {
    id: SEED_ROTATION_ID,
    hidden: false,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    routineIds: [],
  };
  return [rotationWrite({ ...rotation, routineIds })];
}
