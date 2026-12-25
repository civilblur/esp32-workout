import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbDivider } from './SbDivider';

test('SbDivider is a horizontal separator by default', () => {
  render(<SbDivider />);
  const line = screen.getByRole('separator');
  expect(line).toHaveAttribute('data-component', 'SbDivider');
  expect(line).toHaveAttribute('data-orientation', 'horizontal');
  expect(line).not.toHaveAttribute('aria-orientation');
});

test('vertical says so; className and ref reach the element', () => {
  const ref = createRef<HTMLHRElement>();
  render(<SbDivider orientation="vertical" className="own" ref={ref} />);
  expect(ref.current).toHaveAttribute('aria-orientation', 'vertical');
  expect(ref.current).toHaveAttribute('data-orientation', 'vertical');
  expect(ref.current).toHaveClass('own');
});
