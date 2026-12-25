import { formatKg, parseKg } from './kg';

test('formats grams as kg, as the device', () => {
  expect([8000, 8250, 57500, 0, 500, 1005, -1250].map(formatKg)).toEqual([
    '8',
    '8.25',
    '57.5',
    '0',
    '0.5',
    '1.005',
    '-1.25',
  ]);
});

test('parses kg as grams', () => {
  expect(['8', '8.25', '57,5', ' 8 ', '0'].map(parseKg)).toEqual([8000, 8250, 57500, 8000, 0]);
  for (const text of ['', 'abc', '-1', '8.125', '8.', '1e3', '9'.repeat(20)]) expect(parseKg(text)).toBeNull();
});
