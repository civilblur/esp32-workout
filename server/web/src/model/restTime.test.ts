import { formatRest, parseRest } from './restTime';

test('a rest is m:ss on screen, and typed as m:ss or plain seconds', () => {
  expect(formatRest(90)).toBe('1:30');
  expect(parseRest('1:30')).toBe(90);
  expect(parseRest(' 2:00 ')).toBe(120);
  expect(parseRest('75')).toBe(75);
  expect(parseRest('1:75')).toBeNull();
  expect(parseRest('1.5')).toBeNull();
  expect(parseRest('')).toBeNull();
});
