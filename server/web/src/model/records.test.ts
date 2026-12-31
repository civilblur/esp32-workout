import { readdirSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';

import { seedRecords } from '../../test/snapshot';
import type { PulledRecord } from '../api/types';
import {
  plateWrite,
  defaultSettings,
  exerciseWrite,
  handleWrite,
  hiddenWrite,
  MAX_DUMBBELLS,
  MAX_HANDLE_COUNT,
  MAX_PLATE_COUNT,
  MAX_PLATE_WEIGHT_G,
  MUSCLE_GROUPS,
  parseRecord,
  REST_ALARM_STOPS,
  rotationWrite,
  routineWrite,
  SEED_HA_SETTINGS_ID,
  SEED_ROTATION_ID,
  SEED_SETTINGS_ID,
  settingsWrite,
  utf8Length,
  type Parsed,
} from './records';

const FIXTURES = resolve(process.cwd(), '../../protocol/fixtures/records');

function fixture(name: string): PulledRecord {
  return { ...(JSON.parse(readFileSync(`${FIXTURES}/${name}.json`, 'utf8')) as PulledRecord), change_no: 42 };
}

function parsed<K extends Parsed['kind']>(record: PulledRecord, kind: K): Extract<Parsed, { kind: K }>['value'] {
  const result = parseRecord(record);
  expect(result?.kind).toBe(kind);
  return result?.value as never;
}

test('the protocol fixtures parse', () => {
  // <kind>.json or <kind>-<variant>.json, at least one of every kind the app reads.
  const kinds = new Set<string>();
  for (const file of readdirSync(FIXTURES)) {
    expect(file).toMatch(/^[a-z_]+(-[a-z0-9_-]+)?\.json$/);
    const name = file.replace('.json', '');
    const kind = name.split('-')[0];
    expect(parseRecord(fixture(name))?.kind).toBe(kind);
    kinds.add(kind!);
  }
  const every: Record<Parsed['kind'], true> = {
    exercise: true,
    routine: true,
    rotation: true,
    settings: true,
    session: true,
    set: true,
    weight_chip: true,
    handle: true,
    ha_settings: true,
    trigger: true,
    rest_change: true,
  };
  expect([...kinds].sort()).toEqual(Object.keys(every).sort());
  expect(parsed(fixture('exercise'), 'exercise')).toMatchObject({
    name: 'Dumbbell shoulder press',
    short: 'Press',
    primary: 'shoulders',
    secondary: ['triceps', 'chest'],
    equipment: 'dumbbell',
    dumbbells: 2,
    weightG: 12000,
    changeNo: 42,
    changedAtMs: 1797800000000,
    extra: {},
  });
  expect(parsed(fixture('set'), 'set')).toMatchObject({ setNo: 1, weightG: 60000, reps: 8, loggedAtMs: 1797872520000 });
  expect(parsed(fixture('session'), 'session')).toMatchObject({ variant: 1, day: '2026-12-21' });
  expect(parsed(fixture('ha_settings'), 'ha_settings')).toMatchObject({
    mediaPlayer: { entityId: 'media_player.living_room', name: 'Living room' },
    referenceLight: null,
    notifyAction: 'notify.mobile_app_phone',
    haRestAlarm: 'speaker',
    mediaControl: null,
    mediaVolume: { entityId: 'media_player.living_room_amp', name: 'Living room amp' },
    // The list wins over the single key a board from before reads.
    restAlarmSpeakers: [
      { entityId: 'media_player.kitchen', name: 'Kitchen' },
      { entityId: 'media_player.bedroom', name: 'Bedroom' },
    ],
    // The voice the Speaker spoke with until 2026-12-28: ignored, kept as it was.
    extra: { ha_rest_alarm_voice: { entity_id: 'tts.piper', name: 'Piper' } },
  });
  expect(parsed(fixture('trigger'), 'trigger')).toMatchObject({
    label: 'Workout music',
    entityId: 'script.workout_music',
    order: 0,
    workoutMusic: true,
  });
});

test('the seed parses', () => {
  expect(seedRecords).toHaveLength(23);
  const all = seedRecords.map((record) => parseRecord(record));
  expect(all.filter((p) => p === null)).toEqual([]);
  expect(all.find((p) => p?.kind === 'ha_settings')?.value.id).toBe(SEED_HA_SETTINGS_ID);
  expect(all.filter((p) => p?.kind === 'exercise')).toHaveLength(15);
  const routineB = all.find((p) => p?.kind === 'routine' && p.value.name === 'Routine B');
  expect(routineB?.kind === 'routine' && routineB.value.items[2]?.kind).toBe('variant_block');
  expect(all.find((p) => p?.kind === 'settings')?.value.id).toBe(SEED_SETTINGS_ID);
  expect(all.find((p) => p?.kind === 'rotation')?.value.id).toBe(SEED_ROTATION_ID);
});

test('the muscle groups are in protocol order', () => {
  expect(MUSCLE_GROUPS.join(' ')).toBe(
    'chest back shoulders biceps triceps forearms core quads hamstrings glutes calves traps',
  );
});

test('an unknown kind is null', () => {
  expect(parseRecord({ ...fixture('handle'), kind: 'scene_button' })).toBeNull();
});

test('a missing or wrong-typed field takes the default', () => {
  const data = { name: 7, primary: 'neck', secondary: ['chest', 'neck', 3], equipment: 'band', sets: '3', reps: 8.5 };
  const exercise = parsed({ ...fixture('exercise'), data }, 'exercise');
  expect(exercise).toMatchObject({
    name: '',
    short: null,
    primary: null,
    secondary: ['chest'],
    equipment: 'machine',
    dumbbells: null,
    weightG: 0,
    sets: 3,
    reps: 10,
    restS: 90,
    note: '',
    how: '',
    picture: null,
    handleId: null,
  });
  // What did not parse stays aside; the write puts the default over it (W9).
  expect(exercise.extra).toEqual({ name: 7, primary: 'neck', equipment: 'band', sets: '3', reps: 8.5 });
  expect(exerciseWrite(exercise).data).toMatchObject({ equipment: 'machine', sets: 3, reps: 10 });
  expect(exerciseWrite(exercise).data).not.toHaveProperty('dumbbells');
});

test('the exercise how-to reads, writes, and is empty when absent or not text', () => {
  const record = fixture('exercise');
  const exercise = parsed(record, 'exercise');
  expect(exercise.how).toBe('1. Sit tall, dumbbells at shoulder height.\n2. Press straight up.\n3. Lower in 2 s.');
  expect(exerciseWrite({ ...exercise, how: '1. Up.\n2. Down.' }).data.how).toBe('1. Up.\n2. Down.');
  const older = Object.fromEntries(Object.entries(record.data).filter(([key]) => key !== 'how'));
  expect(parsed({ ...record, data: older }, 'exercise').how).toBe('');
  // A record from before the how-to is written with an empty one, as the device writes it.
  expect(exerciseWrite(parsed({ ...record, data: older }, 'exercise')).data.how).toBe('');
  expect(parsed({ ...record, data: { ...older, how: 7 } }, 'exercise').how).toBe('');
});

test('every seeded exercise says how to do it', () => {
  for (const record of seedRecords.filter((r) => r.kind === 'exercise')) {
    const exercise = parsed(record, 'exercise');
    expect(exercise.how, exercise.name).toMatch(/^1\. /);
    expect(utf8Length(exercise.how)).toBeLessThanOrEqual(600);
    expect(exercise.note).toBe('');
  }
});

test('a set the device and the server do not count is not parsed', () => {
  const set = fixture('set');
  for (const key of ['session_id', 'exercise_id', 'weight_g', 'reps']) {
    expect(parseRecord({ ...set, data: { ...set.data, [key]: null } })).toBeNull();
  }
  // As the server: a set without its time takes the record's.
  const untimed = parsed({ ...set, data: { ...set.data, logged_at_ms: undefined } }, 'set');
  expect(untimed.loggedAtMs).toBe(set.changed_at_ms);
});

test('a session day that is no date is null', () => {
  const session = fixture('session');
  for (const day of ['2026-02-30', '2026-2-3', 20261221]) {
    expect(parsed({ ...session, data: { ...session.data, day } }, 'session').day).toBeNull();
  }
});

test('settings take the device defaults', () => {
  const settings = parsed(fixture('settings'), 'settings');
  expect(settings).toMatchObject(defaultSettings);
  expect(defaultSettings).toEqual({
    weeklyTarget: 2,
    remindAfterDays: 3,
    headsUpDays: 1,
    sessionGapMin: 120,
    restAlarm: 'chime',
    restAlarmStopS: 10,
  });
  expect(parsed({ ...fixture('settings'), data: { weekly_target: 0 } }, 'settings').weeklyTarget).toBe(2);
});

test('the alarm stops after 5, 10 or 30 s; anything else, the old Never (0) too, reads as 10', () => {
  const settings = fixture('settings');
  const stopS = (value: unknown) =>
    parsed({ ...settings, data: { ...settings.data, rest_alarm_stop_s: value } }, 'settings').restAlarmStopS;
  expect(REST_ALARM_STOPS).toEqual([5, 10, 30]);
  for (const value of REST_ALARM_STOPS) expect(stopS(value)).toBe(value);
  for (const value of [0, 7, -5, 10.5, '10', null, true]) expect(stopS(value)).toBe(10);
  // Next to it, a key the web does not know stays.
  const read = parsed({ ...settings, data: { ...settings.data, rest_alarm_stop_s: 30, later: 'kept' } }, 'settings');
  expect(settingsWrite(read).data).toMatchObject({ rest_alarm_stop_s: 30, later: 'kept' });
});

test("a stop the web does not know (a later board's) is written back as it was, unless another is picked", () => {
  const settings = fixture('settings');
  const read = parsed({ ...settings, data: { ...settings.data, rest_alarm_stop_s: 60 } }, 'settings');
  expect(read.restAlarmStopS).toBe(10);
  // Another field saved: the 60 stays.
  expect(settingsWrite({ ...read, weeklyTarget: 4 }).data).toMatchObject({ rest_alarm_stop_s: 60, weekly_target: 4 });
  // A stop picked: it is written.
  expect(settingsWrite({ ...read, restAlarmStopS: 30 }).data).toMatchObject({ rest_alarm_stop_s: 30 });
  expect(settingsWrite({ ...read, restAlarmStopS: 5 }).data).toMatchObject({ rest_alarm_stop_s: 5 });
  // Not a whole number: written as 10, as the board does.
  for (const junk of ['abc', null, 7.5, 2 ** 40]) {
    const odd = parsed({ ...settings, data: { ...settings.data, rest_alarm_stop_s: junk } }, 'settings');
    expect(settingsWrite(odd).data).toMatchObject({ rest_alarm_stop_s: 10 });
  }
});

test('the other writes give back the fixture data', () => {
  for (const [name, write] of [
    ['rotation', (r: PulledRecord) => rotationWrite(parsed(r, 'rotation'))],
    ['routine', (r: PulledRecord) => routineWrite(parsed(r, 'routine'))],
    ['weight_chip', (r: PulledRecord) => plateWrite(parsed(r, 'weight_chip'))],
    ['handle', (r: PulledRecord) => handleWrite(parsed(r, 'handle'))],
  ] as const) {
    const record = fixture(name);
    expect(write(record)).toEqual({ id: record.id, kind: name, hidden: false, data: record.data, base_change_no: 42 });
  }
  expect(exerciseWrite(parsed(fixture('exercise'), 'exercise')).data).toEqual({
    ...fixture('exercise').data,
    handle_id: null,
  });
  expect(settingsWrite(parsed(fixture('settings'), 'settings')).data).toEqual({
    weekly_target: 2,
    remind_after_days: 3,
    heads_up_days: 1,
    session_gap_min: 120,
    rest_alarm: 'chime',
    rest_alarm_stop_s: 10,
  });
});

test('unknown_keys_round_trip', () => {
  const exercise = fixture('exercise');
  exercise.data.future_field = { x: 1 };
  expect(exerciseWrite(parsed(exercise, 'exercise')).data.future_field).toEqual({ x: 1 });

  const routine = structuredClone(fixture('routine'));
  const data = routine.data as { items: Record<string, unknown>[]; variants: Record<string, unknown>[][] };
  data.items[0]!.cue = 'slow';
  data.items[1]!.cue = 'block';
  data.variants[0]![0]!.cue = 'fast';
  const written = routineWrite(parsed(routine, 'routine')).data as typeof data;
  expect(written.items[0]!.cue).toBe('slow');
  expect(written.items[1]).toEqual({ variant_block: true, cue: 'block' });
  expect(written.variants[0]![0]!.cue).toBe('fast');
});

test('picture_upload round-trips and unknown keys stay', () => {
  const record = fixture('exercise');
  const exercise = parsed({ ...record, data: { ...record.data, picture_upload: 'ab12', future_field: 1 } }, 'exercise');
  expect(exercise.pictureUpload).toBe('ab12');
  expect(exercise.extra).toEqual({ future_field: 1 });
  expect(exerciseWrite(exercise).data).toMatchObject({ picture_upload: 'ab12', future_field: 1 });
  expect(exerciseWrite({ ...exercise, pictureUpload: null }).data).not.toHaveProperty('picture_upload');
  expect(parsed(record, 'exercise').pictureUpload).toBeNull();
});

test('a write carries the base change number', () => {
  const exercise = parsed(fixture('exercise'), 'exercise');
  expect(exerciseWrite(exercise).base_change_no).toBe(42);
  expect(exerciseWrite({ ...exercise, changeNo: 0, raw: {} }).base_change_no).toBe(0);
  expect(exerciseWrite(exercise, true).hidden).toBe(true);
  expect(exerciseWrite({ ...exercise, hidden: true }).hidden).toBe(true);
});

test('hide_keeps_the_stored_data', () => {
  const session = fixture('session');
  session.data = { ...session.data, day: 20261221, future: { x: 1 } };
  const write = hiddenWrite('session', parsed(session, 'session'), true);
  expect(write).toEqual({ id: session.id, kind: 'session', hidden: true, data: session.data, base_change_no: 42 });
});

test('rest and corrects round-trip, unknown keys stay', () => {
  const record = fixture('session-rest');
  record.data = { ...record.data, future: { x: 1 } };
  const session = parsed(record, 'session');
  expect(session.rest).toEqual({ setId: '5e000000000000000000000000000001', endsAtMs: 1797872610000 });
  expect(session.extra).toEqual({ future: { x: 1 } });
  expect(hiddenWrite('session', session, false).data).toEqual(record.data);

  const corrected = fixture('set-corrects');
  corrected.data = { ...corrected.data, future: 2 };
  const set = parsed(corrected, 'set');
  expect(set.corrects).toBe('5e000000000000000000000000000001');
  expect(set.extra).toEqual({ future: 2 });
  expect(hiddenWrite('set', set, false).data).toEqual(corrected.data);

  expect(parsed(fixture('session'), 'session').rest).toBeNull();
  expect(parsed(fixture('set'), 'set').corrects).toBeNull();
  // A rest without both its keys is none, and stays in the data.
  const broken = parsed({ ...record, data: { ...record.data, rest: { set_id: 'a' } } }, 'session');
  expect(broken.rest).toBeNull();
  expect(broken.extra.rest).toEqual({ set_id: 'a' });
});

test('utf8 length counts bytes', () => {
  expect(utf8Length('Bänk')).toBe(5);
});

// The device's limits (security review of the dumbbell sums): a wrong or hostile record never makes them large.
test('a plate weight no plate can be reads as 0, and counts are held to the limits', () => {
  const plate = (data: Record<string, unknown>) =>
    parsed({ ...fixture('weight_chip'), data: { ...fixture('weight_chip').data, ...data } }, 'weight_chip');
  expect(plate({ weight_g: 2_000_000_000 })).toMatchObject({ weightG: 0 });
  expect(plate({ weight_g: -500 })).toMatchObject({ weightG: 0 });
  expect(plate({ weight_g: MAX_PLATE_WEIGHT_G })).toMatchObject({ weightG: MAX_PLATE_WEIGHT_G });
  expect(plate({ count: 2_000_000_000 })).toMatchObject({ count: MAX_PLATE_COUNT });
  expect(plate({ count: -3 })).toMatchObject({ count: 0 });
  // The editor's most (25 kg, 40) stays well inside them.
  expect(plate({ weight_g: 25_000, count: 40 })).toMatchObject({ weightG: 25_000, count: 40 });
});

test('a handle weight no handle can be makes a handle you cannot load with', () => {
  const handle = (data: Record<string, unknown>) =>
    parsed({ ...fixture('handle'), data: { ...fixture('handle').data, ...data } }, 'handle');
  expect(handle({ weight_g: 600_000, count: 2 })).toMatchObject({ weightG: 0, count: 0 });
  expect(handle({ weight_g: -1, count: 2 })).toMatchObject({ weightG: 0, count: 0 });
  // Taken either way: no key is left aside.
  expect(handle({ weight_g: 600_000, count: 2 }).extra).not.toHaveProperty('count');
  expect(handle({ weight_g: 1250, count: 5000 })).toMatchObject({ weightG: 1250, count: MAX_HANDLE_COUNT });
  expect(handle({ weight_g: 10_000, count: 10 })).toMatchObject({ weightG: 10_000, count: 10 });
});

test("an exercise's dumbbells past the limit take the default", () => {
  const dumbbells = (value: unknown) =>
    parsed({ ...fixture('exercise'), data: { ...fixture('exercise').data, dumbbells: value } }, 'exercise').dumbbells;
  expect(dumbbells(MAX_DUMBBELLS)).toBe(MAX_DUMBBELLS);
  expect(dumbbells(MAX_DUMBBELLS + 1)).toBeNull();
  expect(dumbbells(2_000_000_000)).toBeNull();
  expect(dumbbells(0)).toBeNull();
});

test('an exercise and a routine are written with their texts cleaned (pasted tabs, line breaks, invisibles)', () => {
  const exercise = parsed(fixture('exercise'), 'exercise');
  const e = exerciseWrite({
    ...exercise,
    name: 'Shoulder\tpress\u200B',
    short: 'S\tP',
    note: 'seat\t4\r\nback 2',
    how: '1. Up.\r\n2. Down.\u202E',
  }).data;
  expect(e).toMatchObject({ name: 'Shoulder press', short: 'S P', note: 'seat 4\nback 2', how: '1. Up.\n2. Down.' });
  const routine = parsed(fixture('routine'), 'routine');
  const r = routineWrite({ ...routine, name: 'Upper\nday', type: 'full\tbody', note: 'easy\r\nweek\uFEFF' }).data;
  expect(r).toMatchObject({ name: 'Upper day', type: 'full body', note: 'easy\nweek' });
});

test('parseRecord: a rest_change', () => {
  expect(parsed(fixture('rest_change'), 'rest_change')).toMatchObject({
    sessionId: '51000000000000000000000000000001',
    setId: '5e000000000000000000000000000001',
    addMs: 60000,
    changeNo: 42,
  });
  const withoutAdd = { ...fixture('rest_change').data };
  delete withoutAdd.add_ms;
  expect(parseRecord({ ...fixture('rest_change'), data: withoutAdd })).toBeNull();
});
