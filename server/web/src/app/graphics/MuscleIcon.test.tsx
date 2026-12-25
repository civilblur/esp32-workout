import { render, screen } from '@testing-library/react';

import mockup from '../../../../../docs/mockups/project/MuscleIcon.dc.html?raw';
import { figures, FIGURE_UNITS } from './bodyMap';
import { MuscleIcon } from './MuscleIcon';
import { MUSCLE_GROUPS } from '../../model/records';
import { evalMockup } from './mockup.test-helper';

const region = (name: string, view = 'front') =>
  document.querySelector<SVGPathElement>(`[data-view="${view}"] [data-region="${name}"]`)!;
const views = () => [...document.querySelectorAll('[data-view]')].map((el) => el.getAttribute('data-view'));

test('primary solid, secondary half, the rest outlined', () => {
  render(<MuscleIcon primary="chest" secondary={['triceps', 'shoulders']} view="both" label="Trains chest" />);
  expect(screen.getByRole('img', { name: 'Trains chest' })).toBeInTheDocument();
  expect(region('chest').style.fill).toBe('rgb(var(--sb-color-group-chest))');
  expect(region('chest').style.fillOpacity).toBe('');
  const triceps = region('triceps', 'back');
  expect(triceps.style.fill).toBe('rgb(var(--sb-color-group-triceps))');
  expect(triceps.style.fillOpacity).toBe('0.5');
  expect(triceps.style.stroke).toBe('rgb(var(--sb-color-group-triceps))');
  for (const name of ['core', 'head']) {
    expect(region(name).style.fill).toBe('none');
    expect(region(name).style.stroke).toBe('rgb(var(--sb-color-on-surface) / 0.45)');
  }
});

test('a group that is primary and secondary is solid', () => {
  render(<MuscleIcon primary={['chest', 'back']} secondary={['back']} view="both" label="x" />);
  expect(region('back', 'back').style.fillOpacity).toBe('');
});

test.each([
  ['back', 'back'],
  ['traps', 'back'],
  ['triceps', 'back'],
  ['glutes', 'back'],
  ['hamstrings', 'back'],
  ['calves', 'back'],
  ['chest', 'front'],
  ['core', 'front'],
  ['biceps', 'front'],
  ['quads', 'front'],
  ['shoulders', 'front'],
  ['forearms', 'front'],
] as const)('auto view holds the primary group: %s on the %s', (group, view) => {
  render(<MuscleIcon primary={group} secondary={[]} label="x" />);
  expect(views()).toEqual([view]);
  expect(region(group, view).style.fill).toBe(`rgb(var(--sb-color-group-${group}))`);
});

test('no primary group shows the front; both shows front then back', () => {
  const { rerender } = render(<MuscleIcon primary={null} secondary={[]} label="x" />);
  expect(views()).toEqual(['front']);
  rerender(<MuscleIcon primary={null} secondary={[]} view="both" label="x" />);
  expect(views()).toEqual(['front', 'back']);
});

test('size is the figure height in px, 28 by default', () => {
  const { rerender } = render(<MuscleIcon primary="chest" secondary={[]} label="x" />);
  const svg = () => document.querySelector('svg')!;
  expect(svg()).toHaveAttribute('height', '28');
  expect(svg()).toHaveAttribute('width', '28');
  rerender(<MuscleIcon primary="chest" secondary={[]} size={43} label="x" />);
  expect(svg()).toHaveAttribute('height', '43');
});

test('the figures are the mockup’s', () => {
  const vals = evalMockup(mockup, { view: 'both', primary: '', secondary: '' }) as Record<
    'front' | 'back',
    { d: string }[]
  >;
  for (const view of ['front', 'back'] as const) {
    expect(figures[view].map(([, d]) => d)).toEqual(vals[view].map((part) => part.d));
  }
  expect(mockup).toContain(`viewBox="0 0 ${FIGURE_UNITS} ${FIGURE_UNITS}"`);
});

test.each(MUSCLE_GROUPS)('%s colours the parts the mockup colours', (group) => {
  // The mockup calls the core `abs`.
  const vals = evalMockup(mockup, { view: 'both', primary: group === 'core' ? 'abs' : group, secondary: '' }) as Record<
    'front' | 'back',
    { d: string; fill: string }[]
  >;
  render(<MuscleIcon primary={group} secondary={[]} view="both" label="x" />);
  for (const view of ['front', 'back'] as const) {
    const painted = [...document.querySelectorAll<SVGPathElement>(`[data-view="${view}"] path`)];
    expect(painted.map((path) => path.style.fill !== 'none')).toEqual(vals[view].map((part) => part.fill !== 'none'));
  }
});
