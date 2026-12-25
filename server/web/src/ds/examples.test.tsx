import { render } from '@testing-library/react';
import { SbProvider } from './foundation/SbProvider';
import type { SbExample } from './foundation/types';

const modules = import.meta.glob<{ examples: SbExample[] }>('./components/*/*.examples.tsx', { eager: true });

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
