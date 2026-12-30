import { dayNumber, formatDay, groupWeeksByMonth, monthTicks, niceTicks, placeLabels, scaleX, thinTicks, weekTicks } from './layout';

test('days are counted from 1970-01-01', () => {
  expect(dayNumber('1970-01-01')).toBe(0);
  expect(dayNumber('1970-01-02')).toBe(1);
  // across the change to summer time
  expect(dayNumber('2026-03-30') - dayNumber('2026-03-28')).toBe(2);
});

test('x is by date, never evenly spaced', () => {
  expect(scaleX('2026-10-05', '2026-10-05', '2026-10-26', 210)).toBe(0);
  expect(scaleX('2026-10-12', '2026-10-05', '2026-10-26', 210)).toBe(70);
  expect(scaleX('2026-10-26', '2026-10-05', '2026-10-26', 210)).toBe(210);
  expect(scaleX('2026-10-05', '2026-10-05', '2026-10-05', 210)).toBe(105);
});

test('ticks: the smallest nice step that stays within the count', () => {
  expect(niceTicks(52.5, 60, 4)).toEqual([54, 56, 58, 60]);
  expect(niceTicks(0, 7, 4)).toEqual([0, 2, 4, 6]);
  expect(niceTicks(51, 61.5, 4)).toEqual([52.5, 55, 57.5, 60]);
  expect(niceTicks(0.1, 0.4, 4)).toEqual([0.1, 0.2, 0.3, 0.4]);
  expect(niceTicks(5, 5, 4)).toEqual([5]);
});

test('month ticks, and a January across years reads the year (W26)', () => {
  expect(monthTicks('2026-09-28', '2026-12-27').map((t) => t.label)).toEqual(['OCT', 'NOV', 'DEC']);
  expect(monthTicks('2026-09-28', '2026-12-27')[0]!.day).toBe('2026-10-01');
  expect(monthTicks('2025-11-03', '2026-02-22').map((t) => t.label)).toEqual(['DEC', '2026', 'FEB']);
  expect(monthTicks('2026-01-01', '2026-02-22').map((t) => t.label)).toEqual(['JAN', 'FEB']);
});

test('ten years of ticks are thinned to the years that fit', () => {
  const ticks = monthTicks('2016-12-05', '2026-12-27');
  const thinned = thinTicks(ticks, 1000, 48);
  expect(thinned.length).toBeLessThanOrEqual(20);
  expect(thinned.every((t) => /^\d{4}$/.test(t.label))).toBe(true);
  expect(thinTicks(ticks, 200, 48).length).toBeLessThanOrEqual(4);
  expect(thinTicks(monthTicks('2026-09-28', '2026-12-27'), 1000, 48)).toHaveLength(3);
});

test('weeks group by the month of their Monday', () => {
  const groups = groupWeeksByMonth([{ start: '2026-09-28' }, { start: '2026-10-05' }]);
  expect(groups.map((g) => g.label)).toEqual(['SEP', 'OCT']);
  expect(groups.map((g) => g.month)).toEqual([9, 10]);
  expect(groupWeeksByMonth([{ start: '2025-12-29' }, { start: '2026-01-05' }]).map((g) => g.label)).toEqual(['DEC', '2026']);
});

test('a day reads as day, month and year', () => {
  expect(formatDay('2026-11-20')).toBe('20 Nov 2026');
});

test('a range with fewer than two month starts is told by its Mondays: the month with the first and a new one', () => {
  // 4W of 7 to 30 Dec 2026 (walk F12: the axis had no label at all).
  const labels = (first: string, last: string, width = 1000) => weekTicks(first, last, width, 48).map((t) => t.label);
  expect(labels('2026-12-07', '2026-12-30')).toEqual(['7 DEC', '14', '21', '28']);
  // From a Wednesday, over a month start.
  expect(labels('2026-11-25', '2026-12-30')).toEqual(['30 NOV', '7 DEC', '14', '21', '28']);
  expect(labels('2026-12-29', '2026-12-30')).toEqual([]);
  // Thinned to every third on 100 px; the month is named where it changes among those kept.
  expect(labels('2026-11-02', '2026-12-13', 100)).toEqual(['2 NOV', '23']);
  expect(labels('2026-11-16', '2026-12-27', 100)).toEqual(['16 NOV', '7 DEC']);
  // Across New Year the first Monday of the new year says its year, also where thinning skipped 4 Jan.
  expect(labels('2026-12-14', '2027-01-06')).toEqual(['14 DEC', '21', '28', '2027']);
  expect(labels('2026-11-30', '2027-01-17', 150)).toEqual(['30 NOV', '21 DEC', '2027']);
});

test('labels: one that runs past the edge is left out, its line kept; the only year ends at the edge instead', () => {
  const at = (label: string, x: number) => ({ day: label, label, x });
  const placed = placeLabels([at('OCT', 40), at('NOV', 150), at('DEC', 290)], 300, 8, 4);
  expect(placed.map((t) => t.textX)).toEqual([44, 154, null]);
  expect(placed.map((t) => t.x)).toEqual([40, 150, 290]);
  // "2027" (32 px) ends at 300, so starts at 268: DEC from 254 would touch it and is left out instead.
  const year = placeLabels([at('NOV', 150), at('DEC', 250), at('2027', 290)], 300, 8, 4);
  expect(year.map((t) => t.textX)).toEqual([154, null, 268]);
  // A year that fits, or another year shown, changes nothing.
  expect(placeLabels([at('2026', 20), at('2027', 290)], 300, 8, 4).map((t) => t.textX)).toEqual([24, null]);
});
