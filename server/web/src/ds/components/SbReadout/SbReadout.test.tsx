import { render, screen } from '@testing-library/react';
import { SbReadout } from './SbReadout';

test('SbReadout reads label then value then unit', () => {
  const { container } = render(<SbReadout label="THIS WEEK" value="1" unit="/ 2" />);
  expect(container.firstElementChild?.textContent).toBe('THIS WEEK1 / 2');
});

test('size, tone and description', () => {
  const { container, rerender } = render(<SbReadout label="L" value="7" />);
  expect(container.firstElementChild).toHaveAttribute('data-component', 'SbReadout');
  expect(container.firstElementChild).toHaveAttribute('data-size', '2xl');
  expect(screen.getByText('7')).toHaveClass('text-sb-display-2xl', 'text-sb-on-surface');
  rerender(<SbReadout label="L" value="7" size="3xl" tone="accent" description="more by Sunday" className="own" />);
  expect(screen.getByText('7')).toHaveClass('text-sb-display-3xl', 'text-sb-accent-strong');
  expect(screen.getByText('more by Sunday')).toHaveClass('text-sb-description');
  expect(container.firstElementChild).toHaveClass('own');
});

test('the description can be primary text', () => {
  render(<SbReadout label="L" value="1" description="1 more by Sunday" descriptionTone="default" />);
  expect(screen.getByText('1 more by Sunday')).toHaveClass('text-sb-on-surface');
});
