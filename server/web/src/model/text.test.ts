import { cleanLine, cleanName, cleanText } from './text';

test('a one-line text: tabs and line breaks are spaces, refused characters go', () => {
  expect(cleanText('Bench\tpress', false)).toBe('Bench press');
  expect(cleanText('Bench\npress\r\nwide\rgrip\u2028x', false)).toBe('Bench press wide grip x');
  expect(cleanText('A\u0000B\u001bC\u007fD\u0085E', false)).toBe('ABCDE');
  expect(cleanText('Rout\u200Bine\u202E A\u2066\u2069\uFEFF\u200E\u200F', false)).toBe('Routine A');
  expect(cleanLine(null)).toBeNull();
  expect(cleanLine('B\t1')).toBe('B 1');
});

test('a multi-line text keeps its line breaks as \\n', () => {
  expect(cleanText('1. Lie down.\r\n2. Press.\r3. Rack.\u20294.', true)).toBe('1. Lie down.\n2. Press.\n3. Rack.\n4.');
  expect(cleanText('seat\t4\nback 2', true)).toBe('seat 4\nback 2');
});

test('the joiners and everything else stay', () => {
  const family = '\u{1F468}\u200D\u{1F467}';
  expect(cleanText(`Arm day ${family} \u200C ÅÄÖ 日本`, false)).toBe(`Arm day ${family} \u200C ÅÄÖ 日本`);
});

test('a name is cleaned, then trimmed', () => {
  expect(cleanName('Bench \u200B')).toBe('Bench');
  expect(cleanName(' \u200B\uFEFF ')).toBe('');
});
