/**
 * The Home Assistant choices as the web edits them: the `ha_settings` record (GLOSSARY "Home Assistant settings") and
 * the `trigger` records (GLOSSARY "Trigger record"). An edit is what was changed, laid over what is stored now, so a
 * key nobody touched here follows the record and a key this page doesn't know is written back as it came (W8, W9).
 */
import type { WebWrite } from '../api/types';
import {
  defaultHaSettings,
  haSettingsWrite,
  hiddenWrite,
  SEED_HA_SETTINGS_ID,
  triggerWrite,
  type EntityChoice,
  type HaSettings,
  type TriggerButton,
} from './records';
import type { Snapshot } from './replica';

export const HA_FIELDS = [
  'mediaPlayer',
  'mediaControl',
  'mediaVolume',
  'mediaVolumeLevel',
  'presenceSensor',
  'referenceLight',
  'referenceMaxPct',
  'notifyAction',
  'autoWorkoutMusic',
  'haRestAlarm',
  'restAlarmSpeakers',
] as const;
export type HaField = (typeof HA_FIELDS)[number];
export type HaSettingsChange = Partial<Pick<HaSettings, HaField>>;

/** A trigger button's label: at most 16 characters, counted as characters (GLOSSARY "Trigger record"). */
export const LABEL_MAX = 16;

const newRecord = (id: string) => ({ id, hidden: false, changeNo: 0, changedAtMs: 0, extra: {}, raw: {} });

const sameChoice = (a: EntityChoice | null, b: EntityChoice | null) =>
  a === b || (a !== null && b !== null && a.entityId === b.entityId && a.name === b.name);

function sameValue(a: unknown, b: unknown): boolean {
  if (Array.isArray(a) && Array.isArray(b)) {
    return a.length === b.length && a.every((item, at) => sameChoice(item as EntityChoice, b[at] as EntityChoice));
  }
  if (typeof a === 'object' && typeof b === 'object') return sameChoice(a as EntityChoice, b as EntityChoice);
  return a === b;
}

/** The latest visible record, as the server picks one of a kind there is one of; else the defaults over the seed's. */
export function readHaSettings(s: Snapshot): HaSettings {
  const latest = s.haSettings
    .filter((v) => !v.hidden)
    .sort((a, b) => a.changedAtMs - b.changedAtMs || a.changeNo - b.changeNo)
    .at(-1);
  if (latest) return latest;
  const held = s.haSettings.find((v) => v.id === SEED_HA_SETTINGS_ID);
  return { ...newRecord(SEED_HA_SETTINGS_ID), ...held, ...defaultHaSettings, hidden: false };
}

export const applyHaChange = (settings: HaSettings, change: HaSettingsChange): HaSettings => ({
  ...settings,
  ...change,
});

export function haChanged(settings: HaSettings, change: HaSettingsChange): boolean {
  return HA_FIELDS.some((field) => field in change && !sameValue(change[field], settings[field]));
}

/** The record with the change over what is stored now: one write, every other key kept. */
export function writeHaSettings(s: Snapshot, change: HaSettingsChange): WebWrite {
  return haSettingsWrite(applyHaChange(readHaSettings(s), change), false);
}

/** What is left of a change once the record holds it. */
export function pruneHaChange(settings: HaSettings, change: HaSettingsChange): HaSettingsChange {
  return Object.fromEntries(
    HA_FIELDS.filter((field) => field in change && !sameValue(change[field], settings[field])).map((field) => [
      field,
      change[field],
    ]),
  );
}

/**
 * The media entities in use (GLOSSARY "Media entities"): the playback control and the volume control each default to
 * the media player, the volume level to the volume control; with no media player there are none (no music controls
 * without one).
 */
export interface MediaEntities {
  player: EntityChoice;
  control: EntityChoice;
  /** Where a volume slide goes (GLOSSARY "Volume control"). */
  volume: EntityChoice;
  /** Whose level the volume shows (GLOSSARY "Volume level"; owner 2026-12-30: the level is not set by the slide). */
  level: EntityChoice;
}
/**
 * An entity id a media call may name: `media_player.` and `[a-z0-9_]+`, at most 255 bytes (as the board and the
 * server check it). Checked at use, so the record keeps what it holds: any other id counts as not set.
 */
export const isMediaPlayerId = (id: string) => id.length <= 255 && /^media_player\.[a-z0-9_]+$/.test(id);
const usable = (choice: EntityChoice | null) => (choice !== null && isMediaPlayerId(choice.entityId) ? choice : null);

export function mediaEntities(s: HaSettings): MediaEntities | null {
  const player = usable(s.mediaPlayer);
  if (player === null) return null;
  const volume = usable(s.mediaVolume) ?? player;
  return { player, control: usable(s.mediaControl) ?? player, volume, level: usable(s.mediaVolumeLevel) ?? volume };
}

/**
 * GLOSSARY "Alarm speaker": the ones chosen that are usable, else the media player; none with neither (an unusable id:
 * not set).
 */
export function alarmSpeakers(s: HaSettings): EntityChoice[] {
  const chosen = s.restAlarmSpeakers.filter((speaker) => usable(speaker) !== null);
  if (chosen.length > 0) return chosen;
  const player = usable(s.mediaPlayer);
  return player ? [player] : [];
}

/** GLOSSARY "Notify action": `notify.mobile_app_phone` is Phone, `notify.notify` the default notifier. */
/** `defaultName`: the copy table's word for `notify.notify`. */
export function notifyName(notifyAction: string, defaultName: string): string {
  let service = notifyAction.startsWith('notify.') ? notifyAction.slice('notify.'.length) : notifyAction;
  if (service === 'notify') return defaultName;
  if (service.startsWith('mobile_app_') && service.length > 'mobile_app_'.length) {
    service = service.slice('mobile_app_'.length);
  }
  const name = service.replaceAll('_', ' ');
  return name.charAt(0).toUpperCase() + name.slice(1);
}

const characters = (text: string) => [...text];
const clipLabel = (text: string) => characters(text).slice(0, LABEL_MAX).join('');

/** A label from what the button runs: the name, cut at the last word boundary within 16 characters. */
export function defaultLabel(name: string): string {
  const all = characters(name.trim());
  if (all.length <= LABEL_MAX) return all.join('');
  const cut = all.slice(0, LABEL_MAX).join('');
  // A cut that falls between two words keeps the first one whole.
  if (all[LABEL_MAX] === ' ') return cut.trimEnd();
  const space = cut.lastIndexOf(' ');
  return space > 0 ? cut.slice(0, space).trimEnd() : cut;
}

const byOrder = (a: TriggerButton, b: TriggerButton) => a.order - b.order || a.id.localeCompare(b.id);

/** The visible trigger buttons in their order. */
export function readTriggers(s: Snapshot): TriggerButton[] {
  return s.triggers.filter((t) => !t.hidden).sort(byOrder);
}

export interface TriggerChange {
  label?: string;
  entityId?: string;
  workoutMusic?: boolean;
  hidden?: boolean;
}

/** The trigger buttons as changed here: changes to stored ones by id, and the new ones. */
export interface TriggerEdit {
  changes: Record<string, TriggerChange>;
  added: TriggerButton[];
}

export const emptyTriggerEdit: TriggerEdit = { changes: {}, added: [] };

const isStored = (s: Snapshot, id: string) => s.triggers.some((t) => t.id === id);

/** The rows as they show: the stored ones with their changes, the removed ones gone, then the new ones. */
export function draftTriggers(s: Snapshot, edit: TriggerEdit): TriggerButton[] {
  const stored = readTriggers(s).flatMap((t) => {
    const change = edit.changes[t.id];
    if (change?.hidden) return [];
    return [change ? { ...t, ...change, hidden: false } : t];
  });
  return [...stored, ...edit.added.filter((t) => !isStored(s, t.id))];
}

export function addTrigger(s: Snapshot, edit: TriggerEdit, id: string): TriggerEdit {
  const order = Math.max(-1, ...draftTriggers(s, edit).map((t) => t.order)) + 1;
  const row: TriggerButton = { ...newRecord(id), label: '', entityId: '', order, workoutMusic: false };
  return { ...edit, added: [...edit.added, row] };
}

export interface TriggerUpdate {
  label?: string;
  entityId?: string;
  /** Home Assistant's name of `entityId`: a row with no label, or still the old one's default, takes it cut to fit. */
  name?: string;
  /** The name of what the row ran before: a label that is still its default follows the new one. */
  previousName?: string;
  workoutMusic?: boolean;
}

export function updateTrigger(s: Snapshot, edit: TriggerEdit, id: string, update: TriggerUpdate): TriggerEdit {
  const row = draftTriggers(s, edit).find((t) => t.id === id);
  if (!row) return edit;
  const { name, previousName, ...rest } = update;
  const change: TriggerChange = { ...rest };
  if (change.label !== undefined) change.label = clipLabel(change.label);
  // A label the owner never typed follows RUNS (GLOSSARY "Trigger record", the device's `pick_trigger_entity`).
  const label = change.label ?? row.label;
  const isDefault = label.trim() === '' || (previousName !== undefined && label === defaultLabel(previousName));
  if (change.entityId !== undefined && name !== undefined && isDefault) change.label = defaultLabel(name);
  if (edit.added.some((t) => t.id === id)) {
    return { ...edit, added: edit.added.map((t) => (t.id === id ? { ...t, ...change } : t)) };
  }
  return { ...edit, changes: { ...edit.changes, [id]: { ...edit.changes[id], ...change } } };
}

export function removeTrigger(s: Snapshot, edit: TriggerEdit, id: string): TriggerEdit {
  if (edit.added.some((t) => t.id === id)) return { ...edit, added: edit.added.filter((t) => t.id !== id) };
  return { ...edit, changes: { ...edit.changes, [id]: { ...edit.changes[id], hidden: true } } };
}

/** One workout music at most: marking one clears every other in the same SAVE. */
export function setWorkoutMusic(s: Snapshot, edit: TriggerEdit, id: string): TriggerEdit {
  return draftTriggers(s, edit).reduce(
    (next, t) => (t.workoutMusic === (t.id === id) ? next : updateTrigger(s, next, t.id, { workoutMusic: t.id === id })),
    edit,
  );
}

const TRIGGER_FIELDS = ['label', 'entityId', 'workoutMusic'] as const;

/** New rows that run nothing yet, so SAVE can't write them, with something typed: still unsaved. */
const waiting = (s: Snapshot, edit: TriggerEdit) =>
  edit.added.filter((t) => !isStored(s, t.id) && t.entityId === '');

export function hasWaitingTriggers(s: Snapshot, edit: TriggerEdit): boolean {
  return waiting(s, edit).some((t) => t.label.trim() !== '' || t.workoutMusic);
}

/** The writes of SAVE: a changed stored button, a removed one (hidden, its data untouched), a new one that runs something. */
export function triggerWrites(s: Snapshot, edit: TriggerEdit): WebWrite[] {
  // The workout music marked on a row that can't be written yet: the stored one keeps it until that row can.
  const musicWaits = waiting(s, edit).some((t) => t.workoutMusic);
  const stored = readTriggers(s).flatMap((t): WebWrite[] => {
    const change = edit.changes[t.id];
    if (!change) return [];
    if (change.hidden) return [hiddenWrite('trigger', t, true)];
    const next = { ...t, ...change };
    if (musicWaits && change.workoutMusic === false) next.workoutMusic = t.workoutMusic;
    // Never an empty label (the device refuses one): the stored one, else the entity's id cut to fit.
    if (next.label.trim() === '') next.label = t.label.trim() !== '' ? t.label : defaultLabel(next.entityId);
    return TRIGGER_FIELDS.some((field) => next[field] !== t[field]) ? [triggerWrite(next, false)] : [];
  });
  // A new row that runs nothing yet is not a button: it stays here until it does.
  const added = edit.added
    .filter((t) => !isStored(s, t.id) && t.entityId !== '')
    .map((t) => triggerWrite(t.label.trim() === '' ? { ...t, label: defaultLabel(t.entityId) } : t, false));
  return [...stored, ...added];
}

/** What is left of an edit once the records hold it. */
export function pruneTriggerEdit(s: Snapshot, edit: TriggerEdit): TriggerEdit {
  const visible = readTriggers(s);
  const changes = Object.fromEntries(
    Object.entries(edit.changes).flatMap(([id, change]) => {
      const t = visible.find((each) => each.id === id);
      if (!t) return [];
      const left: TriggerChange = {};
      for (const field of TRIGGER_FIELDS) {
        if (change[field] !== undefined && change[field] !== t[field]) Object.assign(left, { [field]: change[field] });
      }
      if (change.hidden) left.hidden = true;
      return Object.keys(left).length > 0 ? [[id, left]] : [];
    }),
  );
  return { changes, added: edit.added.filter((t) => !isStored(s, t.id)) };
}
