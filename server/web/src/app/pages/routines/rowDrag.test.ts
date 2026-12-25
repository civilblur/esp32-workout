import { clampDrag, dropPosition, edgeScroll, gapShifts, keyPosition, type Slot } from './rowDrag';

/** Four rows of 64 px, one under the other, the list starting at 100. */
const rows: Slot[] = [0, 1, 2, 3].map((i) => ({ top: 100 + i * 64, height: 64 }));

test('a row passes another when its leading edge passes that row’s middle', () => {
  expect(dropPosition(rows, 0, 0)).toBe(0);
  expect(dropPosition(rows, 0, 31)).toBe(0);
  expect(dropPosition(rows, 0, 33)).toBe(1);
  expect(dropPosition(rows, 0, 64 * 3)).toBe(3);
  expect(dropPosition(rows, 3, -33)).toBe(2);
  expect(dropPosition(rows, 3, -64 * 3)).toBe(0);
  expect(dropPosition(rows, 2, -97)).toBe(0);
});

test('a tall row, the variant block, is passed at its middle', () => {
  const mixed: Slot[] = [
    { top: 0, height: 64 },
    { top: 64, height: 300 },
    { top: 364, height: 64 },
  ];
  // The first row's bottom (64) has to pass the block's middle (214).
  expect(dropPosition(mixed, 0, 150)).toBe(0);
  expect(dropPosition(mixed, 0, 151)).toBe(1);
  // The block passes the last row when its bottom (364) passes that row's middle (396).
  expect(dropPosition(mixed, 1, 31)).toBe(1);
  expect(dropPosition(mixed, 1, 33)).toBe(2);
  expect(dropPosition(mixed, 2, -149)).toBe(2);
  expect(dropPosition(mixed, 2, -151)).toBe(1);
});

test('the rows between make room by the dragged row’s height', () => {
  expect(gapShifts(rows, 0, 0)).toEqual([0, 0, 0, 0]);
  expect(gapShifts(rows, 0, 2)).toEqual([0, -64, -64, 0]);
  expect(gapShifts(rows, 3, 1)).toEqual([0, 64, 64, 0]);
  const tall: Slot[] = [
    { top: 0, height: 64 },
    { top: 64, height: 300 },
  ];
  expect(gapShifts(tall, 1, 0)).toEqual([300, 0]);
});

test('the dragged row stays inside its list', () => {
  expect(clampDrag(rows, 1, -500)).toBe(-64);
  expect(clampDrag(rows, 1, 500)).toBe(128);
  expect(clampDrag(rows, 1, 20)).toBe(20);
});

test('near an edge the list scrolls, faster the closer it gets', () => {
  const view = { top: 0, bottom: 800 };
  expect(edgeScroll(400, view)).toBe(0);
  expect(edgeScroll(60, view)).toBe(0);
  expect(edgeScroll(40, view)).toBeLessThan(0);
  expect(edgeScroll(0, view)).toBeLessThan(edgeScroll(40, view));
  expect(edgeScroll(780, view)).toBeGreaterThan(0);
  expect(edgeScroll(900, view)).toBe(edgeScroll(800, view));
});

test('the arrow keys move by one place, and nowhere past an end', () => {
  expect(keyPosition('ArrowDown', 0, 4)).toBe(1);
  expect(keyPosition('ArrowUp', 2, 4)).toBe(1);
  expect(keyPosition('ArrowUp', 0, 4)).toBeNull();
  expect(keyPosition('ArrowDown', 3, 4)).toBeNull();
  expect(keyPosition('Enter', 1, 4)).toBeUndefined();
});
