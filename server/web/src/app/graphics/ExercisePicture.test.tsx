import { fireEvent, render, screen } from '@testing-library/react';

import mockup from '../../../../../docs/mockups/project/ExercisePicture.dc.html?raw';
import { seedRecords } from '../../../test/snapshot';
import { ExercisePicture } from './ExercisePicture';
import { evalMockup } from './mockup.test-helper';
import { PICTURE_SLUGS, pictureLayers, type Paint } from './pictures';

const icons = () => document.querySelectorAll('[data-view]');

test('the slugs are the seed’s', () => {
  const seeded = seedRecords.flatMap((r) => (typeof r.data.picture === 'string' ? [r.data.picture] : []));
  expect([...PICTURE_SLUGS].sort()).toEqual([...new Set(seeded)].sort());
  expect(PICTURE_SLUGS).toHaveLength(15);
});

test.each(PICTURE_SLUGS)('%s draws a picture', (slug) => {
  render(<ExercisePicture slug={slug} primary="chest" secondary={[]} size={120} label="The move" />);
  const picture = screen.getByRole('img', { name: 'The move' });
  expect(picture).toHaveAttribute('viewBox', '0 0 120 120');
  expect(picture).toHaveAttribute('width', '120');
  expect(picture.querySelectorAll('path').length).toBeGreaterThan(10);
  expect(icons()).toHaveLength(0);
});

test.each(PICTURE_SLUGS)('%s is the mockup’s drawing', (slug) => {
  const vals = evalMockup(mockup, { exercise: slug, theme: 'dark' }) as {
    c: Record<Paint, string>;
    layers: { d: string; fill: string; stroke: string; w: string; dash: string; cap: string }[];
  };
  const name = (colour: string) => Object.entries(vals.c).find(([, v]) => v === colour)?.[0] ?? colour;
  expect(
    pictureLayers(slug)!.map((l) => [l.d, l.fill, l.stroke, l.w, l.dash, l.cap]),
  ).toEqual(
    vals.layers.map((l) => [l.d, name(l.fill), name(l.stroke), Number(l.w), l.dash, l.cap]),
  );
});

test('the paints are tokens, and nothing moves', () => {
  render(<ExercisePicture slug="deadlifts" primary="back" secondary={[]} size={40} label="x" />);
  const picture = screen.getByRole('img');
  expect(picture).toHaveAttribute('height', '40');
  expect(picture.style.background).toBe('rgb(var(--sb-color-surface))');
  const paths = [...picture.querySelectorAll('path')];
  const styles = paths.map((p) => p.getAttribute('style')).join(' ');
  for (const token of ['color-accent', 'color-on-surface', 'color-outline', 'opacity-picture-grid']) {
    expect(styles).toContain(`var(--sb-${token})`);
  }
  expect(styles).toContain('var(--sb-opacity-picture-ghost)');
  expect(styles).toContain('var(--sb-opacity-picture-fill)');
  expect(picture.querySelector('animate, animateTransform, animateMotion, set')).toBeNull();
  expect(styles).not.toMatch(/animation|transition/);
});

test.each([
  [null, 40, '24'],
  ['my-own', 120, '58'],
] as const)('slug %s shows the muscle icon at %i', (slug, size, height) => {
  render(<ExercisePicture slug={slug} primary="back" secondary={['biceps']} size={size} label="Trains back" />);
  expect(screen.getByRole('img', { name: 'Trains back' })).toBeInTheDocument();
  expect(icons()).toHaveLength(1);
  expect(icons()[0]).toHaveAttribute('data-view', 'back');
  expect(icons()[0]).toHaveAttribute('height', height);
});

test('a name the object has by birth is no picture', () => {
  render(<ExercisePicture slug="toString" primary="back" secondary={[]} size={40} label="x" />);
  expect(icons()).toHaveLength(1);
});

test('an upload shows the img and falls back on an error', () => {
  const picture = (slug: string | null, uploadId: string) => (
    <ExercisePicture slug={slug} uploadId={uploadId} primary="back" secondary={[]} size={120} label="The move" />
  );
  const { rerender } = render(picture('deadlifts', 'aa11'));
  const img = screen.getByRole('img', { name: 'The move' });
  expect(img.tagName).toBe('IMG');
  expect(img).toHaveAttribute('src', '/api/v1/pictures/aa11');
  expect(img).toHaveAttribute('width', '120');

  fireEvent.error(img);
  expect(screen.getByRole('img', { name: 'The move' }).tagName).toBe('svg');

  // Another upload is tried again; without a built-in picture the fallback is the muscle icon.
  rerender(picture(null, 'bb22'));
  fireEvent.error(screen.getByRole('img', { name: 'The move' }));
  expect(icons()).toHaveLength(1);
});
