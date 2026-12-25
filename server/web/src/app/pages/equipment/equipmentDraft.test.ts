import { snapshotOf } from '../../../../test/snapshot';
import { formatKg } from '../../../model/kg';
import { planDumbbell } from '../../../model/dumbbell';
import type { Handle, WeightPlate } from '../../../model/records';
import {
  addPlate,
  addHandle,
  equipmentErrors,
  equipmentWrites,
  isEquipmentDirty,
  loadLine,
  rebaseEquipment,
  removeRow,
  setDefaultHandle,
  startEquipmentDraft,
  updatePlate,
  updateHandle,
  type EquipmentDraft,
} from './equipmentDraft';

const seed = snapshotOf();

const base = { hidden: false, changeNo: 1, changedAtMs: 0, extra: {}, raw: {} };
const handle = (id: string, grams: number, more: Partial<Handle> = {}): Handle => ({
  ...base,
  id,
  name: id,
  weightG: grams,
  count: 2,
  isDefault: false,
  ...more,
});
const plate = (id: string, grams: number, count = 4, more: Partial<WeightPlate> = {}): WeightPlate => ({
  ...base,
  id,
  weightG: grams,
  count,
  ...more,
});

const defaults = (d: EquipmentDraft) => d.handles.filter((h) => h.isDefault && !h.removed).map((h) => h.name);
const plateId = (d: EquipmentDraft, text: string) => d.plates.find((c) => c.weightText === text)!.id;
const lastPlate = (d: EquipmentDraft) => d.plates.at(-1)!;

test('starts with the visible plates heaviest first and the visible handles by name', () => {
  const snapshot = snapshotOf({
    plates: [plate('a', 500), plate('b', 2500), plate('c', 1000, 2, { hidden: true })],
    handles: [handle('EZ bar', 4500), handle('Dumbbell handle', 1250), handle('Old', 1000, { hidden: true })],
  });
  const draft = startEquipmentDraft(snapshot);
  expect(draft.plates.map((c) => c.weightText)).toEqual(['2.5', '0.5']);
  expect(draft.handles.map((h) => h.name)).toEqual(['Dumbbell handle', 'EZ bar']);
  expect(isEquipmentDirty(draft)).toBe(false);
  expect(equipmentWrites(draft, snapshot)).toEqual([]);
});

test('load line matches the mockup', () => {
  const byDefault = seed.handles.find((h) => h.isDefault)!;
  expect(loadLine(planDumbbell(8000, byDefault, seed.plates, 2)!, 2)).toEqual({
    loaded: '8.25 KG LOADED · 3.5 EACH SIDE: 2.5 + 0.5 + 0.5',
    next: '7.25 kg',
    nextDetail: '(3.0 each side: 2.5 + 0.5)',
    nextIsLighter: true,
    needs: '2 handles, 4 × 2.5 kg, 8 × 0.5 kg',
    enough: true,
    short: null,
  });
});

test('the load line says what is short, quarter sides and a bare handle', () => {
  const bare = loadLine(planDumbbell(1250, { weightG: 1250, count: 2 }, [], 2)!, 2);
  expect(bare.loaded).toBe('1.25 KG LOADED · HANDLE ONLY');
  expect(bare.needs).toBe('2 handles');

  const line = loadLine(planDumbbell(1500, { weightG: 1000, count: 2 }, [{ weightG: 250, count: 2 }], 2)!, 2);
  expect(line.loaded).toBe('1.5 KG LOADED · 0.25 EACH SIDE: 0.25');
  expect(line.enough).toBe(false);
  expect(line.short).toBe('Short: 2 × 0.25 kg');
});

test('only one default handle', () => {
  let draft = startEquipmentDraft(snapshotOf({ handles: [handle('a', 1250, { isDefault: true }), handle('b', 2000)] }));
  draft = setDefaultHandle(draft, 'b');
  expect(defaults(draft)).toEqual(['b']);
  draft = addHandle(draft);
  expect(defaults(draft)).toEqual(['b']);
});

test('a new handle is the default when none is', () => {
  const draft = addHandle(startEquipmentDraft(snapshotOf({ handles: [] })));
  expect(draft.handles).toMatchObject([{ name: '', weightText: '1.25', count: 2, isDefault: true, isNew: true }]);
});

test('removing the default hands it to the heaviest other', () => {
  const snapshot = snapshotOf({
    handles: [handle('a', 1250, { isDefault: true }), handle('b', 2000), handle('c', 500)],
  });
  const draft = removeRow(startEquipmentDraft(snapshot), 'a');
  expect(defaults(draft)).toEqual(['b']);
  expect(equipmentWrites(draft, snapshot)).toMatchObject([
    { id: 'a', hidden: true },
    { id: 'b', hidden: false, data: { is_default: true } },
  ]);
});

test('a removed plate is hidden on save; a removed new one is dropped', () => {
  const stored = plate('a', 2500, 4, { raw: { weight_g: 2500, count: 4, colour: 'red' } });
  const snapshot = snapshotOf({ plates: [stored], handles: [] });
  let draft = addPlate(startEquipmentDraft(snapshot));
  draft = updatePlate(draft, lastPlate(draft).id, { weightText: '1' });
  draft = removeRow(draft, lastPlate(draft).id);
  draft = removeRow(draft, 'a');
  expect(equipmentWrites(draft, snapshot)).toEqual([
    { id: 'a', kind: 'weight_chip', hidden: true, data: stored.raw, base_change_no: 1 },
  ]);
});

test('plate weight must be a quarter kg', () => {
  const start = addPlate(startEquipmentDraft(seed));
  const { id } = lastPlate(start);
  const error = (weightText: string) => equipmentErrors(updatePlate(start, id, { weightText }))[id];
  for (const bad of ['', '0', '0.3', '25.25', 'x']) expect(error(bad)).toBe('Use steps of 0.25 kg');
  for (const good of ['0.25', '2,5', '25']) expect(error(good)).toBeUndefined();
});

test('a handle needs a name of 1 to 30 bytes and a weight up to 10 kg', () => {
  const start = addHandle(startEquipmentDraft(seed));
  const { id } = start.handles.at(-1)!;
  const error = (change: object) => equipmentErrors(updateHandle(start, id, { name: 'Bar', ...change }))[id];
  const nameError = 'Name the handle: 1 to 30 characters';
  expect(error({ name: '  ' })).toBe(nameError);
  expect(error({ name: 'å'.repeat(16) })).toBe(nameError);
  expect(error({ name: 'å'.repeat(15) })).toBeUndefined();
  expect(error({ weightText: '10.25' })).toBe('Use steps of 0.25 kg');
  expect(error({ weightText: '0' })).toBeUndefined();
});

test('a stored value nobody touched does not block SAVE', () => {
  const snapshot = snapshotOf({ plates: [plate('a', 30_000)], handles: [] });
  expect(equipmentErrors(startEquipmentDraft(snapshot))).toEqual({});
});

test('SAVE writes the changed rows', () => {
  const snapshot = snapshotOf({
    plates: [plate('a', 2500, 4, { extra: { colour: 'red' } }), plate('b', 500, 8)],
    handles: [handle('h', 1250, { isDefault: true })],
  });
  let draft = updatePlate(startEquipmentDraft(snapshot), 'a', { count: 6 });
  draft = updateHandle(draft, 'h', { name: ' Bar ', weightText: '1,5' });
  draft = addPlate(draft);
  draft = updatePlate(draft, lastPlate(draft).id, { weightText: '1.25', count: 2 });
  expect(isEquipmentDirty(draft)).toBe(true);
  const writes = equipmentWrites(draft, snapshot);
  expect(writes).toEqual([
    {
      id: 'a',
      kind: 'weight_chip',
      hidden: false,
      data: { colour: 'red', weight_g: 2500, count: 6 },
      base_change_no: 1,
    },
    {
      id: lastPlate(draft).id,
      kind: 'weight_chip',
      hidden: false,
      data: { weight_g: 1250, count: 2 },
      base_change_no: 0,
    },
    {
      id: 'h',
      kind: 'handle',
      hidden: false,
      data: { name: 'Bar', weight_g: 1500, count: 2, is_default: true },
      base_change_no: 1,
    },
  ]);
  expect(lastPlate(draft).id).toMatch(/^[0-9a-f]{32}$/);
});

test('a new plate of a weight already there adds to it, as on the device', () => {
  const snapshot = snapshotOf({ plates: [plate('a', 2500, 39), plate('z', 1000, 3, { hidden: true })], handles: [] });
  const add = (d: EquipmentDraft, weightText: string, count: number) => {
    const next = addPlate(d);
    return updatePlate(next, lastPlate(next).id, { weightText, count });
  };
  const draft = add(add(startEquipmentDraft(snapshot), '2.5', 4), '1', 2);
  expect(equipmentWrites(draft, snapshot)).toMatchObject([
    { id: 'a', data: { count: 40 }, base_change_no: 1 },
    { id: 'z', hidden: false, data: { weight_g: 1000, count: 2 }, base_change_no: 1 },
  ]);
  const again = add(removeRow(startEquipmentDraft(snapshot), plateId(startEquipmentDraft(snapshot), '2.5')), '2.5', 2);
  expect(equipmentWrites(again, snapshot)).toMatchObject([{ id: 'a', hidden: false, data: { count: 2 } }]);
});

test('a stale draft keeps what was typed and takes what was not', () => {
  const before = snapshotOf({
    plates: [plate('a', 2500), plate('b', 500, 8)],
    handles: [handle('h', 1250, { isDefault: true }), handle('i', 2000)],
  });
  let draft = updatePlate(startEquipmentDraft(before), 'a', { count: 6 });
  draft = setDefaultHandle(draft, 'i');
  const after = snapshotOf({
    plates: [
      plate('a', 2500, 2, { changeNo: 7, extra: { colour: 'red' } }),
      plate('b', 500, 10, { changeNo: 8 }),
      plate('c', 1000, 2, { changeNo: 9 }),
    ],
    handles: [handle('h', 1500, { isDefault: true, changeNo: 10 }), handle('i', 2000)],
  });
  const merged = rebaseEquipment(draft, after);
  expect(merged.plates.map((c) => [formatKg(c.source!.weightG), c.count])).toEqual([
    ['2.5', 6],
    ['1', 2],
    ['0.5', 10],
  ]);
  expect(defaults(merged)).toEqual(['i']);
  expect(equipmentWrites(merged, after)).toMatchObject([
    { id: 'a', data: { count: 6, colour: 'red' }, base_change_no: 7 },
    { id: 'h', data: { weight_g: 1500, is_default: false }, base_change_no: 10 },
    { id: 'i', data: { is_default: true }, base_change_no: 1 },
  ]);
});

test('too few handles are short too', () => {
  const line = loadLine(planDumbbell(8000, { weightG: 1250, count: 2 }, seed.plates, 2)!, 2, 1);
  expect(line.enough).toBe(false);
  expect(line.short).toBe('Short: 1 handle');
});

test('a plate at none is hidden, as the device writes it; a new one at none is not written', () => {
  const snapshot = snapshotOf({ plates: [plate('a', 2500), plate('z', 1000, 0, { hidden: true })], handles: [] });
  let draft = updatePlate(startEquipmentDraft(snapshot), 'a', { count: 0 });
  draft = addPlate(draft);
  draft = updatePlate(draft, lastPlate(draft).id, { weightText: '0.5', count: 0 });
  draft = addPlate(draft);
  draft = updatePlate(draft, lastPlate(draft).id, { weightText: '1', count: 0 });
  expect(equipmentWrites(draft, snapshot)).toEqual([
    { id: 'a', kind: 'weight_chip', hidden: true, data: { weight_g: 2500, count: 0 }, base_change_no: 1 },
  ]);
});

test('after SAVE a row hidden at none goes, though something else was typed meanwhile', () => {
  const before = snapshotOf({ plates: [plate('a', 2500), plate('b', 500, 8)], handles: [] });
  const sent = updatePlate(startEquipmentDraft(before), 'a', { count: 0 });
  const after = snapshotOf({
    plates: [plate('a', 2500, 0, { hidden: true, changeNo: 2 }), plate('b', 500, 8)],
    handles: [],
  });
  const newer = rebaseEquipment(updatePlate(sent, 'b', { count: 9 }), after, sent);
  expect(newer.plates.map((c) => c.id)).toEqual(['b']);
  // Stepped up again meanwhile: it stays, and the next SAVE shows it again.
  const again = rebaseEquipment(updatePlate(sent, 'a', { count: 2 }), after, sent);
  expect(equipmentWrites(again, after)).toMatchObject([{ id: 'a', hidden: false, data: { count: 2 } }]);
});

test('a new row at none that was not stored stays once it is stepped up', () => {
  const snapshot = snapshotOf({ plates: [], handles: [] });
  let sent = addPlate(startEquipmentDraft(snapshot));
  const { id } = lastPlate(sent);
  sent = updatePlate(sent, id, { weightText: '1', count: 0 });
  expect(rebaseEquipment(sent, snapshot, sent).plates).toEqual([]);
  expect(rebaseEquipment(updatePlate(sent, id, { count: 2 }), snapshot, sent).plates).toMatchObject([{ id, count: 2 }]);
});

test('a handle removed here that became the default elsewhere hands it on', () => {
  const before = snapshotOf({
    plates: [],
    handles: [handle('a', 1250, { isDefault: true }), handle('b', 2000), handle('c', 500)],
  });
  const draft = removeRow(startEquipmentDraft(before), 'c');
  const after = snapshotOf({
    plates: [],
    handles: [handle('a', 1250), handle('b', 2000), handle('c', 500, { isDefault: true, changeNo: 5 })],
  });
  expect(defaults(rebaseEquipment(draft, after))).toEqual(['b']);
});
