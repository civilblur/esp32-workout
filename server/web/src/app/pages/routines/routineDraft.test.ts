import { seedRecords, snapshotOf } from '../../../../test/snapshot';
import type { WebWrite } from '../../../api/types';
import { SEED_ROTATION_ID, type Exercise, type Routine } from '../../../model/records';
import { buildSnapshot, type Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import {
  addExercise,
  addVariant,
  deleteRoutineWrites,
  editExercise,
  isRoutineDirty,
  moveItem,
  removeItem,
  rotationWrites,
  ROUTINE_TYPES,
  routineDraftWrites,
  setItemNumber,
  setRoutineField,
  startRoutineDraft,
  validateRoutine,
  type ItemRef,
  type RoutineDraft,
} from './routineDraft';

const seed = snapshotOf();
const [a, b] = seed.routines as [Routine, Routine];
const exercise = (name: string, s: Snapshot = seed): Exercise => s.exercises.find((e) => e.name === name)!;
const raises = exercise('Lateral raises');

const startB = (s: Snapshot = seed) => startRoutineDraft(s, b.id);
const main = (index: number): ItemRef => ({ list: 'main', index });
const variant = (v: number, index: number): ItemRef => ({ list: 'variant', variant: v, index });
const data = (write: WebWrite) => write.data as { items: Record<string, unknown>[]; variants: unknown[][] };
const saved = (d: RoutineDraft) => data(routineDraftWrites(d, seed)[0]!);
const blockAt = (r: Routine) => r.items.findIndex((item) => item.kind === 'variant_block');
const emptied = (d: RoutineDraft, v: number) =>
  d.routine.variants[v]!.reduce((draft) => removeItem(draft, variant(v, 0)), d);

test('a new draft', () => {
  const d = startRoutineDraft(seed, 'new');
  expect(d).toMatchObject({
    isNew: true,
    exercises: {},
    routine: { name: '', short: null, type: 'full_body', note: '', items: [], variants: [], changeNo: 0 },
  });
  expect(d.routine.id).toMatch(/^[0-9a-f]{32}$/);
  expect(isRoutineDirty(d, seed)).toBe(false);
  expect(isRoutineDirty(setRoutineField(d, 'name', 'Legs'), seed)).toBe(true);
  expect(ROUTINE_TYPES).toEqual(['full_body', 'push', 'pull', 'legs', 'upper', 'lower']);
});

test('a web-made routine gets a short', () => {
  const d = setRoutineField(startRoutineDraft(seed, 'new'), 'name', '  legs day ');
  const [write] = routineDraftWrites(d, seed);
  expect(write).toMatchObject({ kind: 'routine', base_change_no: 0, data: { name: 'legs day', short: 'L' } });
  expect(routineDraftWrites(setRoutineField(d, 'short', 'LD'), seed)[0]!.data).toMatchObject({ short: 'LD' });
});

test('a blank short is written as the first letter, of a stored routine too', () => {
  const none = snapshotOf({ routines: [{ ...b, short: null }] });
  expect(routineDraftWrites(setRoutineField(startB(none), 'name', 'Legs'), none)[0]!.data).toMatchObject({ short: 'L' });
  expect(routineDraftWrites(startB(none), none)).toEqual([]);
  for (const blank of ['', '   ']) {
    expect(routineDraftWrites(setRoutineField(startB(), 'short', blank), seed)[0]!.data).toMatchObject({ short: 'R' });
  }
  // Stored without one, unchanged: nothing to save.
  expect(isRoutineDirty(startB(none), none)).toBe(false);
});

test('a short of more than 5 characters does not pass', () => {
  expect(validateRoutine(setRoutineField(startB(), 'short', 'ÅÄÖÅÄ'))).toEqual({});
  expect(validateRoutine(setRoutineField(startB(), 'short', 'ABCDEF')).short).toBeDefined();
});

test('fields are set and an untouched draft is clean', () => {
  const d = startB();
  expect(d.isNew).toBe(false);
  expect(isRoutineDirty(d, seed)).toBe(false);
  for (const field of ['name', 'short', 'type', 'note'] as const) {
    const changed = setRoutineField(d, field, 'x');
    expect(changed.routine[field]).toBe('x');
    expect(isRoutineDirty(changed, seed)).toBe(true);
  }
  // Untouched, nothing is written (W6).
  expect(routineDraftWrites(d, seed)).toEqual([]);
  const renamed = routineDraftWrites(setRoutineField(d, 'name', 'Legs'), seed);
  expect(renamed[0]).toMatchObject({ id: b.id, base_change_no: b.changeNo, hidden: false });
});

test('routine_items_keep_unknown_keys', () => {
  const [first, ...rest] = b.items;
  const [head, ...tail] = b.variants[1]!;
  const marked: Routine = {
    ...b,
    extra: { colour: 'red' },
    items: [{ ...first!, extra: { cue: 'slow' } }, ...rest],
    variants: [b.variants[0]!, [{ ...head!, extra: { cue: 'fast' } }, ...tail]],
  };
  const s = snapshotOf({ routines: [a, marked] });
  let d = moveItem(startB(s), main(1), -1);
  d = setItemNumber(d, main(1), 'sets', 5);
  d = setItemNumber(d, variant(1, 0), 'sets', 5);
  expect(saved(d)).toMatchObject({ colour: 'red' });
  expect(saved(d).items[1]).toMatchObject({ cue: 'slow', sets: 5 });
  expect(saved(d).variants[1]![0]).toMatchObject({ cue: 'fast', sets: 5 });
});

test('empty variants are dropped on save', () => {
  const d = emptied(startB(), 1);
  expect(d.routine.variants).toEqual([b.variants[0], []]);
  expect(saved(d).variants).toHaveLength(1);
  expect(saved(d).items).toContainEqual({ variant_block: true });
});

test('the last variant gone removes the block', () => {
  const d = emptied(emptied(startB(), 0), 1);
  expect(blockAt(d.routine)).toBeGreaterThanOrEqual(0);
  expect(saved(d).variants).toEqual([]);
  expect(saved(d).items).not.toContainEqual({ variant_block: true });
});

test('the variant block moves in the main list', () => {
  expect(blockAt(b)).toBe(2);
  const d = moveItem(startB(), main(2), -1);
  expect(blockAt(d.routine)).toBe(1);
  expect(d.routine.items[2]).toEqual(b.items[1]);
});

test('moves stop at the ends and stay in their list', () => {
  const d = startB();
  expect(moveItem(d, main(0), -1)).toBe(d);
  expect(moveItem(d, main(b.items.length - 1), 1)).toBe(d);
  expect(moveItem(d, variant(0, 0), -1)).toBe(d);
  expect(moveItem(d, variant(9, 0), 1)).toBe(d);
  const moved = moveItem(d, variant(0, 0), 1);
  expect(moved.routine.variants[0]!.slice(0, 2)).toEqual([b.variants[0]![1], b.variants[0]![0]]);
  expect(moved.routine.items).toEqual(b.items);
});

test('the block is no item to remove or to number', () => {
  const d = startB();
  expect(removeItem(d, main(2))).toBe(d);
  expect(setItemNumber(d, main(2), 'sets', 5)).toBe(d);
  expect(removeItem(d, main(99))).toBe(d);
  expect(removeItem(d, main(0)).routine.items).toEqual(b.items.slice(1));
});

test('numbers clamp to the device limits', () => {
  const set = (field: 'sets' | 'reps' | 'restS', value: number) =>
    setItemNumber(startB(), main(0), field, value).routine.items[0];
  expect(set('sets', 11)).toMatchObject({ sets: 10 });
  expect(set('sets', 0)).toMatchObject({ sets: 1 });
  expect(set('reps', 0)).toMatchObject({ reps: 1 });
  expect(set('reps', 101)).toMatchObject({ reps: 100 });
  expect(set('restS', 607)).toMatchObject({ restS: 600 });
  expect(set('restS', -5)).toMatchObject({ restS: 0 });
  expect(set('restS', 52)).toMatchObject({ restS: 45 });
  expect(set('restS', 53)).toMatchObject({ restS: 60 });
  expect(set('sets', Number.NaN)).toEqual(b.items[0]);
});

test('a new item takes the exercise numbers', () => {
  const s = snapshotOf({
    exercises: seed.exercises.map((e) => (e.id === raises.id ? { ...e, sets: 12, reps: 8, restS: 100 } : e)),
  });
  const item = { kind: 'exercise', exerciseId: raises.id, sets: 10, reps: 8, restS: 105, extra: {} };
  expect(addExercise(startB(s), s, raises.id, 'main').routine.items.at(-1)).toEqual(item);
  const inVariant = addExercise(startB(s), s, raises.id, { variant: 1 });
  expect(inVariant.routine.variants[1]!.at(-1)).toEqual(item);
  expect(inVariant.routine.items).toEqual(b.items);
  const d = startB(s);
  expect(addExercise(d, s, 'f'.repeat(32), 'main')).toBe(d);
  expect(addExercise(d, s, raises.id, { variant: 2 })).toBe(d);
});

test('a new item takes the numbers of the edited copy', () => {
  const d = editExercise(startB(), seed, raises.id, { reps: 6 });
  expect(addExercise(d, seed, raises.id, 'main').routine.items.at(-1)).toMatchObject({ reps: 6 });
});

test('add variant to a routine without one', () => {
  const plain = addVariant(startRoutineDraft(seed, 'new'));
  expect(plain.routine.items).toEqual([{ kind: 'variant_block', extra: {} }]);
  expect(plain.routine.variants).toEqual([[]]);
  const more = addVariant(startB());
  expect(more.routine.items).toEqual(b.items);
  expect(more.routine.variants).toEqual([...b.variants, []]);
  // An empty variant alone is nothing to save.
  expect(isRoutineDirty(more, seed)).toBe(false);
});

test('exercise edits save with the routine', () => {
  const d = editExercise(startB(), seed, raises.id, { note: 'Deep' });
  expect(isRoutineDirty(d, seed)).toBe(true);
  const writes = routineDraftWrites(d, seed);
  // The routine itself is as stored: only the exercise is written.
  expect(writes.map((w) => w.kind)).toEqual(['exercise']);
  expect(writes[0]).toMatchObject({ id: raises.id, base_change_no: raises.changeNo, data: { note: 'Deep' } });
  const again = editExercise(d, seed, raises.id, { reps: 6 });
  expect(again.exercises[raises.id]).toMatchObject({ note: 'Deep', reps: 6 });
});

test('an exercise edited back is not written', () => {
  const d = editExercise(startB(), seed, raises.id, { note: 'Deep' });
  const back = editExercise(d, seed, raises.id, { note: raises.note });
  expect(back.exercises).toEqual({});
  expect(isRoutineDirty(back, seed)).toBe(false);
  const unknown = startB();
  expect(editExercise(unknown, seed, 'f'.repeat(32), { note: 'x' })).toBe(unknown);
});

test('exercise edits follow the exercise editor rules', () => {
  const s = snapshotOf({ exercises: seed.exercises.map((e) => (e.id === raises.id ? { ...e, short: 'LATER' } : e)) });
  const edited = (patch: Partial<Exercise>) => editExercise(startB(s), s, raises.id, patch).exercises[raises.id]!;
  expect(raises.equipment).toBe('dumbbell');
  expect(edited({ equipment: 'barbell' })).toMatchObject({ equipment: 'barbell', dumbbells: 1, handleId: null });
  expect(edited({ name: 'Lunges deep' })).toMatchObject({ name: 'Lunges deep', short: 'LUNGE' });
  expect(edited({ name: 'Lunges', short: 'SQ' })).toMatchObject({ short: 'SQ' });
  expect(edited({ primary: 'back', secondary: ['back', 'core'] }).secondary).toEqual(['core']);
  expect(edited({ note: 'x', id: 'f'.repeat(32) }).id).toBe(raises.id);
  const spaced = editExercise(startB(), seed, raises.id, { name: ' Lunges ' });
  expect(routineDraftWrites(spaced, seed)[0]!.data).toMatchObject({ name: 'Lunges' });
});

test('names and edited exercises are validated', () => {
  const { nameError } = copy.routines;
  const d = startB();
  const named = (name: string) => validateRoutine(setRoutineField(d, 'name', name));
  expect(validateRoutine(d)).toEqual({});
  expect(named('  ')).toEqual({ name: nameError });
  expect(named(` ${'x'.repeat(40)} `)).toEqual({});
  expect(named('x'.repeat(41))).toEqual({ name: nameError });
  expect(named('å'.repeat(21))).toEqual({ name: nameError });
  const held = exercise('Deadlifts');
  const bad = editExercise(d, seed, held.id, { name: '' });
  expect(validateRoutine(bad)).toEqual({ exercises: { [held.id]: copy.exercises.nameError } });
  // Out of the routine, its error could not be shown: it is not written and blocks nothing.
  const gone = removeItem(bad, main(0));
  expect(validateRoutine(gone)).toEqual({});
  expect(routineDraftWrites(gone, seed).map((w) => w.kind)).toEqual(['routine']);
});

test('delete routine leaves the rotation', () => {
  const writes = deleteRoutineWrites(seed, b.id);
  expect(writes).toHaveLength(2);
  expect(writes[0]).toMatchObject({ id: b.id, kind: 'routine', hidden: true, base_change_no: b.changeNo });
  expect(writes[0]!.data).toBe(b.raw);
  expect(writes[1]).toMatchObject({ kind: 'rotation', data: { routine_ids: [a.id] } });
  const outside = snapshotOf({ rotation: { ...seed.rotation!, routineIds: [a.id] } });
  expect(deleteRoutineWrites(outside, b.id)).toHaveLength(1);
  expect(deleteRoutineWrites(seed, 'f'.repeat(32))).toEqual([]);
});

// The only rotation record hidden: a write from base 0 would be stale every time.
test('a hidden rotation is written over, from its base', () => {
  const hidden = seedRecords.map((r) => (r.kind === 'rotation' ? { ...r, hidden: true, change_no: 41 } : r));
  const [write] = rotationWrites(buildSnapshot(hidden), [a.id]);
  expect(write).toMatchObject({ id: SEED_ROTATION_ID, hidden: false, base_change_no: 41, data: { routine_ids: [a.id] } });
});

test('the rotation is written over the stored one, else a new seed record', () => {
  const [stored] = rotationWrites(seed, [b.id, a.id]);
  expect(stored).toMatchObject({
    id: seed.rotation!.id,
    base_change_no: seed.rotation!.changeNo,
    data: { routine_ids: [b.id, a.id] },
  });
  expect(rotationWrites(snapshotOf({ rotation: null }), [a.id])).toEqual([
    { id: SEED_ROTATION_ID, kind: 'rotation', hidden: false, base_change_no: 0, data: { routine_ids: [a.id] } },
  ]);
});
