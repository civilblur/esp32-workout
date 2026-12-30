/** The rules of an exercise's editor, as the device's (`exercise.cpp`, rulings W23, W24, W39, W40). */
import type { WebWrite } from '../../../api/types';
import { BOARD_TEXT_RANGES } from '../../../model/boardGlyphs';
import { newId } from '../../../model/ids';
import {
  exerciseWrite,
  hiddenWrite,
  MUSCLE_GROUPS,
  routineWrite,
  utf8Length,
  type Equipment,
  type Exercise,
  type Routine,
} from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { withoutExercise } from '../../../model/routineRules';
import { variantName } from '../../../model/suggestion';
import { cleanName } from '../../../model/text';
import { copy } from '../../copy';

const words = copy.exercises;

const NAME_BYTES = 40;
const NOTE_BYTES = 160;
/** The server refuses more (`bad_how`). */
export const HOW_BYTES = 600;
const SHORT_LETTERS = 5;

export type ExerciseDraft = Exercise;

export function newExerciseDraft(): ExerciseDraft {
  return {
    id: newId(),
    hidden: false,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    name: '',
    short: null,
    primary: null,
    secondary: [],
    equipment: 'dumbbell',
    dumbbells: 2,
    weightG: 0,
    sets: 3,
    reps: 10,
    restS: 90,
    note: '',
    how: '',
    picture: null,
    pictureUpload: null,
    handleId: null,
  };
}

/** A character with no look of its own (a control, format or separator character, as a tab): its code, U+0009. */
const NO_LOOK = /[\p{Cc}\p{Cf}\p{Z}]/u;

/**
 * The characters of text the board's font cannot draw (it leaves them out), each once, in order; one with no look of
 * its own as its code, so the warning never shows a gap.
 */
export function unseenOnBoard(text: string): string[] {
  const drawn = (code: number) => code === 0x0a || BOARD_TEXT_RANGES.some(([from, to]) => code >= from && code <= to);
  const name = (ch: string) =>
    NO_LOOK.test(ch) ? `U+${ch.codePointAt(0)!.toString(16).toUpperCase().padStart(4, '0')}` : ch;
  return [...new Set(Array.from(text).filter((ch) => !drawn(ch.codePointAt(0)!)))].map(name);
}

export function validateExercise(d: ExerciseDraft): {
  name?: string;
  primary?: string;
  note?: string;
  how?: string;
} {
  const length = utf8Length(cleanName(d.name));
  return {
    ...(length < 1 || length > NAME_BYTES ? { name: words.nameError } : {}),
    ...(d.primary === null ? { primary: words.primaryError } : {}),
    ...(utf8Length(d.note) > NOTE_BYTES ? { note: words.noteError } : {}),
    ...(utf8Length(d.how) > HOW_BYTES ? { how: words.stepsError(HOW_BYTES) } : {}),
  };
}

export interface EquipmentOption {
  value: string;
  label: string;
  equipment: Equipment;
  handleId: string | null;
}

const option = (equipment: Equipment, label: string): EquipmentOption => ({
  value: equipment,
  label,
  equipment,
  handleId: null,
});

/** The default handle is named by none: an exercise on it follows whichever handle is the default. */
export function equipmentOptions(s: Snapshot): EquipmentOption[] {
  const others = s.handles
    .filter((handle) => !handle.hidden && !handle.isDefault)
    .sort((a, b) => a.name.localeCompare(b.name, 'en') || a.id.localeCompare(b.id))
    .map((handle) => ({
      value: `dumbbell:${handle.id}`,
      label: words.dumbbellWith(handle.name),
      equipment: 'dumbbell' as const,
      handleId: handle.id,
    }));
  return [
    option('dumbbell', words.dumbbellDefaultHandle),
    ...others,
    ...(['barbell', 'bodyweight', 'machine'] as const).map((each) => option(each, words.equipmentNames[each])),
  ];
}

/** The option that shows the exercise; a handle that is not listed reads as the default. */
export function equipmentValue(d: ExerciseDraft, s: Snapshot): string {
  if (d.equipment !== 'dumbbell') return d.equipment;
  const listed = equipmentOptions(s).find((o) => o.handleId !== null && o.handleId === d.handleId);
  return listed?.value ?? 'dumbbell';
}

export function setEquipment(d: ExerciseDraft, o: EquipmentOption): ExerciseDraft {
  const handleId = o.equipment === 'dumbbell' ? o.handleId : null;
  if (o.equipment === d.equipment) return { ...d, handleId };
  return { ...d, equipment: o.equipment, dumbbells: o.equipment === 'dumbbell' ? 2 : 1, handleId };
}

/** The device's `make_short_name`: the first word, cut to 5 letters, upper case. */
function shortOf(name: string): string {
  const word = name.split(' ').find((part) => part !== '') ?? '';
  return Array.from(word).slice(0, SHORT_LETTERS).join('').toUpperCase();
}

export function renameExercise(d: ExerciseDraft, name: string): ExerciseDraft {
  return { ...d, name, short: d.short === shortOf(d.name) ? shortOf(name) : d.short };
}

export function visibleExercises(s: Snapshot): Exercise[] {
  return s.exercises.filter((exercise) => !exercise.hidden);
}

/** "Shoulders + triceps". */
export function groupsLine(e: Exercise): string {
  const secondary = e.secondary.map((group) => copy.groups[group].toLowerCase()).join(', ');
  if (e.primary === null) return secondary;
  return secondary === '' ? copy.groups[e.primary] : words.groupsLine(copy.groups[e.primary], secondary);
}

const holds = (routine: Routine, exerciseId: string) =>
  routine.items.some((item) => item.kind === 'exercise' && item.exerciseId === exerciseId);

const variantsHolding = (routine: Routine, exerciseId: string) =>
  routine.variants.flatMap((items, index) =>
    items.some((item) => item.exerciseId === exerciseId) ? [variantName(routine, index)] : [],
  );

export function usedIn(s: Snapshot, exerciseId: string): string | null {
  const names = s.routines
    .filter((routine) => !routine.hidden)
    .flatMap((routine) => {
      if (holds(routine, exerciseId)) return [routine.name];
      const variants = variantsHolding(routine, exerciseId);
      return variants.length > 0 ? [`${routine.name} (${variants.join(', ')})`] : [];
    });
  return names.length > 0 ? names.join(', ') : null;
}

/** The exercise hidden, and every visible routine that holds it without it: one batch (W24). */
export function deleteExerciseWrites(s: Snapshot, exercise: Exercise): WebWrite[] {
  const routines = s.routines.filter(
    (routine) => !routine.hidden && (holds(routine, exercise.id) || variantsHolding(routine, exercise.id).length > 0),
  );
  return [
    hiddenWrite('exercise', exercise, true),
    ...routines.map((routine) => routineWrite(withoutExercise(routine, exercise.id))),
  ];
}

/** What a SAVE would store, the secondary groups in one order. */
const stored = (e: Exercise) => {
  const inOrder = MUSCLE_GROUPS.filter((group) => e.secondary.includes(group));
  const { data, hidden } = exerciseWrite({ ...e, secondary: inOrder });
  return JSON.stringify([hidden, data]);
};

/** Differs from its record; a new one, from an untouched new one. */
export function isExerciseDirty(d: ExerciseDraft, s: Snapshot): boolean {
  const record = s.exercises.find((e) => e.id === d.id) ?? { ...newExerciseDraft(), id: d.id };
  return stored(d) !== stored(record);
}
