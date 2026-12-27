import { copy } from './copy';

/** Every string of the table, functions called with a sample value. */
function strings(value: unknown, path: string): [string, string][] {
  if (typeof value === 'string') return [[path, value]];
  if (typeof value === 'function') return strings((value as (sample: string) => unknown)('1'), path);
  return Object.entries(value as object).flatMap(([key, part]) => strings(part, `${path}.${key}`));
}

test('copy has no empty strings', () => {
  const all = strings(copy, 'copy');
  expect(all.length).toBeGreaterThan(40);
  expect(all.filter(([, text]) => text.trim() === '')).toEqual([]);
});

test('the pill keeps the dot with the variant', () => {
  expect(copy.pill('Routine B', 'B1')).toBe('Routine B ·\u00a0B1');
  expect(copy.pill('Routine B', '')).toBe('Routine B');
});
