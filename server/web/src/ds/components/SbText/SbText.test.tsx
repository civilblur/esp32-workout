import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbText } from './SbText';

test('SbText label is upper case by its type class and tone', () => {
  render(
    <SbText variant="label" tone="description">
      x
    </SbText>,
  );
  const text = screen.getByText('x');
  expect(text.tagName).toBe('SPAN');
  expect(text).toHaveAttribute('data-component', 'SbText');
  expect(text).toHaveAttribute('data-variant', 'label');
  expect(text).toHaveAttribute('data-size', 'xs');
  expect(text).toHaveClass('text-sb-label-xs', 'text-sb-description');
});

test('SbText display is tabular', () => {
  render(
    <SbText variant="display" size="2xl">
      42
    </SbText>,
  );
  // `text-sb-display-2xl` carries tabular-nums (theme.css).
  expect(screen.getByText('42')).toHaveClass('text-sb-display-2xl', 'text-sb-on-surface');
});

test.each([
  ['label', 'text-sb-label-xs'],
  ['body', 'text-sb-body-md'],
  ['title', 'text-sb-title-lg'],
  ['headline', 'text-sb-headline-xl'],
] as const)('%s has its own size', (variant, name) => {
  render(<SbText variant={variant}>x</SbText>);
  expect(screen.getByText('x')).toHaveClass(name);
});

test.each([
  ['accent', 'text-sb-accent-strong'],
  ['warning', 'text-sb-warning'],
] as const)('tone %s is a text-safe colour', (tone, name) => {
  render(
    <SbText variant="body" tone={tone}>
      x
    </SbText>,
  );
  expect(screen.getByText('x')).toHaveClass(name);
});

test('tone inherit takes the colour of the control around it', () => {
  render(
    <SbText variant="label" tone="inherit">
      x
    </SbText>,
  );
  expect(screen.getByText('x')).toHaveClass('text-inherit');
});

test('truncate cuts to one line', () => {
  render(
    <SbText variant="body" truncate>
      x
    </SbText>,
  );
  expect(screen.getByText('x')).toHaveClass('block', 'min-w-0', 'truncate');
  expect(screen.getByText('x')).toHaveAttribute('data-truncate');
});

test('SbText takes an element, its attributes, className and ref', () => {
  const ref = createRef<HTMLElement>();
  render(
    <>
      <SbText as="label" variant="label" size="sm" htmlFor="f" ref={ref} className="own">
        name
      </SbText>
      <input id="f" />
      <SbText as="time" variant="body" dateTime="2026-12-25">
        today
      </SbText>
    </>,
  );
  expect(screen.getByRole('textbox', { name: 'name' })).toBeInTheDocument();
  expect(ref.current).toHaveClass('text-sb-label-sm', 'own');
  expect(screen.getByText('today')).toHaveAttribute('datetime', '2026-12-25');
});
