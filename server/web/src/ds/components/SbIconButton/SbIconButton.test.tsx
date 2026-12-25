import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { SbIconButton } from './SbIconButton';

test('SbIconButton has its label as name', async () => {
  const onClick = vi.fn();
  render(<SbIconButton icon="close" label="Remove" onClick={onClick} />);
  const button = screen.getByRole('button', { name: 'Remove' });
  expect(button).toHaveAttribute('type', 'button');
  expect(button).toHaveAttribute('data-component', 'SbIconButton');
  expect(button).toHaveAttribute('data-variant', 'ghost');
  expect(button).toHaveClass('sb-state-layer');
  expect(button.querySelector('svg')).toHaveAttribute('aria-hidden', 'true');
  await userEvent.click(button);
  await userEvent.keyboard('{Enter}');
  expect(onClick).toHaveBeenCalledTimes(2);
});

test('a disabled one does not; variant, className and ref reach the button', async () => {
  const onClick = vi.fn();
  const ref = createRef<HTMLButtonElement>();
  render(<SbIconButton icon="up" label="Up" variant="secondary" disabled onClick={onClick} className="own" ref={ref} />);
  expect(ref.current).toBeDisabled();
  expect(ref.current).toHaveAttribute('data-disabled', 'true');
  expect(ref.current).toHaveClass('own');
  expect(ref.current).toHaveAttribute('data-variant', 'secondary');
  await userEvent.click(screen.getByRole('button'));
  expect(onClick).not.toHaveBeenCalled();
});

const css = () => readFileSync(join(import.meta.dirname, 'SbIconButton.css'), 'utf8');

test('a 16 px icon in on-surface by default, as the mockups draw − / + and ×', () => {
  render(<SbIconButton icon="plus" label="One more" />);
  const button = screen.getByRole('button');
  expect(button).toHaveAttribute('data-tone', 'default');
  expect(button.querySelector('svg')).toHaveAttribute('width', '16');
  expect(css()).toMatch(/\[data-tone="default"\] \{\s*color: rgb\(var\(--sb-color-on-surface\)\);/);
});

test('the description tone is the dim one (remove, drag)', () => {
  render(<SbIconButton icon="close" label="Remove" tone="description" />);
  expect(screen.getByRole('button')).toHaveAttribute('data-tone', 'description');
  expect(css()).toMatch(/\[data-tone="description"\] \{\s*color: rgb\(var\(--sb-color-description\)\);/);
});

test.each([
  ['md', '20'],
  ['lg', '24'],
] as const)('iconSize %s is %s px', (iconSize, px) => {
  render(<SbIconButton icon="close" label="Close" iconSize={iconSize} />);
  expect(screen.getByRole('button').querySelector('svg')).toHaveAttribute('width', px);
});

test('aria-disabled ignores clicks, keeps the focus and looks disabled', async () => {
  const onClick = vi.fn();
  render(<SbIconButton icon="up" label="Up" aria-disabled onClick={onClick} />);
  const button = screen.getByRole('button');
  expect(button).toBeEnabled();
  expect(button).toHaveAttribute('data-disabled', 'true');
  await userEvent.click(button);
  await userEvent.keyboard('{Enter}');
  expect(button).toHaveFocus();
  expect(onClick).not.toHaveBeenCalled();
  expect(css()).toMatch(/\[data-disabled\] \{\s*color: rgb\(var\(--sb-color-disabled\)\);/);
});
