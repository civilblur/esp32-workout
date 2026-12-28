import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { iconPaths } from './paths';
import { SbIcon, type SbIconName } from './SbIcon';

const NAMES: SbIconName[] = [
  'dashboard', 'stats', 'routines', 'exercises', 'equipment', 'settings', 'more', 'plus', 'close', 'back',
  'forward', 'up', 'down', 'search', 'play', 'check', 'warning', 'remove', 'reorder', 'drag', 'branch', 'logout', 'menu',
  'chevronUp', 'chevronDown', 'undo', 'note', 'dumbbell', 'upload', 'barbell', 'bodyweight', 'machine', 'previous',
  'next', 'pause', 'music', 'bolt', 'volume',
];

test('SbIcon is hidden without a label and an image with one', () => {
  const { container, rerender } = render(<SbIcon name="search" />);
  expect(container.firstElementChild).toHaveAttribute('aria-hidden', 'true');
  expect(screen.queryByRole('img')).toBeNull();
  rerender(<SbIcon name="search" label="Search" />);
  const image = screen.getByRole('img', { name: 'Search' });
  expect(image).toHaveAttribute('data-component', 'SbIcon');
  expect(image).not.toHaveAttribute('aria-hidden');
});

test('every name has a path, drawn as a stroke in the current colour', () => {
  expect(Object.keys(iconPaths).sort()).toEqual([...NAMES].sort());
  for (const name of NAMES) {
    const { container, unmount } = render(<SbIcon name={name} />);
    const svg = container.firstElementChild;
    expect(svg).toHaveAttribute('stroke', 'currentColor');
    expect(svg).toHaveAttribute('stroke-width', '1.5');
    expect(svg?.querySelector('path')?.getAttribute('d')).toMatch(/^M/);
    unmount();
  }
});

test.each([
  ['sm', '16'],
  ['md', '20'],
  ['lg', '24'],
] as const)('size %s is %s px', (size, px) => {
  const { container } = render(<SbIcon name="plus" size={size} />);
  expect(container.firstElementChild).toHaveAttribute('width', px);
  expect(container.firstElementChild).toHaveAttribute('height', px);
  expect(container.firstElementChild).toHaveAttribute('data-size', size);
});

test('md by default; className and ref reach the svg', () => {
  const ref = createRef<SVGSVGElement>();
  render(<SbIcon name="plus" className="own" ref={ref} />);
  expect(ref.current).toHaveAttribute('width', '20');
  expect(ref.current).toHaveClass('shrink-0', 'own');
});
