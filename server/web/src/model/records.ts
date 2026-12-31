/**
 * The records of `protocol/README.md` as the pages use them. Parsing is lenient (R8): a missing or wrong-typed field
 * takes its default. What a record holds and the web does not read is kept, so a write never drops it (W9).
 */
import type { PulledRecord, WebWrite } from '../api/types';
import { isDay } from './days';
import { cleanLine, cleanText } from './text';

export const MUSCLE_GROUPS = [
  'chest',
  'back',
  'shoulders',
  'biceps',
  'triceps',
  'forearms',
  'core',
  'quads',
  'hamstrings',
  'glutes',
  'calves',
  'traps',
] as const;
export type MuscleGroup = (typeof MUSCLE_GROUPS)[number];

export const EQUIPMENT = ['dumbbell', 'barbell', 'bodyweight', 'machine'] as const;
export type Equipment = (typeof EQUIPMENT)[number];

export const REST_ALARMS = ['off', 'chime', 'pulse', 'bell', 'triple_beep'] as const;
export type RestAlarm = (typeof REST_ALARMS)[number];

/**
 * GLOSSARY "Alarm stops after": seconds after the rest's end (`rest_alarm_stop_s`). No Never (owner 2026-12-28: "the
 * never should not be an option"): a stored 0 reads as 10, like any other value not here.
 */
export const REST_ALARM_STOPS = [5, 10, 30] as const;
export type RestAlarmStop = (typeof REST_ALARM_STOPS)[number];

/**
 * The device's record limits (`session/model/equipment.h`, `exercises/model/exercise.h`), so a wrong or
 * hostile record never makes the dumbbell sums large: a plate weight past them reads as 0 (left out, never a real
 * 100 kg plate), a handle weight past them as a handle you can't load with (weight and count 0), counts are held to
 * them, and an exercise's dumbbells past them take the default.
 */
export const MAX_PLATE_WEIGHT_G = 100_000;
export const MAX_PLATE_COUNT = 1_000;
export const MAX_HANDLE_WEIGHT_G = 100_000;
export const MAX_HANDLE_COUNT = 100;
export const MAX_DUMBBELLS = 10;

type Data = Record<string, unknown>;

interface Base {
  id: string;
  hidden: boolean;
  changeNo: number;
  changedAtMs: number;
  /** The data's keys that no field here holds (W9). */
  extra: Data;
  /** The pulled data as it came (W9); `{}` for a new record. */
  raw: Data;
}

export interface Exercise extends Base {
  name: string;
  short: string | null;
  primary: MuscleGroup | null;
  secondary: MuscleGroup[];
  equipment: Equipment;
  dumbbells: number | null;
  weightG: number;
  sets: number;
  reps: number;
  restS: number;
  note: string;
  /** GLOSSARY "Exercise how-to": one step per line; empty when the record has none. */
  how: string;
  picture: string | null;
  /** GLOSSARY "Uploaded picture": its picture id. */
  pictureUpload: string | null;
  handleId: string | null;
}

export type ExerciseItem = {
  kind: 'exercise';
  exerciseId: string;
  sets: number;
  reps: number;
  restS: number;
  extra: Data;
};
export type RoutineItem = ExerciseItem | { kind: 'variant_block'; extra: Data };

export interface Routine extends Base {
  name: string;
  short: string | null;
  type: string;
  note: string;
  items: RoutineItem[];
  variants: ExerciseItem[][];
}

export interface Rotation extends Base {
  routineIds: string[];
}

export interface TrainingSettings extends Base {
  weeklyTarget: number;
  remindAfterDays: number;
  headsUpDays: number;
  sessionGapMin: number;
  restAlarm: RestAlarm;
  restAlarmStopS: RestAlarmStop;
}

export interface Session extends Base {
  routineId: string | null;
  variant: number | null;
  startedAtMs: number | null;
  day: string | null;
  /** GLOSSARY "Rest end": set once `+1 MIN` moved the end of the rest after `setId`. */
  rest: { setId: string; endsAtMs: number } | null;
}

export interface LoggedSet extends Base {
  sessionId: string;
  exerciseId: string;
  setNo: number;
  weightG: number;
  reps: number;
  loggedAtMs: number;
  /** GLOSSARY "Set correction": the id of the set this one corrects. */
  corrects: string | null;
}

/** GLOSSARY "Rest change": one `+1 MIN`, insert-only; `setId` alone decides which rest it moves. */
export interface RestChange extends Base {
  /** Information only; `null` on a record without one. */
  sessionId: string | null;
  setId: string;
  addMs: number;
}

export interface WeightPlate extends Base {
  weightG: number;
  count: number;
}

export interface Handle extends Base {
  name: string;
  weightG: number;
  count: number;
  isDefault: boolean;
}

/** A Home Assistant entity as a record keeps it: its id and the name it had when it was picked. */
export interface EntityChoice {
  entityId: string;
  name: string;
}

/** GLOSSARY "Rest alarm on Home Assistant". */
export const HA_REST_ALARMS = ['off', 'notify', 'speaker'] as const;
export type HaRestAlarm = (typeof HA_REST_ALARMS)[number];

/** GLOSSARY "Home Assistant settings": the `ha_settings` record. */
export interface HaSettings extends Base {
  /** GLOSSARY "Media player": what the media bar shows. */
  mediaPlayer: EntityChoice | null;
  /** GLOSSARY "Playback control" (`media_control`): where play/pause, next and previous go; `null`: the media player. */
  mediaControl: EntityChoice | null;
  /** GLOSSARY "Volume control" (`media_volume`): where a volume slide goes; `null`: the media player. */
  mediaVolume: EntityChoice | null;
  /** GLOSSARY "Volume level" (`media_volume_level`): whose level the volume shows; `null`: the volume control. */
  mediaVolumeLevel: EntityChoice | null;
  presenceSensor: EntityChoice | null;
  referenceLight: EntityChoice | null;
  /** 1–100. */
  referenceMaxPct: number;
  /** `notify.<service>`; its name comes from the id (GLOSSARY "Notify action"). */
  notifyAction: string | null;
  autoWorkoutMusic: boolean;
  haRestAlarm: HaRestAlarm;
  /**
   * GLOSSARY "Alarm speaker" (`rest_alarm_speakers`, an older record's single `rest_alarm_speaker` as a list of one):
   * where SPEAKER plays, every one at once, at most `MAX_ALARM_SPEAKERS`, none twice; empty: the media player.
   */
  restAlarmSpeakers: EntityChoice[];
}

/** GLOSSARY "Trigger record": one trigger button. */
export interface TriggerButton extends Base {
  label: string;
  entityId: string;
  order: number;
  workoutMusic: boolean;
}

export type Parsed =
  | { kind: 'exercise'; value: Exercise }
  | { kind: 'routine'; value: Routine }
  | { kind: 'rotation'; value: Rotation }
  | { kind: 'settings'; value: TrainingSettings }
  | { kind: 'session'; value: Session }
  | { kind: 'set'; value: LoggedSet }
  | { kind: 'weight_chip'; value: WeightPlate }
  | { kind: 'handle'; value: Handle }
  | { kind: 'ha_settings'; value: HaSettings }
  | { kind: 'trigger'; value: TriggerButton }
  | { kind: 'rest_change'; value: RestChange };

export const SEED_SETTINGS_ID = 'e4e53ab7f7349569bc7546f9eccb9f85';
export const SEED_ROTATION_ID = '74d6a05d3fc075f17322ad6a1afd22e9';
/** `ha_settings` `main`: SHA-256 of `sibyl-seed/ha_settings/main`, its first 32 hex. */
export const SEED_HA_SETTINGS_ID = '9b136563f5e411d4799922166284d2b5';

export const defaultHaSettings: Omit<HaSettings, keyof Base> = {
  mediaPlayer: null,
  mediaControl: null,
  mediaVolume: null,
  mediaVolumeLevel: null,
  presenceSensor: null,
  referenceLight: null,
  referenceMaxPct: 70,
  notifyAction: null,
  autoWorkoutMusic: false,
  haRestAlarm: 'off',
  restAlarmSpeakers: [],
};

/** The most Alarm speakers a record holds (`protocol/README.md`, as the board). */
export const MAX_ALARM_SPEAKERS = 8;

export const defaultSettings: Omit<TrainingSettings, keyof Base> = {
  weeklyTarget: 2,
  remindAfterDays: 3,
  headsUpDays: 1,
  sessionGapMin: 120,
  restAlarm: 'chime',
  restAlarmStopS: 10,
};

/** A field's reader: `undefined` when the value is not one. */
type Read<T> = (value: unknown) => T | undefined;

const text: Read<string> = (v) => (typeof v === 'string' ? v : undefined);
const whole: Read<number> = (v) => (typeof v === 'number' && Number.isSafeInteger(v) ? v : undefined);
const positive: Read<number> = (v) => (whole(v) !== undefined && (v as number) > 0 ? (v as number) : undefined);
const within =
  (min: number, max: number): Read<number> =>
  (v) =>
    whole(v) !== undefined && (v as number) >= min && (v as number) <= max ? (v as number) : undefined;
const held = (value: number, max: number) => Math.min(Math.max(value, 0), max);
const flag: Read<boolean> = (v) => (typeof v === 'boolean' ? v : undefined);
const list: Read<unknown[]> = (v) => (Array.isArray(v) ? v : undefined);
const object = (v: unknown): Data => (typeof v === 'object' && v !== null && !Array.isArray(v) ? (v as Data) : {});
const orNull =
  <T>(read: Read<T>): Read<T | null> =>
  (v) =>
    v === null ? null : read(v);
const oneOf =
  <T extends string | number>(all: readonly T[]): Read<T> =>
  (v) =>
    all.find((each) => each === v);
const day: Read<string> = (v) => (typeof v === 'string' && isDay(v) ? v : undefined);
const restMoved: Read<Session['rest']> = (v) => {
  const { set_id: setId, ends_at_ms: endsAtMs } = object(v);
  const end = whole(endsAtMs);
  return typeof setId === 'string' && end !== undefined ? { setId, endsAtMs: end } : undefined;
};

const entity: Read<EntityChoice> = (v) => {
  const { entity_id: entityId, name } = object(v);
  if (typeof entityId !== 'string' || entityId === '') return undefined;
  return { entityId, name: typeof name === 'string' && name !== '' ? name : entityId };
};
/** The Alarm speakers' list: entries without an id, an id again and those past the most are left out. */
const entities: Read<EntityChoice[]> = (v) => {
  if (!Array.isArray(v)) return undefined;
  const kept: EntityChoice[] = [];
  for (const item of v) {
    if (kept.length === MAX_ALARM_SPEAKERS) break;
    const choice = entity(item);
    if (choice && !kept.some((k) => k.entityId === choice.entityId)) kept.push(choice);
  }
  return kept;
};
const notifyId: Read<string> = (v) => (typeof v === 'string' && /^notify\.[a-z0-9_]+$/.test(v) ? v : undefined);

/** A weight no plate or handle can be reads as 0. */
const realOr0 = (weightG: number, max: number) => (weightG >= 0 && weightG <= max ? weightG : 0);

/** Takes the fields out of an object; a value leaves `rest` only when it parsed. */
function reader(data: unknown) {
  const rest: Data = { ...object(data) };
  function take<T>(key: string, read: Read<T>, fallback: T): T {
    const value = Object.hasOwn(rest, key) ? read(rest[key]) : undefined;
    if (value === undefined) return fallback;
    delete rest[key];
    return value;
  }
  return { take, rest };
}

function exerciseItem(item: unknown): ExerciseItem[] {
  const { take, rest } = reader(item);
  const exerciseId = take('exercise_id', text, '');
  // As the device: an item without an exercise is none.
  if (exerciseId === '') return [];
  const sets = take('sets', whole, 3);
  const reps = take('reps', whole, 10);
  const restS = take('rest_s', whole, 90);
  return [{ kind: 'exercise', exerciseId, sets, reps, restS, extra: rest }];
}

function routineItem(item: unknown): RoutineItem[] {
  const { take, rest } = reader(item);
  return take('variant_block', (v) => (v === true ? v : undefined), false)
    ? [{ kind: 'variant_block', extra: rest }]
    : exerciseItem(item);
}

/** `null` for a kind the web does not know, and for a set that neither the device nor the server counts. */
export function parseRecord(r: PulledRecord): Parsed | null {
  const { take, rest } = reader(r.data);
  const base: Base = {
    id: r.id,
    hidden: r.hidden,
    changeNo: r.change_no,
    changedAtMs: r.changed_at_ms,
    extra: rest,
    raw: r.data,
  };
  switch (r.kind) {
    case 'exercise':
      return {
        kind: r.kind,
        value: {
          ...base,
          name: take('name', text, ''),
          short: take('short', orNull(text), null),
          primary: take('primary', orNull(oneOf(MUSCLE_GROUPS)), null),
          secondary: take('secondary', list, []).flatMap((v) => oneOf(MUSCLE_GROUPS)(v) ?? []),
          equipment: take('equipment', oneOf(EQUIPMENT), 'machine'),
          dumbbells: take('dumbbells', within(1, MAX_DUMBBELLS), null),
          weightG: take('weight_g', whole, 0),
          sets: take('sets', whole, 3),
          reps: take('reps', whole, 10),
          restS: take('rest_s', whole, 90),
          note: take('note', text, ''),
          how: take('how', text, ''),
          picture: take('picture', orNull(text), null),
          pictureUpload: take('picture_upload', orNull(text), null),
          handleId: take('handle_id', orNull(text), null),
        },
      };
    case 'routine':
      return {
        kind: r.kind,
        value: {
          ...base,
          name: take('name', text, ''),
          short: take('short', orNull(text), null),
          type: take('type', text, ''),
          note: take('note', text, ''),
          items: take('items', list, []).flatMap(routineItem),
          // An empty variant stays: variants are numbered.
          variants: take('variants', list, []).map((items) => (list(items) ?? []).flatMap(exerciseItem)),
        },
      };
    case 'rotation':
      return {
        kind: r.kind,
        value: { ...base, routineIds: take('routine_ids', list, []).flatMap((v) => text(v) ?? []) },
      };
    case 'settings':
      return {
        kind: r.kind,
        value: {
          ...base,
          // As the device and the server: a target below 1 is the default.
          weeklyTarget: take('weekly_target', positive, defaultSettings.weeklyTarget),
          remindAfterDays: take('remind_after_days', whole, defaultSettings.remindAfterDays),
          headsUpDays: take('heads_up_days', whole, defaultSettings.headsUpDays),
          sessionGapMin: take('session_gap_min', whole, defaultSettings.sessionGapMin),
          restAlarm: take('rest_alarm', oneOf(REST_ALARMS), defaultSettings.restAlarm),
          restAlarmStopS: take('rest_alarm_stop_s', oneOf(REST_ALARM_STOPS), defaultSettings.restAlarmStopS),
        },
      };
    case 'session':
      return {
        kind: r.kind,
        value: {
          ...base,
          routineId: take('routine_id', orNull(text), null),
          variant: take('variant', orNull(positive), null),
          startedAtMs: take('started_at_ms', whole, null),
          day: take('day', day, null),
          rest: take('rest', restMoved, null),
        },
      };
    case 'set': {
      const sessionId = take('session_id', text, null);
      const exerciseId = take('exercise_id', text, null);
      const weightG = take('weight_g', whole, null);
      const reps = take('reps', whole, null);
      if (sessionId === null || exerciseId === null || weightG === null || reps === null) return null;
      const setNo = take('set_no', whole, 1);
      const loggedAtMs = take('logged_at_ms', whole, r.changed_at_ms);
      const corrects = take('corrects', text, null);
      return { kind: r.kind, value: { ...base, sessionId, exerciseId, setNo, weightG, reps, loggedAtMs, corrects } };
    }
    case 'rest_change': {
      // `set_id` alone decides which rest it moves; without it or a whole `add_ms` it is none (as the server, the board).
      const sessionId = take('session_id', text, null);
      const setId = take('set_id', text, null);
      const addMs = take('add_ms', whole, null);
      if (setId === null || addMs === null) return null;
      return { kind: r.kind, value: { ...base, sessionId, setId, addMs } };
    }
    case 'weight_chip':
      return {
        kind: r.kind,
        value: {
          ...base,
          weightG: realOr0(take('weight_g', whole, 0), MAX_PLATE_WEIGHT_G),
          count: held(take('count', whole, 0), MAX_PLATE_COUNT),
        },
      };
    case 'handle': {
      const name = take('name', text, '');
      const weightG = take('weight_g', whole, 0);
      const count = take('count', whole, 0);
      const isReal = weightG >= 0 && weightG <= MAX_HANDLE_WEIGHT_G;
      return {
        kind: r.kind,
        value: {
          ...base,
          name,
          weightG: isReal ? weightG : 0,
          count: isReal ? held(count, MAX_HANDLE_COUNT) : 0,
          isDefault: take('is_default', flag, false),
        },
      };
    }
    case 'ha_settings': {
      // The list wins; an older record's single speaker is a list of one (owner 2026-12-29: several speakers).
      const single = take('rest_alarm_speaker', orNull(entity), null);
      const speakers = take<EntityChoice[] | null>('rest_alarm_speakers', entities, null);
      return {
        kind: r.kind,
        value: {
          ...base,
          mediaPlayer: take('media_player', orNull(entity), null),
          mediaControl: take('media_control', orNull(entity), null),
          mediaVolume: take('media_volume', orNull(entity), null),
          mediaVolumeLevel: take('media_volume_level', orNull(entity), null),
          presenceSensor: take('presence_sensor', orNull(entity), null),
          referenceLight: take('reference_light', orNull(entity), null),
          referenceMaxPct: take('reference_max_pct', within(1, 100), defaultHaSettings.referenceMaxPct),
          notifyAction: take('notify_action', orNull(notifyId), null),
          autoWorkoutMusic: take('auto_workout_music', flag, false),
          haRestAlarm: take('ha_rest_alarm', oneOf(HA_REST_ALARMS), 'off'),
          restAlarmSpeakers: speakers ?? (single ? [single] : []),
        },
      };
    }
    case 'trigger':
      return {
        kind: r.kind,
        value: {
          ...base,
          label: take('label', text, ''),
          entityId: take('entity_id', text, ''),
          order: take('order', whole, 0),
          workoutMusic: take('workout_music', flag, false),
        },
      };
    default:
      return null;
  }
}

function write(kind: string, v: Base, hidden: boolean, data: Data): WebWrite {
  return { id: v.id, kind, hidden, data, base_change_no: v.changeNo };
}

function itemData(item: RoutineItem): Data {
  return item.kind === 'variant_block'
    ? { ...item.extra, variant_block: true }
    : { ...item.extra, exercise_id: item.exerciseId, sets: item.sets, reps: item.reps, rest_s: item.restS };
}

export function exerciseWrite(e: Exercise, hidden = e.hidden): WebWrite {
  return write('exercise', e, hidden, {
    ...e.extra,
    // Typed texts are cleaned to the server's content rules (`text.ts`): a pasted tab is never refused.
    name: cleanText(e.name, false),
    short: cleanLine(e.short),
    primary: e.primary,
    secondary: e.secondary,
    equipment: e.equipment,
    // Optional on the wire: absent, not null.
    ...(e.dumbbells === null ? {} : { dumbbells: e.dumbbells }),
    weight_g: e.weightG,
    sets: e.sets,
    reps: e.reps,
    rest_s: e.restS,
    note: cleanText(e.note, true),
    how: cleanText(e.how, true),
    picture: e.picture,
    // Optional on the wire: absent, not null.
    ...(e.pictureUpload === null ? {} : { picture_upload: e.pictureUpload }),
    handle_id: e.handleId,
  });
}

export function routineWrite(r: Routine, hidden = r.hidden): WebWrite {
  return write('routine', r, hidden, {
    ...r.extra,
    name: cleanText(r.name, false),
    short: cleanLine(r.short),
    type: cleanText(r.type, false),
    note: cleanText(r.note, true),
    items: r.items.map(itemData),
    variants: r.variants.map((items) => items.map(itemData)),
  });
}

export function rotationWrite(r: Rotation, hidden = r.hidden): WebWrite {
  return write('rotation', r, hidden, { ...r.extra, routine_ids: r.routineIds });
}

/** A stop the board keeps as it is (its `take_int`): a whole number in int32; anything else is written as 10. */
const keptStop = (value: unknown): value is number =>
  Number.isInteger(value) && Math.abs(value as number) <= 2 ** 31 - 1;

export function settingsWrite(s: TrainingSettings, hidden = s.hidden): WebWrite {
  return write('settings', s, hidden, {
    ...s.extra,
    weekly_target: s.weeklyTarget,
    remind_after_days: s.remindAfterDays,
    heads_up_days: s.headsUpDays,
    session_gap_min: s.sessionGapMin,
    rest_alarm: s.restAlarm,
    // A stop the web does not know stays in `extra` (it reads as 10): kept as it was unless another stop is picked,
    // as the board keeps a whole number (picking 10 over it changes nothing anyone sees); junk is written as 10.
    rest_alarm_stop_s:
      keptStop(s.extra.rest_alarm_stop_s) && s.restAlarmStopS === defaultSettings.restAlarmStopS
        ? s.extra.rest_alarm_stop_s
        : s.restAlarmStopS,
  });
}

export function plateWrite(c: WeightPlate, hidden = c.hidden): WebWrite {
  return write('weight_chip', c, hidden, { ...c.extra, weight_g: c.weightG, count: c.count });
}

export function handleWrite(h: Handle, hidden = h.hidden): WebWrite {
  return write('handle', h, hidden, {
    ...h.extra,
    name: h.name,
    weight_g: h.weightG,
    count: h.count,
    is_default: h.isDefault,
  });
}

const entityData = (choice: EntityChoice | null) =>
  choice === null ? null : { entity_id: choice.entityId, name: choice.name };

export function haSettingsWrite(s: HaSettings, hidden = s.hidden): WebWrite {
  return write('ha_settings', s, hidden, {
    ...s.extra,
    media_player: entityData(s.mediaPlayer),
    presence_sensor: entityData(s.presenceSensor),
    reference_light: entityData(s.referenceLight),
    reference_max_pct: s.referenceMaxPct,
    notify_action: s.notifyAction,
    auto_workout_music: s.autoWorkoutMusic,
    ha_rest_alarm: s.haRestAlarm,
    media_control: entityData(s.mediaControl),
    media_volume: entityData(s.mediaVolume),
    media_volume_level: entityData(s.mediaVolumeLevel),
    // The first for a board or web from before, then the list.
    rest_alarm_speaker: entityData(s.restAlarmSpeakers[0] ?? null),
    rest_alarm_speakers: s.restAlarmSpeakers.map((speaker) => entityData(speaker)),
  });
}

export function triggerWrite(t: TriggerButton, hidden = t.hidden): WebWrite {
  return write('trigger', t, hidden, {
    ...t.extra,
    label: t.label,
    entity_id: t.entityId,
    order: t.order,
    workout_music: t.workoutMusic,
  });
}

/** Hides or shows a record with its stored data untouched (W9): the only write of a session. */
export function hiddenWrite(kind: string, v: Base, hidden: boolean): WebWrite {
  return write(kind, v, hidden, v.raw);
}

/** A text's length in bytes of UTF-8, as the device's limits count it (W39). */
export function utf8Length(s: string): number {
  return new TextEncoder().encode(s).length;
}
