import { seedRecords, snapshotOf } from '../../test/snapshot';
import type { PulledRecord } from '../api/types';
import {
  addTrigger,
  alarmSpeakers,
  isMediaPlayerId,
  mediaEntities,
  defaultLabel,
  draftTriggers,
  emptyTriggerEdit,
  hasWaitingTriggers,
  haChanged,
  notifyName,
  pruneTriggerEdit,
  readHaSettings,
  readTriggers,
  removeTrigger,
  setWorkoutMusic,
  triggerWrites,
  updateTrigger,
  writeHaSettings,
} from './haSettings';
import { SEED_HA_SETTINGS_ID } from './records';
import { buildSnapshot } from './replica';

const haRecord = (data: Record<string, unknown>, over: Partial<PulledRecord> = {}): PulledRecord => ({
  id: SEED_HA_SETTINGS_ID,
  kind: 'ha_settings',
  changed_at_ms: 10,
  approx: false,
  writer: 'w',
  hidden: false,
  data,
  change_no: 40,
  ...over,
});

const trigger = (id: string, data: Record<string, unknown>, over: Partial<PulledRecord> = {}): PulledRecord => ({
  id: id.repeat(32).slice(0, 32),
  kind: 'trigger',
  changed_at_ms: 10,
  approx: false,
  writer: 'w',
  hidden: false,
  data,
  change_no: 50,
  ...over,
});

const withRecords = (...records: PulledRecord[]) => {
  const held = new Map(seedRecords.map((r) => [r.id, r]));
  for (const r of records) held.set(r.id, r);
  return buildSnapshot(held.values());
};

test('the seed id is SHA-256 of sibyl-seed/ha_settings/main', async () => {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode('sibyl-seed/ha_settings/main'));
  const hex = Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, '0')).join('');
  expect(SEED_HA_SETTINGS_ID).toBe(hex.slice(0, 32));
});

test('the seed reads as nothing chosen', () => {
  expect(readHaSettings(snapshotOf())).toMatchObject({
    id: SEED_HA_SETTINGS_ID,
    mediaPlayer: null,
    presenceSensor: null,
    referenceLight: null,
    referenceMaxPct: 70,
    notifyAction: null,
    autoWorkoutMusic: false,
    haRestAlarm: 'off',
  });
});

test('a record reads leniently: wrong values take the defaults', () => {
  const s = withRecords(
    haRecord({
      media_player: { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
      presence_sensor: { entity_id: 'binary_sensor.gym' },
      reference_light: 'light.x',
      reference_max_pct: 140,
      notify_action: 'script.x',
      ha_rest_alarm: 'siren',
      ha_rest_alarm_voice: { entity_id: 'tts.piper', name: 'Piper' },
    }),
  );
  expect(readHaSettings(s)).toMatchObject({
    mediaPlayer: { entityId: 'media_player.kitchen', name: 'Kitchen speaker' },
    presenceSensor: { entityId: 'binary_sensor.gym', name: 'binary_sensor.gym' },
    referenceLight: null,
    referenceMaxPct: 70,
    notifyAction: null,
    haRestAlarm: 'off',
    // The voice the Speaker spoke with until 2026-12-28: not read, kept as it was.
    extra: { ha_rest_alarm_voice: { entity_id: 'tts.piper', name: 'Piper' } },
  });
});

test('a write changes only what was changed and keeps the keys this page does not know', () => {
  const s = withRecords(
    haRecord({
      media_player: null,
      notify_action: 'notify.mobile_app_phone',
      reference_max_pct: 60,
      board_only: { x: 1 },
    }),
  );
  const write = writeHaSettings(s, { mediaPlayer: { entityId: 'media_player.kitchen', name: 'Kitchen speaker' } });
  expect(write).toEqual({
    id: SEED_HA_SETTINGS_ID,
    kind: 'ha_settings',
    hidden: false,
    base_change_no: 40,
    data: {
      board_only: { x: 1 },
      media_player: { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
      presence_sensor: null,
      reference_light: null,
      reference_max_pct: 60,
      notify_action: 'notify.mobile_app_phone',
      auto_workout_music: false,
      ha_rest_alarm: 'off',
      media_control: null,
      media_volume: null,
      media_volume_level: null,
      rest_alarm_speaker: null,
      rest_alarm_speakers: [],
    },
  });
});

test('the media entities and the Alarm speaker default to the media player; with none, there are none', () => {
  const player = { entity_id: 'media_player.lr', name: 'Living room' };
  // An older record: none of the new keys.
  let settings = readHaSettings(withRecords(haRecord({ media_player: player })));
  expect(settings).toMatchObject({ mediaControl: null, mediaVolume: null, mediaVolumeLevel: null, restAlarmSpeakers: [] });
  const lr = { entityId: 'media_player.lr', name: 'Living room' };
  expect(mediaEntities(settings)).toEqual({ player: lr, control: lr, volume: lr, level: lr });
  expect(alarmSpeakers(settings)).toEqual([lr]);
  settings = readHaSettings(
    withRecords(
      haRecord({
        media_player: player,
        media_control: { entity_id: 'media_player.group', name: 'Group' },
        media_volume: { entity_id: 'media_player.amp', name: 'Amp' },
        rest_alarm_speaker: { entity_id: 'media_player.kitchen', name: 'Kitchen' },
      }),
    ),
  );
  expect(mediaEntities(settings)).toEqual({
    player: lr,
    control: { entityId: 'media_player.group', name: 'Group' },
    volume: { entityId: 'media_player.amp', name: 'Amp' },
    // No Volume level: the volume control's (GLOSSARY "Same as volume control").
    level: { entityId: 'media_player.amp', name: 'Amp' },
  });
  // A Volume level of its own: shown from it, the slide still to the volume control (owner 2026-12-30).
  expect(
    mediaEntities({ ...settings, mediaVolumeLevel: { entityId: 'media_player.receiver', name: 'Receiver' } })?.level,
  ).toEqual({ entityId: 'media_player.receiver', name: 'Receiver' });
  // An older record's single speaker: a list of one.
  expect(alarmSpeakers(settings)).toEqual([{ entityId: 'media_player.kitchen', name: 'Kitchen' }]);
  // No media player: no music controls, the Alarm speaker still its own.
  expect(mediaEntities({ ...settings, mediaPlayer: null })).toBeNull();
  expect(alarmSpeakers({ ...settings, mediaPlayer: null })).toEqual([{ entityId: 'media_player.kitchen', name: 'Kitchen' }]);
  expect(alarmSpeakers({ ...settings, mediaPlayer: null, restAlarmSpeakers: [] })).toEqual([]);
});

test('an id that is not a media player\'s counts as not set ("all" would be every player)', () => {
  const settings = readHaSettings(
    withRecords(
      haRecord({
        media_player: { entity_id: 'media_player.lr', name: 'Living room' },
        media_control: { entity_id: 'all', name: 'All' },
        media_volume: { entity_id: 'media_player.a,media_player.b', name: 'Both' },
        rest_alarm_speaker: { entity_id: 'light.desk', name: 'Desk' },
      }),
    ),
  );
  const lr = { entityId: 'media_player.lr', name: 'Living room' };
  expect(mediaEntities(settings)).toEqual({ player: lr, control: lr, volume: lr, level: lr });
  expect(alarmSpeakers(settings)).toEqual([lr]);
  expect(mediaEntities({ ...settings, mediaPlayer: { entityId: 'all', name: 'All' } })).toBeNull();
  expect(alarmSpeakers({ ...settings, mediaPlayer: { entityId: 'all', name: 'All' } })).toEqual([]);
  expect(isMediaPlayerId(`media_player.${'a'.repeat(242)}`)).toBe(true);
  expect(isMediaPlayerId(`media_player.${'a'.repeat(243)}`)).toBe(false);
  expect(isMediaPlayerId('media_player.Kitchen')).toBe(false);
});

test('a change back to what is stored is no change', () => {
  const s = withRecords(haRecord({ media_player: { entity_id: 'media_player.a', name: 'A' } }));
  const settings = readHaSettings(s);
  expect(haChanged(settings, { mediaPlayer: { entityId: 'media_player.a', name: 'A' } })).toBe(false);
  expect(haChanged(settings, { mediaPlayer: null })).toBe(true);
  expect(haChanged(settings, {})).toBe(false);
});

test("a notify action's name comes from its id", () => {
  expect(notifyName('notify.mobile_app_phone', 'Default notifier')).toBe('Phone');
  expect(notifyName('notify.mobile_app_kitchen_tablet', 'Default notifier')).toBe('Kitchen tablet');
  expect(notifyName('notify.persistent_notification', 'Default notifier')).toBe('Persistent notification');
  expect(notifyName('notify.notify', 'Default notifier')).toBe('Default notifier');
  expect(notifyName('notify.mobile_app_', 'Default notifier')).toBe('Mobile app ');
});

test('a default label is the name cut at the last word within 16 characters', () => {
  expect(defaultLabel('Shuffle playlist')).toBe('Shuffle playlist');
  expect(defaultLabel('Workout playlist on the speaker')).toBe('Workout playlist');
  expect(defaultLabel('Supercalifragilisticexpialidocious')).toBe('Supercalifragili');
  expect(defaultLabel('Löparspår i skogen')).toBe('Löparspår i');
});

const two = () =>
  withRecords(
    trigger('b', { label: 'Workout music', entity_id: 'script.workout', order: 1, workout_music: true }),
    trigger('a', { label: 'Shuffle', entity_id: 'script.shuffle', order: 0, workout_music: false, board: 1 }),
    trigger('c', { label: 'Gone', entity_id: 'scene.x', order: 2 }, { hidden: true }),
  );

test('the visible triggers in their order', () => {
  expect(readTriggers(two()).map((t) => t.label)).toEqual(['Shuffle', 'Workout music']);
});

test('adding a trigger writes a new trigger record after the others', () => {
  const s = two();
  let edit = addTrigger(s, emptyTriggerEdit, 'n'.repeat(32));
  expect(triggerWrites(s, edit)).toEqual([]);
  edit = updateTrigger(s, edit, 'n'.repeat(32), { entityId: 'scene.lights_down', name: 'Lights down' });
  expect(draftTriggers(s, edit).at(-1)).toMatchObject({ label: 'Lights down', entityId: 'scene.lights_down' });
  expect(triggerWrites(s, edit)).toEqual([
    {
      id: 'n'.repeat(32),
      kind: 'trigger',
      hidden: false,
      base_change_no: 0,
      data: { label: 'Lights down', entity_id: 'scene.lights_down', order: 2, workout_music: false },
    },
  ]);
});

test('WORKOUT MUSIC on one clears it on the other in the same batch', () => {
  const s = two();
  const edit = setWorkoutMusic(s, emptyTriggerEdit, 'a'.repeat(32));
  const writes = triggerWrites(s, edit);
  expect(writes.map((w) => [w.id[0], w.data.workout_music, w.data.board])).toEqual([
    ['a', true, 1],
    ['b', false, undefined],
  ]);
});

test('removing a stored trigger hides it with its data untouched; a new one just goes', () => {
  const s = two();
  let edit = updateTrigger(s, emptyTriggerEdit, 'a'.repeat(32), { label: 'Changed' });
  edit = removeTrigger(s, edit, 'a'.repeat(32));
  edit = addTrigger(s, edit, 'n'.repeat(32));
  edit = removeTrigger(s, edit, 'n'.repeat(32));
  expect(draftTriggers(s, edit).map((t) => t.label)).toEqual(['Workout music']);
  expect(triggerWrites(s, edit)).toEqual([
    {
      id: 'a'.repeat(32),
      kind: 'trigger',
      hidden: true,
      base_change_no: 50,
      data: { label: 'Shuffle', entity_id: 'script.shuffle', order: 0, workout_music: false, board: 1 },
    },
  ]);
});

test('a label holds 16 characters, counted as characters', () => {
  const s = two();
  const edit = updateTrigger(s, emptyTriggerEdit, 'a'.repeat(32), { label: '跑'.repeat(20) });
  expect(draftTriggers(s, edit)[0]!.label).toBe('跑'.repeat(16));
});

test('RUNS on a row with no label names it', () => {
  const s = two();
  let edit = updateTrigger(s, emptyTriggerEdit, 'a'.repeat(32), { label: '' });
  edit = updateTrigger(s, edit, 'a'.repeat(32), { entityId: 'script.long', name: 'Workout playlist on the speaker' });
  expect(draftTriggers(s, edit)[0]).toMatchObject({ label: 'Workout playlist', entityId: 'script.long' });
});

test('once saved, an edit keeps only what was not written', () => {
  const s = two();
  let edit = updateTrigger(s, emptyTriggerEdit, 'a'.repeat(32), { label: 'X' });
  edit = addTrigger(s, edit, 'n'.repeat(32));
  edit = updateTrigger(s, edit, 'n'.repeat(32), { entityId: 'scene.x', name: 'X' });
  edit = addTrigger(s, edit, 'm'.repeat(32));
  const saved = withRecords(
    trigger('b', { label: 'Workout music', entity_id: 'script.workout', order: 1, workout_music: true }),
    trigger('a', { label: 'X', entity_id: 'script.shuffle', order: 0, workout_music: false }, { change_no: 60 }),
    trigger('n', { label: 'X', entity_id: 'scene.x', order: 2, workout_music: false }, { change_no: 61 }),
  );
  const left = pruneTriggerEdit(saved, edit);
  expect(left.changes).toEqual({});
  expect(left.added.map((t) => t.id)).toEqual(['m'.repeat(32)]);
  expect(triggerWrites(saved, left)).toEqual([]);
});

test('a default label follows RUNS until the owner types one', () => {
  const s = two();
  const id = 'n'.repeat(32);
  let edit = addTrigger(s, emptyTriggerEdit, id);
  edit = updateTrigger(s, edit, id, { entityId: 'script.shuffle', name: 'Shuffle playlist' });
  edit = updateTrigger(s, edit, id, { entityId: 'scene.x', name: 'Lights down', previousName: 'Shuffle playlist' });
  expect(draftTriggers(s, edit).at(-1)!.label).toBe('Lights down');
  edit = updateTrigger(s, edit, id, { label: 'Mine' });
  edit = updateTrigger(s, edit, id, { entityId: 'script.shuffle', name: 'Shuffle playlist', previousName: 'Lights down' });
  expect(draftTriggers(s, edit).at(-1)!.label).toBe('Mine');
});

test('a new row that runs nothing is unsaved once something is typed, and keeps the stored workout music', () => {
  const s = two();
  const id = 'n'.repeat(32);
  let edit = addTrigger(s, emptyTriggerEdit, id);
  expect(hasWaitingTriggers(s, edit)).toBe(false);
  edit = updateTrigger(s, edit, id, { label: 'Typed' });
  expect(hasWaitingTriggers(s, edit)).toBe(true);
  edit = setWorkoutMusic(s, edit, id);
  // Nothing to write: the stored workout music stays until the new row runs something.
  expect(triggerWrites(s, edit)).toEqual([]);
  edit = updateTrigger(s, edit, id, { entityId: 'scene.x', name: 'X' });
  expect(triggerWrites(s, edit).map((w) => [w.data.label, w.data.workout_music])).toEqual([
    ['Workout music', false],
    ['Typed', true],
  ]);
});

test('an empty label is never written: the stored one, or the entity id cut to fit', () => {
  const s = two();
  let edit = updateTrigger(s, emptyTriggerEdit, 'a'.repeat(32), { label: ' ', workoutMusic: true });
  edit = addTrigger(s, edit, 'n'.repeat(32));
  edit = updateTrigger(s, edit, 'n'.repeat(32), { entityId: 'script.a_very_long_entity_id' });
  edit = updateTrigger(s, edit, 'n'.repeat(32), { label: '' });
  const labels = triggerWrites(s, edit).map((w) => w.data.label);
  expect(labels).toEqual(['Shuffle', 'script.a_very_lo']);
});

// Several Alarm speakers (owner 2026-12-29): the list wins over the single key; what can't be one, an id again and
// those past the most are left out; written as the list and its first as the single, for a board from before.
test('several Alarm speakers: read, cleaned and written with the single key', () => {
  const many = Array.from({ length: 10 }, (_, n) => ({ entity_id: `media_player.s${n}`, name: `S${n}` }));
  let settings = readHaSettings(
    withRecords(
      haRecord({
        rest_alarm_speaker: { entity_id: 'media_player.old', name: 'Old' },
        rest_alarm_speakers: [{ entity_id: 'media_player.a', name: 'A' }, { name: 'No id' }, 7, { entity_id: 'media_player.a', name: 'Again' }],
      }),
    ),
  );
  expect(settings.restAlarmSpeakers).toEqual([{ entityId: 'media_player.a', name: 'A' }]);
  expect(settings.extra).not.toHaveProperty('rest_alarm_speaker');
  settings = readHaSettings(withRecords(haRecord({ rest_alarm_speakers: many })));
  expect(settings.restAlarmSpeakers).toHaveLength(8);
  settings = readHaSettings(withRecords(haRecord({ rest_alarm_speaker: { entity_id: 'media_player.old', name: 'Old' }, rest_alarm_speakers: [] })));
  expect(settings.restAlarmSpeakers).toEqual([]);
  const two = [
    { entityId: 'media_player.k', name: 'K' },
    { entityId: 'media_player.b', name: 'B' },
  ];
  const write = writeHaSettings(withRecords(haRecord({})), { restAlarmSpeakers: two });
  expect(write.data).toMatchObject({
    rest_alarm_speaker: { entity_id: 'media_player.k', name: 'K' },
    rest_alarm_speakers: [
      { entity_id: 'media_player.k', name: 'K' },
      { entity_id: 'media_player.b', name: 'B' },
    ],
  });
  expect(haChanged(settings, { restAlarmSpeakers: [] })).toBe(false);
  expect(haChanged(settings, { restAlarmSpeakers: two })).toBe(true);
});
