import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbHeading } from './SbHeading';

test('SbHeading renders h2', () => {
  render(<SbHeading level={2}>x</SbHeading>);
  expect(screen.getByRole('heading', { level: 2 })).toHaveAttribute('data-component', 'SbHeading');
});

// The mockups' look: a page title, then dim uppercase section labels.
test.each([
  [1, 'text-sb-headline-xl', 'text-sb-on-surface'],
  [2, 'text-sb-label-xs', 'text-sb-description'],
  [3, 'text-sb-label-xs', 'text-sb-description'],
] as const)('level %i has its default look', (level, type, colour) => {
  render(<SbHeading level={level}>x</SbHeading>);
  expect(screen.getByRole('heading', { level })).toHaveClass(type, colour);
});

test('variant and tone override; id, className and ref reach the element', () => {
  const ref = createRef<HTMLHeadingElement>();
  render(
    <SbHeading level={2} variant="title" tone="warning" id="h" className="own" ref={ref}>
      x
    </SbHeading>,
  );
  expect(ref.current).toHaveClass('text-sb-title-lg', 'text-sb-warning', 'own');
  expect(ref.current).toHaveAttribute('id', 'h');
  expect(ref.current).toHaveAttribute('data-variant', 'title');
});
