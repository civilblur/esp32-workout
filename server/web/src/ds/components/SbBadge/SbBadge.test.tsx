import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbBadge } from './SbBadge';

test.each([
  [undefined, 'neutral', 'text-sb-description'],
  ['accent', 'accent', 'text-sb-accent-strong'],
  ['warning', 'warning', 'text-sb-warning'],
] as const)('variant %s', (variant, shown, textClass) => {
  const { container } = render(<SbBadge label="Next" variant={variant} />);
  expect(container.firstElementChild).toHaveAttribute('data-component', 'SbBadge');
  expect(container.firstElementChild).toHaveAttribute('data-variant', shown);
  expect(screen.getByText('Next')).toHaveClass('text-sb-label-xs', textClass);
});

test('className and ref reach the root', () => {
  const ref = createRef<HTMLSpanElement>();
  render(<SbBadge label="Hidden" className="own" ref={ref} />);
  expect(ref.current).toHaveClass('own');
  expect(ref.current).toHaveTextContent('Hidden');
});

test("the neutral border is the disabled grey of the mockup's HIDDEN tag", () => {
  const css = readFileSync(join(import.meta.dirname, 'SbBadge.css'), 'utf8');
  expect(css).toContain('border: 1px solid rgb(var(--sb-color-disabled));');
});
