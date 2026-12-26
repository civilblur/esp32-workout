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

test('countUp counts a whole number up from 0 once, keeping its text for reading and for its width', () => {
  const { container, rerender } = render(<SbReadout label="THIS WEEK" value="12" unit="/ 2" countUp />);
  const count = container.querySelector<HTMLElement>('[data-part="count"]')!;
  expect(count.style.getPropertyValue('--sb-readout-count-end')).toBe('12');
  expect(count).toHaveTextContent('12');
  expect(container.firstElementChild?.textContent).toBe('THIS WEEK12 / 2');
  // A new value is shown as it is: the count belongs to the first show (CSS plays it once, on mount).
  rerender(<SbReadout label="THIS WEEK" value="13" unit="/ 2" countUp />);
  expect(container.querySelector('[data-part="count"]')).toBe(count);
  expect(count.style.getPropertyValue('--sb-readout-count-end')).toBe('13');
});

test('only a whole number counts, and only with countUp', () => {
  const { container, rerender } = render(<SbReadout label="L" value="12" />);
  expect(container.querySelector('[data-part="count"]')).toBeNull();
  rerender(<SbReadout label="L" value="482 913" countUp />);
  expect(container.querySelector('[data-part="count"]')).toBeNull();
  rerender(<SbReadout label="L" value="TODAY" countUp />);
  expect(container.querySelector('[data-part="count"]')).toBeNull();
});
