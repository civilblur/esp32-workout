import { act, render } from '@testing-library/react';
import { vi } from 'vitest';

import { WebDimmer } from './WebDimmer';

const light = vi.hoisted(() => ({ pct: null as number | null, strongestPct: 70 }));
vi.mock('../model/useHaLive', () => ({ useHaLiveLight: () => light }));

const layer = (container: HTMLElement) => container.querySelector<HTMLElement>('[data-part="web-dimmer"]');

afterEach(() => localStorage.clear());

test('no layer while THIS SCREEN is off or the light says nothing', () => {
  light.pct = 35;
  const { container, rerender } = render(<WebDimmer />);
  expect(layer(container)).toBeNull();
  localStorage.setItem('workout.dimWithLight', 'on');
  light.pct = null;
  act(() => window.dispatchEvent(new StorageEvent('storage', { key: 'workout.dimWithLight' })));
  rerender(<WebDimmer />);
  expect(layer(container)).toBeNull();
});

test('the layer dims by the light, lets taps through, hides under more contrast and fades only with motion', () => {
  localStorage.setItem('workout.dimWithLight', 'on');
  light.pct = 35;
  const { container } = render(<WebDimmer />);
  const dim = layer(container)!;
  expect(dim).toHaveAttribute('aria-hidden', 'true');
  expect(Number(dim.style.opacity)).toBeGreaterThan(0.3);
  // Code review 2026-12-30: no layer under prefers-contrast: more, no fade under prefers-reduced-motion.
  expect(dim.className).toContain('pointer-events-none');
  expect(dim.className).toContain('contrast-more:hidden');
  expect(dim.className).toContain('motion-safe:transition-opacity');
  expect(dim.className).not.toMatch(/(^|\s)transition-opacity/);
});
