import { render } from '@testing-library/react';
import { createRef } from 'react';
import { SbActionGroup } from './SbActionGroup';

test('a row that wraps, gap sm', () => {
  const ref = createRef<HTMLDivElement>();
  const { container } = render(
    <SbActionGroup ref={ref} className="own">
      x
    </SbActionGroup>,
  );
  const root = container.firstElementChild;
  expect(root).toHaveAttribute('data-component', 'SbActionGroup');
  expect(root).toHaveClass('flex', 'flex-row', 'flex-wrap', 'items-center', 'gap-sb-sm', 'justify-start', 'own');
  expect(ref.current).toBe(root);
});

test.each(['start', 'end', 'between'] as const)('align %s', (align) => {
  const { container } = render(<SbActionGroup align={align}>x</SbActionGroup>);
  expect(container.firstElementChild).toHaveClass(`justify-${align}`);
});
