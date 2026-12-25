import { formatDayMonth, formatDayShort, formatTime } from './dates';

test('formats', () => {
  expect(formatDayShort('2026-11-20')).toBe('FRI 20 NOV');
  expect(formatDayShort('2027-01-03')).toBe('SUN 3 JAN');
  expect(formatDayMonth('2026-11-20')).toBe('20 Nov');
  expect(formatTime(Date.UTC(2026, 11, 25, 6, 5))).toBe('07:05');
});
