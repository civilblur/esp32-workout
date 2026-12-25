import { render } from '@testing-library/react';
import { createRef } from 'react';
import { SbScroll } from './SbScroll';

test('SbScroll is a scroll region', () => {
  const { container } = render(<SbScroll>x</SbScroll>);
  expect(container.firstElementChild).toHaveAttribute('data-component', 'SbScroll');
  expect(container.firstElementChild).toHaveAttribute('data-axis', 'y');
  expect(container.firstElementChild).toHaveClass('overflow-y-auto', 'min-h-0');
});

test.each([
  ['x', 'overflow-x-auto'],
  ['both', 'overflow-auto'],
] as const)('axis %s scrolls that way', (axis, name) => {
  const { container } = render(<SbScroll axis={axis}>x</SbScroll>);
  expect(container.firstElementChild).toHaveClass(name);
  expect(container.firstElementChild).not.toHaveClass('overflow-y-auto');
});

test('viewportRef is the element that scrolls; className comes last', () => {
  const ref = createRef<HTMLDivElement>();
  const { container } = render(
    <SbScroll viewportRef={ref} className="own">
      x
    </SbScroll>,
  );
  expect(ref.current).toBe(container.firstElementChild);
  expect(ref.current?.className.endsWith(' own')).toBe(true);
});
