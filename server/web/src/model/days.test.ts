import {
  addDays,
  daysBetween,
  formatDayMonth,
  formatDayShort,
  formatTime,
  isDay,
  isoWeek,
  localDay,
  weekday,
  weekStart,
} from './days';

test('local_day_near_midnight', () => {
  expect(localDay(Date.UTC(2026, 11, 27, 23, 30))).toBe('2026-12-28'); // Monday 00:30 in Stockholm
  expect(weekStart('2026-12-28')).toBe('2026-12-28');
});

test('adds and counts whole days across months, years and the clock change', () => {
  expect(addDays('2026-12-31', 1)).toBe('2027-01-01');
  expect(addDays('2026-03-01', -1)).toBe('2026-02-28');
  expect(addDays('2026-03-28', 2)).toBe('2026-03-30');
  expect(daysBetween('2026-10-24', '2026-10-26')).toBe(2);
  expect(daysBetween('2026-11-20', '2026-11-19')).toBe(-1);
});

test('weeks start on Monday', () => {
  expect(weekday('2026-12-21')).toBe(0);
  expect(weekday('2026-12-27')).toBe(6);
  expect(weekStart('2026-12-27')).toBe('2026-12-21');
  expect(weekStart('1969-12-31')).toBe('1969-12-29');
});

test('iso weeks', () => {
  expect(isoWeek('2025-12-29')).toBe(1);
  expect(isoWeek('2026-12-21')).toBe(52);
  expect(isoWeek('2027-01-03')).toBe(53);
  expect(isoWeek('2027-01-04')).toBe(1);
});

test('a day is a date that exists', () => {
  expect(isDay('2028-02-29')).toBe(true);
  for (const text of ['2026-02-29', '2026-13-01', '2026-1-01', '2026-01-01T00', '']) expect(isDay(text)).toBe(false);
});

test('formats', () => {
  expect(formatDayShort('2026-11-20')).toBe('FRI 20 NOV');
  expect(formatDayShort('2027-01-03')).toBe('SUN 3 JAN');
  expect(formatDayMonth('2026-11-20')).toBe('20 Nov');
  expect(formatTime(Date.UTC(2026, 11, 25, 6, 5))).toBe('07:05');
});
