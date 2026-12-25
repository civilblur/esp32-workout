import { findDistProblems } from './check-dist';

const clean = {
  'index.html': '<div id="root"></div>',
  'sw.js': 'importScripts();self.addEventListener("fetch",()=>{const important=1});',
  'assets/main-a1.js': 'import"./b.js";export{a}',
};

test('a clean dist passes', () => expect(findDistProblems(clean)).toEqual([]));

test.each([
  'import"./a.js"',
  'import{a as b}from"./a.js";',
  'const x=1;import a from"./a.js";',
  'import * as a from "./a.js"',
  'var a=1;export{a};',
  'export default 1;',
  'addEventListener("install",()=>import("./a.js"))',
])('a worker holding %s is refused', (worker) => {
  const problems = findDistProblems({ ...clean, 'sw.js': worker });
  expect(problems).toHaveLength(1);
  expect(problems[0]).toContain('sw.js');
});

test('a worker with the build hash not filled in is refused (W18)', () => {
  const problems = findDistProblems({ ...clean, 'sw.js': 'const c=`sibyl-__BUILD_HASH__`;' });
  expect(problems).toEqual(['sw.js: holds __BUILD_HASH__; the build did not fill it in']);
});

test.each(['test-setup-token-0001', 'secret1', 'secret2', 'sibyl_session=abc'])(
  'the test secret %s in the bundle is refused',
  (secret) => {
    const problems = findDistProblems({ ...clean, 'assets/a.js': `const t="${secret}"` });
    expect(problems).toHaveLength(1);
    expect(problems[0]).toContain('assets/a.js');
  },
);

test.each([
  ['assets/Showcase-a1.js', 'x'],
  ['assets/a.js', 'location.pathname===`/__showcase`'],
  ['assets/a.js', '{"../components/SbButton/SbButton.examples.tsx":a}'],
])('the showcase (%s: %s) is refused', (path, text) => {
  const problems = findDistProblems({ ...clean, [path]: text });
  expect(problems).toHaveLength(1);
  expect(problems[0]).toContain('showcase');
});

test.each(['index.html', 'sw.js'] as const)('a dist without %s is refused', (missing) => {
  const files: Record<string, string> = { ...clean };
  delete files[missing];
  expect(findDistProblems(files)).toEqual([`${missing}: missing`]);
});
