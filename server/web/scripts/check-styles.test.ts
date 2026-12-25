import { readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { findStyleViolations } from './check-styles';

test('raw colours and stray overflow are flagged', () => {
  expect(findStyleViolations('src/app/pages/X.tsx', 'color: #5FD4E6')).toEqual(['src/app/pages/X.tsx: raw colour #5FD4E6']);
  expect(findStyleViolations('src/ds/tokens/source.ts', "'#5FD4E6'")).toEqual([]);
  expect(findStyleViolations('src/ds/components/SbCard/SbCard.css', 'overflow: auto')).toHaveLength(1);
  expect(findStyleViolations('src/ds/components/SbScroll/SbScroll.css', 'overflow-y: auto')).toEqual([]);
});

test('overflow is flagged as a class, a style object and a shorthand', () => {
  for (const text of ['className="overflow-y-auto"', 'overflow-scroll', "{ overflowX: 'scroll' }", 'overflow: hidden auto;']) {
    expect(findStyleViolations('src/app/X.tsx', text)).toHaveLength(1);
  }
  for (const text of ['overflow: hidden;', 'className="overflow-hidden"', 'text-overflow: ellipsis;', 'overflow-wrap: anywhere;']) {
    expect(findStyleViolations('src/app/X.tsx', text)).toEqual([]);
  }
});

test('the real source has no style violations', () => {
  const files = readdirSync('src', { recursive: true, withFileTypes: true })
    .filter((entry) => entry.isFile() && /\.(tsx?|css)$/.test(entry.name))
    .map((entry) => join(entry.parentPath, entry.name));
  expect(files.length).toBeGreaterThan(0);
  expect(files.flatMap((file) => findStyleViolations(file, readFileSync(file, 'utf8')))).toEqual([]);
});
