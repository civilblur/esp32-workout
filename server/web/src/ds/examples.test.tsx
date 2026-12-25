import { readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render } from '@testing-library/react';
import { SbProvider } from './foundation/SbProvider';
import type { SbExample } from './foundation/types';
import * as barrel from '.';

const modules = import.meta.glob<{ examples: SbExample[]; internal?: boolean; layer: string }>('./components/*/*.examples.tsx', {
  eager: true,
});

const folders = readdirSync(join(import.meta.dirname, 'components'), { withFileTypes: true })
  .filter((entry) => entry.isDirectory())
  .map((entry) => entry.name)
  .sort();

test('every component folder has its examples file', () => {
  expect(folders.length).toBeGreaterThan(0);
  expect(Object.keys(modules).sort()).toEqual(folders.map((name) => `./components/${name}/${name}.examples.tsx`));
});

test('the barrel exports every component that is not internal', () => {
  for (const name of folders) {
    const internal = modules[`./components/${name}/${name}.examples.tsx`]?.internal === true;
    expect(Object.hasOwn(barrel, name), name).toBe(!internal);
  }
});

test('docs/components.md lists every component with its layer', () => {
  const list = readFileSync(join(import.meta.dirname, '../../docs/components.md'), 'utf8');
  for (const name of folders) {
    const layer = modules[`./components/${name}/${name}.examples.tsx`]?.layer;
    expect(list, name).toContain(`| \`${name}\` | ${layer} |`);
  }
});

// The setup fails a test on any console.error, which is where React warns.
test('every example renders in both themes without a React warning', () => {
  for (const [path, { examples }] of Object.entries(modules)) {
    expect(examples.length, path).toBeGreaterThan(0);
    for (const theme of ['dark', 'light'] as const) {
      for (const example of examples) {
        const { unmount } = render(<SbProvider theme={theme}>{example.render()}</SbProvider>);
        unmount();
      }
    }
  }
});
