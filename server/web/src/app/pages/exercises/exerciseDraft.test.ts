import { snapshotOf } from '../../../../test/snapshot';
import type { Exercise, Handle } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import {
  deleteExerciseWrites,
  equipmentOptions,
  equipmentValue,
  isExerciseDirty,
  newExerciseDraft,
  renameExercise,
  setEquipment,
  usedIn,
  unseenOnBoard,
  validateExercise,
  visibleExercises,
} from './exerciseDraft';

const seed = snapshotOf();
const exercise = (name: string, s: Snapshot = seed): Exercise => s.exercises.find((e) => e.name === name)!;

const handle = (id: string, name: string, isDefault = false): Handle => ({
  id,
  hidden: false,
  changeNo: 1,
  changedAtMs: 0,
  extra: {},
  raw: {},
  name,
  weightG: 2000,
  count: 1,
  isDefault,
});
const withHandles = snapshotOf({
  handles: [...seed.handles, handle('h'.repeat(32), 'EZ bar'), { ...handle('i'.repeat(32), 'Old'), hidden: true }],
});
const option = (label: string) => equipmentOptions(withHandles).find((o) => o.label === label)!;

test('used in names routines and variants', () => {
  expect(usedIn(seed, exercise('Biceps curls').id)).toBe('Routine A (A1), Routine B (B1)');
  expect(usedIn(seed, exercise('Deadlifts').id)).toBe('Routine B');
  expect(usedIn(seed, exercise('Standing calf raises').id)).toBe('Routine A, Routine B');
  expect(usedIn(seed, 'f'.repeat(32))).toBeNull();
  const hidden = snapshotOf({ routines: seed.routines.map((r) => ({ ...r, hidden: true })) });
  expect(usedIn(hidden, exercise('Deadlifts').id)).toBeNull();
});

test('delete_exercise_leaves_routines_in_one_batch', () => {
  const twists = exercise('Russian twists');
  const writes = deleteExerciseWrites(seed, twists);
  const [a, b] = seed.routines;
  expect(writes).toHaveLength(3);
  expect(writes[0]).toEqual({
    id: twists.id,
    kind: 'exercise',
    hidden: true,
    data: twists.raw,
    base_change_no: twists.changeNo,
  });
  expect(writes.slice(1).map((w) => [w.id, w.kind, w.hidden, w.base_change_no])).toEqual([
    [a!.id, 'routine', false, a!.changeNo],
    [b!.id, 'routine', false, b!.changeNo],
  ]);
  for (const write of writes.slice(1)) expect(JSON.stringify(write.data)).not.toContain(twists.id);
});

test('a new exercise has the device defaults and needs a name and a group', () => {
  const draft = newExerciseDraft();
  expect(draft).toMatchObject({
    changeNo: 0,
    restS: 90,
    sets: 3,
    reps: 10,
    equipment: 'dumbbell',
    dumbbells: 2,
    weightG: 0,
    primary: null,
    handleId: null,
  });
  expect(draft.id).toMatch(/^[0-9a-f]{32}$/);
  expect(validateExercise({ ...draft, name: '  ' })).toEqual({
    name: copy.exercises.nameError,
    primary: copy.exercises.primaryError,
  });
});

test('names and notes keep to the device limits', () => {
  const draft = { ...newExerciseDraft(), primary: 'chest' as const };
  expect(validateExercise({ ...draft, name: ` ä${'a'.repeat(38)} ` })).toEqual({});
  expect(validateExercise({ ...draft, name: `ä${'a'.repeat(39)}` })).toEqual({ name: copy.exercises.nameError });
  expect(validateExercise({ ...draft, name: 'a', note: 'a'.repeat(160) })).toEqual({});
  expect(validateExercise({ ...draft, name: 'a', note: 'a'.repeat(161) })).toEqual({
    note: copy.exercises.noteError,
  });
});

test('the steps keep to 600 bytes', () => {
  const draft = { ...newExerciseDraft(), name: 'a', primary: 'chest' as const };
  expect(draft.how).toBe('');
  expect(validateExercise({ ...draft, how: 'a'.repeat(600) })).toEqual({});
  expect(validateExercise({ ...draft, how: 'ä'.repeat(300) })).toEqual({});
  expect(validateExercise({ ...draft, how: `${'ä'.repeat(300)}a` })).toEqual({ how: copy.exercises.stepsError(600) });
});

test("the characters the board's font cannot draw, each once", () => {
  expect(unseenOnBoard('1. Up.\n2. Down, 2 s – ändå… ×')).toEqual([]);
  expect(unseenOnBoard('💪 Lift 漢 💪\t')).toEqual(['💪', '漢', 'U+0009']);
});

test('a character with no look of its own is named by its code', () => {
  // A tab, a zero-width space, a line separator: shown as is, the warning would read as a gap.
  expect(unseenOnBoard('a\tb\u200bc\u2028d\u0001')).toEqual(['U+0009', 'U+200B', 'U+2028', 'U+0001']);
});

test('the equipment select names the handles', () => {
  expect(equipmentOptions(withHandles).map((o) => o.label)).toEqual([
    'Dumbbell, default handle',
    'Dumbbell, EZ bar',
    'Barbell',
    'Bodyweight',
    'Machine',
  ]);
  const curls = exercise('Biceps curls');
  const value = (handleId: string | null) => equipmentValue({ ...curls, handleId }, withHandles);
  expect(value('h'.repeat(32))).toBe(option('Dumbbell, EZ bar').value);
  // The default handle, a removed one and none all read as the default.
  for (const id of [null, seed.handles[0]!.id, 'i'.repeat(32)]) {
    expect(value(id)).toBe(option('Dumbbell, default handle').value);
  }
});

test('changing equipment resets the dumbbell count and the handle', () => {
  const bench = setEquipment(exercise('Bench press'), option('Dumbbell, default handle'));
  expect(bench).toMatchObject({ equipment: 'dumbbell', dumbbells: 2, handleId: null });
  const curls = { ...exercise('Biceps curls'), dumbbells: 1, handleId: 'h'.repeat(32) };
  expect(setEquipment(curls, option('Barbell'))).toMatchObject({ dumbbells: 1, handleId: null });
  // Another handle of the same equipment keeps the count.
  expect(setEquipment(curls, option('Dumbbell, default handle'))).toMatchObject({ dumbbells: 1, handleId: null });
  expect(setEquipment(exercise('Biceps curls'), option('Dumbbell, EZ bar')).handleId).toBe('h'.repeat(32));
});

test('a derived short name follows the rename', () => {
  const bench = { ...exercise('Bench press'), short: 'BENCH' };
  expect(renameExercise(bench, 'Incline press')).toMatchObject({ name: 'Incline press', short: 'INCLI' });
  expect(renameExercise(bench, ' öl  lyft').short).toBe('ÖL');
  expect(renameExercise({ ...bench, short: 'BP' }, 'Incline press').short).toBe('BP');
  expect(renameExercise({ ...bench, short: null }, 'Incline press').short).toBeNull();
});

test('dirty means differing from the stored record', () => {
  const press = exercise('Shoulder press');
  expect(isExerciseDirty({ ...press }, seed)).toBe(false);
  expect(isExerciseDirty({ ...press, restS: 105 }, seed)).toBe(true);
  expect(isExerciseDirty({ ...press, secondary: [...press.secondary].reverse() }, seed)).toBe(false);
  const fresh = newExerciseDraft();
  expect(isExerciseDirty(fresh, seed)).toBe(false);
  expect(isExerciseDirty({ ...fresh, name: 'x' }, seed)).toBe(true);
});

test('hidden exercises are not listed', () => {
  const s = snapshotOf({ exercises: seed.exercises.map((e) => ({ ...e, hidden: e.name !== 'Deadlifts' })) });
  expect(visibleExercises(s).map((e) => e.name)).toEqual(['Deadlifts']);
});
