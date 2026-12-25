import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, resolve } from 'node:path';
import { compile } from 'tailwindcss';
import { cx } from './cx';
import { resolveDimension, resolveLayout, resolveMargin, resolvePadding } from './props';
import { SB_SPACINGS } from './types';

const PADDING = ['p', 'px', 'py', 'pt', 'pb', 'ps', 'pe'] as const;
const MARGIN = ['m', 'mx', 'my', 'mt', 'mb'] as const;

/** The CSS Tailwind emits for the class names, with the project's theme. */
async function build(classes: string[]): Promise<string> {
  const tailwind = createRequire(resolve('package.json')).resolve('tailwindcss/index.css');
  const themePath = resolve('src/ds/tokens/theme.css');
  const compiler = await compile(readFileSync(themePath, 'utf8'), {
    base: dirname(themePath),
    loadStylesheet: async (id, base) => {
      const path = id === 'tailwindcss' ? tailwind : resolve(base, id);
      return { path, base: dirname(path), content: readFileSync(path, 'utf8') };
    },
  });
  return compiler.build(classes);
}

const selector = (name: string) => `.${name.replace(/[[\]]/g, '\\$&')} {`;

test('padding and margin', () => {
  expect(resolvePadding({ p: 'md' })).toBe('p-sb-md');
  expect(resolvePadding({ px: 'lg', pt: 'xs' })).toBe('px-sb-lg pt-sb-xs');
  expect(resolvePadding({ p: 'none' })).toBe('p-0');
  expect(resolvePadding({})).toBe('');
  expect(resolveMargin({ mx: 'sm', mb: '2xs' })).toBe('mx-sb-sm mb-sb-2xs');
});

test('layout', () => {
  expect(resolveLayout({ direction: 'row', gap: 'sm', align: 'center' })).toBe('flex flex-row gap-sb-sm items-center');
  expect(resolveLayout({ direction: 'column', justify: 'between', wrap: true })).toBe(
    'flex flex-col justify-between flex-wrap',
  );
  expect(resolveLayout({})).toBe('');
  expect(resolveLayout({ wrap: false })).toBe('');
});

test('dimension', () => {
  expect(resolveDimension({ width: 'full', grow: true, maxWidth: 'page' })).toBe('w-full grow max-w-sb-page');
  expect(resolveDimension({ width: 'auto', maxWidth: 'layer' })).toBe('w-auto max-w-sb-layer');
  expect(resolveDimension({ maxWidth: 'none', grow: false })).toBe('max-w-none');
  expect(resolveDimension({})).toBe('');
});

test('cx joins what is set', () => {
  expect(cx('a', false, undefined, null, '', 'b')).toBe('a b');
});

test('every spacing step has a class in every resolver', () => {
  for (const step of SB_SPACINGS) {
    const resolved = [
      ...PADDING.map((prop) => resolvePadding({ [prop]: step })),
      ...MARGIN.map((prop) => resolveMargin({ [prop]: step })),
      resolveLayout({ gap: step }),
    ];
    for (const classes of resolved) {
      expect(classes).not.toBe('');
      expect(classes).not.toContain('undefined');
    }
  }
});

test('every resolved class is a utility that exists', async () => {
  const classes = [
    ...SB_SPACINGS.flatMap((step) => [
      ...PADDING.map((prop) => resolvePadding({ [prop]: step })),
      ...MARGIN.map((prop) => resolveMargin({ [prop]: step })),
      resolveLayout({ gap: step }),
    ]),
    ...(['start', 'center', 'end', 'stretch', 'baseline'] as const).map((align) => resolveLayout({ align })),
    ...(['start', 'center', 'end', 'between'] as const).map((justify) => resolveLayout({ justify })),
    resolveLayout({ direction: 'row', wrap: true }),
    resolveLayout({ direction: 'column' }),
    resolveDimension({ width: 'auto', grow: true, maxWidth: 'none' }),
    resolveDimension({ width: 'full', maxWidth: 'page' }),
    resolveDimension({ maxWidth: 'layer' }),
  ].flatMap((list) => list.split(' '));
  const css = await build(classes);
  for (const name of classes) expect(css, name).toContain(selector(name));
});

test('a side beats an axis, an axis beats all', async () => {
  const css = await build(resolvePadding({ pt: 'xs', py: 'md', p: 'xl' }).split(' '));
  expect(css.indexOf('.p-sb-xl')).toBeLessThan(css.indexOf('.py-sb-md'));
  expect(css.indexOf('.py-sb-md')).toBeLessThan(css.indexOf('.pt-sb-xs'));
});
