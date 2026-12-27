/**
 * The rules of the equipment page, as the device's (`equipment_draft.cpp`, ruling W27). A draft holds what is typed;
 * SAVE writes the rows that differ from their records.
 */
import type { WebWrite } from '../../../api/types';
import type { DumbbellPlan } from '../../../model/dumbbell';
import { newId } from '../../../model/ids';
import { formatKg, parseKg } from '../../../model/kg';
import {
  plateWrite,
  handleWrite,
  hiddenWrite,
  utf8Length,
  type Handle,
  type WeightPlate,
} from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';

const words = copy.equipment;

export const STEP_G = 250;
export const PLATE_MAX_G = 25_000;
export const HANDLE_MAX_G = 10_000;
export const PLATE_COUNT = { min: 0, max: 40 };
export const HANDLE_COUNT = { min: 1, max: 10 };
const NAME_BYTES = 30;
/** A new handle's, as the device's and the seed's. */
const NEW_HANDLE = { weightText: '1.25', count: 2 };

export interface PlateRow {
  id: string;
  weightText: string;
  count: number;
  isNew: boolean;
  removed: boolean;
  source: WeightPlate | null;
}

export interface HandleRow {
  id: string;
  name: string;
  weightText: string;
  count: number;
  isDefault: boolean;
  isNew: boolean;
  removed: boolean;
  source: Handle | null;
}

export interface EquipmentDraft {
  plates: PlateRow[];
  handles: HandleRow[];
}

const plateRow = (plate: WeightPlate): PlateRow => ({
  id: plate.id,
  weightText: formatKg(plate.weightG),
  count: plate.count,
  isNew: false,
  removed: false,
  source: plate,
});

const handleRow = (handle: Handle): HandleRow => ({
  id: handle.id,
  name: handle.name,
  weightText: formatKg(handle.weightG),
  count: handle.count,
  isDefault: handle.isDefault,
  isNew: false,
  removed: false,
  source: handle,
});

/** The stored rows in their order (plates heaviest first, handles by name), the new ones after them. */
function inOrder({ plates, handles }: EquipmentDraft): EquipmentDraft {
  const newLast = (a: { isNew: boolean }, b: { isNew: boolean }) => Number(a.isNew) - Number(b.isNew);
  return {
    plates: [...plates].sort(
      (a, b) => newLast(a, b) || (a.isNew ? 0 : (b.source?.weightG ?? 0) - (a.source?.weightG ?? 0)),
    ),
    handles: [...handles].sort(
      (a, b) => newLast(a, b) || (a.isNew ? 0 : (a.source?.name ?? '').localeCompare(b.source?.name ?? '', 'en')),
    ),
  };
}

export function startEquipmentDraft(s: Snapshot): EquipmentDraft {
  return inOrder({
    plates: s.plates.filter((plate) => !plate.hidden).map(plateRow),
    handles: s.handles.filter((handle) => !handle.hidden).map(handleRow),
  });
}

export function addPlate(d: EquipmentDraft): EquipmentDraft {
  const row: PlateRow = { id: newId(), weightText: '', count: 1, isNew: true, removed: false, source: null };
  return { ...d, plates: [...d.plates, row] };
}

export function addHandle(d: EquipmentDraft): EquipmentDraft {
  const isDefault = !d.handles.some((handle) => handle.isDefault && !handle.removed);
  const row: HandleRow = {
    id: newId(),
    name: '',
    ...NEW_HANDLE,
    isDefault,
    isNew: true,
    removed: false,
    source: null,
  };
  return { ...d, handles: [...d.handles, row] };
}

export function updatePlate(d: EquipmentDraft, id: string, change: Partial<PlateRow>): EquipmentDraft {
  return { ...d, plates: d.plates.map((row) => (row.id === id ? { ...row, ...change } : row)) };
}

export function updateHandle(d: EquipmentDraft, id: string, change: Partial<HandleRow>): EquipmentDraft {
  return { ...d, handles: d.handles.map((row) => (row.id === id ? { ...row, ...change } : row)) };
}

export function setDefaultHandle(d: EquipmentDraft, id: string): EquipmentDraft {
  return { ...d, handles: d.handles.map((row) => ({ ...row, isDefault: row.id === id })) };
}

/** A new row goes; a stored one is marked, to be hidden on SAVE. */
function without<Row extends PlateRow | HandleRow>(rows: Row[], id: string): Row[] {
  return rows.flatMap((row) => {
    if (row.id !== id) return [row];
    return row.isNew ? [] : [{ ...row, removed: true }];
  });
}

/** The default goes to the heaviest handle left, a tie to the first (W27). */
function passDefault(d: EquipmentDraft): EquipmentDraft {
  const weight = (row: HandleRow) => parseKg(row.weightText) ?? -1;
  const heir = d.handles
    .filter((row) => !row.removed)
    .reduce<HandleRow | null>((found, row) => (!found || weight(row) > weight(found) ? row : found), null);
  return heir ? setDefaultHandle(d, heir.id) : d;
}

export function removeRow(d: EquipmentDraft, id: string): EquipmentDraft {
  const wasDefault = d.handles.some((row) => row.id === id && row.isDefault);
  const next = { plates: without(d.plates, id), handles: without(d.handles, id) };
  return wasDefault ? passDefault(next) : next;
}

const plateChanged = (row: PlateRow) =>
  row.source === null || row.removed || parseKg(row.weightText) !== row.source.weightG || row.count !== row.source.count;

const handleChanged = (row: HandleRow) =>
  row.source === null ||
  row.removed ||
  row.name !== row.source.name ||
  parseKg(row.weightText) !== row.source.weightG ||
  row.count !== row.source.count ||
  row.isDefault !== row.source.isDefault;

export function isEquipmentDirty(d: EquipmentDraft): boolean {
  return d.plates.some(plateChanged) || d.handles.some(handleChanged);
}

/** Whether a typed weight is one the device's steppers can reach. */
function isWeight(text: string, min: number, max: number): boolean {
  const g = parseKg(text);
  return g !== null && g % STEP_G === 0 && g >= min && g <= max;
}

/** By row id. A stored value nobody changed is not checked: it must not block SAVE. */
export function equipmentErrors(d: EquipmentDraft): Record<string, string> {
  const errors: Record<string, string> = {};
  for (const row of d.plates) {
    if (row.removed || parseKg(row.weightText) === row.source?.weightG) continue;
    if (!isWeight(row.weightText, STEP_G, PLATE_MAX_G)) errors[row.id] = words.weightError;
  }
  for (const row of d.handles) {
    if (row.removed) continue;
    const length = utf8Length(row.name.trim());
    if (row.name !== row.source?.name && (length < 1 || length > NAME_BYTES)) errors[row.id] = words.nameError;
    else if (parseKg(row.weightText) !== row.source?.weightG && !isWeight(row.weightText, 0, HANDLE_MAX_G)) {
      errors[row.id] = words.weightError;
    }
  }
  return errors;
}

const newRecord = (id: string) => ({ id, hidden: false, changeNo: 0, changedAtMs: 0, extra: {}, raw: {} });

interface PlatePlan {
  id: string;
  weightG: number;
  count: number;
  removed: boolean;
  source: WeightPlate | null;
}

/**
 * One plate per weight, as the device's `add_plate`: a new row adds to the row of its weight, else it brings back the
 * removed or hidden plate of that weight.
 */
function platePlan(d: EquipmentDraft, s: Snapshot): PlatePlan[] {
  const plan: PlatePlan[] = [];
  const put = (row: PlateRow, source: WeightPlate | null) =>
    plan.push({
      id: source?.id ?? row.id,
      weightG: parseKg(row.weightText) ?? 0,
      count: row.count,
      removed: row.removed,
      source,
    });
  d.plates.filter((row) => !row.isNew).forEach((row) => put(row, row.source));
  for (const row of d.plates.filter((each) => each.isNew)) {
    const weightG = parseKg(row.weightText) ?? 0;
    const kept = plan.find((plate) => !plate.removed && plate.weightG === weightG);
    const removed = plan.find((plate) => plate.removed && plate.weightG === weightG);
    if (kept) kept.count = Math.min(PLATE_COUNT.max, kept.count + row.count);
    else if (removed) Object.assign(removed, { removed: false, count: row.count });
    else {
      const hidden = s.plates.find((plate) => plate.hidden && plate.weightG === weightG);
      put(row, plan.some((plate) => plate.id === hidden?.id) ? null : (hidden ?? null));
    }
  }
  return plan;
}

export function equipmentWrites(d: EquipmentDraft, s: Snapshot): WebWrite[] {
  const plates = platePlan(d, s).flatMap(({ id, weightG, count, removed, source }): WebWrite[] => {
    if (removed) return source && !source.hidden ? [hiddenWrite('weight_chip', source, true)] : [];
    // As the device's `to_plate_records`: a plate of which none are owned is hidden.
    const hidden = count === 0;
    if (source ? source.hidden === hidden && source.weightG === weightG && source.count === count : hidden) return [];
    return [plateWrite({ ...(source ?? newRecord(id)), weightG, count }, hidden)];
  });
  const handles = d.handles.flatMap((row): WebWrite[] => {
    const { source } = row;
    if (row.removed) return source && !source.hidden ? [hiddenWrite('handle', source, true)] : [];
    if (!handleChanged(row) && !source?.hidden) return [];
    const handle: Handle = {
      ...(source ?? newRecord(row.id)),
      name: row.name.trim(),
      weightG: parseKg(row.weightText) ?? 0,
      count: row.count,
      isDefault: row.isDefault,
    };
    return [handleWrite(handle, false)];
  });
  return [...plates, ...handles];
}

/** A field somebody typed stays; one nobody touched follows the record. */
const merged = <T>(mine: T, base: T, theirs: T, same = Object.is as (a: T, b: T) => boolean): T =>
  same(mine, base) ? theirs : mine;

const sameKg = (a: string, b: string) => parseKg(a) === parseKg(b);

const plateTyped = (row: PlateRow, base: PlateRow) =>
  !sameKg(row.weightText, base.weightText) || row.count !== base.count;

const handleTyped = (row: HandleRow, base: HandleRow) =>
  row.name !== base.name ||
  !sameKg(row.weightText, base.weightText) ||
  row.count !== base.count ||
  row.isDefault !== base.isDefault;

interface Rows<Row, Stored> {
  rows: Row[];
  /** The rows as SAVE sent them, when it worked. */
  sent: Row[] | undefined;
  records: Stored[];
  toRow: (record: Stored) => Row;
  merge: (mine: Row, base: Row, theirs: Row) => Row;
  /** Whether a field of `row` differs from `base`'s. */
  typed: (row: Row, base: Row) => boolean;
}

function rebaseRows<Row extends PlateRow | HandleRow, Stored extends WeightPlate | Handle>(
  a: Rows<Row, Stored>,
): Row[] {
  const kept = a.rows.flatMap((row): Row[] => {
    const record = a.records.find((each) => each.id === row.id);
    const sent = a.sent?.find((each) => each.id === row.id);
    // Not stored yet; or a sent new row that SAVE merged into another one, or left out: it had none and still has.
    if (!record) return sent?.isNew && (sent.count > 0 || !a.typed(row, sent)) ? [] : [row];
    const base = sent ?? (row.source ? a.toRow(row.source as Stored) : null);
    if (!base) return [row];
    const next = { ...a.merge(row, base, a.toRow(record)), removed: row.removed, isNew: false, source: record };
    // Hidden by now (elsewhere, or at none by SAVE): it goes, unless it was changed here since.
    const untouched = row.removed || !a.typed(row, base);
    return record.hidden && untouched ? [] : [next];
  });
  const added = a.records.filter((record) => !record.hidden && !a.rows.some((row) => row.id === record.id));
  return [...kept, ...added.map(a.toRow)];
}

/** The draft on top of what is stored now (W8): the next SAVE replaces it, its unknown keys kept. */
export function rebaseEquipment(d: EquipmentDraft, s: Snapshot, sent?: EquipmentDraft): EquipmentDraft {
  const plates = rebaseRows<PlateRow, WeightPlate>({
    rows: d.plates,
    sent: sent?.plates,
    records: s.plates,
    toRow: plateRow,
    merge: (mine, base, theirs) => ({
      ...mine,
      weightText: merged(mine.weightText, base.weightText, theirs.weightText, sameKg),
      count: merged(mine.count, base.count, theirs.count),
    }),
    typed: plateTyped,
  });
  const handles = rebaseRows<HandleRow, Handle>({
    rows: d.handles,
    sent: sent?.handles,
    records: s.handles,
    toRow: handleRow,
    merge: (mine, base, theirs) => ({
      ...mine,
      name: merged(mine.name, base.name, theirs.name),
      weightText: merged(mine.weightText, base.weightText, theirs.weightText, sameKg),
      count: merged(mine.count, base.count, theirs.count),
      isDefault: merged(mine.isDefault, base.isDefault, theirs.isDefault),
    }),
    typed: handleTyped,
  });
  const next = inOrder({ plates, handles });
  // A default chosen here stays the only one.
  const chose = d.handles.some((row) => {
    const base = sent?.handles.find((each) => each.id === row.id) ?? row.source;
    return !row.removed && row.isDefault !== (base?.isDefault ?? false);
  });
  const chosen = d.handles.find((row) => row.isDefault && !row.removed);
  if (chose && chosen && next.handles.some((row) => row.id === chosen.id)) return setDefaultHandle(next, chosen.id);
  // The default went, elsewhere, to a handle removed here.
  const orphaned =
    next.handles.some((row) => row.removed && row.isDefault) &&
    !next.handles.some((row) => !row.removed && row.isDefault);
  return orphaned ? passDefault(next) : next;
}

/** One side's weight: at least one decimal, two when 0.25 kg plates make quarters. */
const sideText = (g: number) => (g / 1000).toFixed(2).replace(/0$/, '');

export const platesText = (plates: number[]) => plates.map(formatKg).join(' + ');

export interface LoadLine {
  loaded: string;
  next: string | null;
  nextDetail: string | null;
  nextIsLighter: boolean;
  needs: string;
  enough: boolean;
  short: string | null;
}

/** `handles` is how many of the plan's handle are owned: E10 counts them with the plates. */
export function loadLine(plan: DumbbellPlan, dumbbells: number, handles = dumbbells): LoadLine {
  const sideOf = (loadedG: number) => sideText((loadedG - plan.handleG) / 2);
  const { loadedG, sidePlatesG } = plan.ideal;
  const { other } = plan;
  const needed = [...new Set(sidePlatesG)].map((g) =>
    words.plateCount(2 * dumbbells * sidePlatesG.filter((each) => each === g).length, formatKg(g)),
  );
  const missing = [
    ...(handles < dumbbells ? [words.handleCount(dumbbells - handles)] : []),
    ...plan.shortages.map((s) => words.plateCount(s.needed - s.owned, formatKg(s.plateG))),
  ];
  return {
    loaded:
      sidePlatesG.length === 0
        ? words.loadedBare(formatKg(loadedG))
        : words.loaded(formatKg(loadedG), sideOf(loadedG), platesText(sidePlatesG)),
    next: other && words.kgValue(formatKg(other.loadedG)),
    nextDetail:
      other &&
      (other.sidePlatesG.length === 0
        ? words.bare
        : words.eachSide(sideOf(other.loadedG), platesText(other.sidePlatesG))),
    nextIsLighter: plan.isOtherLighter,
    needs: [words.handleCount(dumbbells), ...needed].join(', '),
    enough: missing.length === 0,
    short: missing.length === 0 ? null : words.short(missing.join(', ')),
  };
}
