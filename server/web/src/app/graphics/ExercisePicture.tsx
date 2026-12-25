/** An exercise's picture; without one, its muscle icon (E16). */
import type { CSSProperties } from 'react';

import type { MuscleGroup } from '../../model/records';
import { MuscleIcon } from './MuscleIcon';
import { PICTURE_UNITS, pictureLayers, type Layer, type Paint } from './pictures';

const color = (role: string) => `rgb(var(--sb-color-${role}))`;

const paints: Record<Paint, { colour: string; opacity?: string }> = {
  none: { colour: 'none' },
  bg: { colour: color('surface') },
  fg: { colour: color('on-surface') },
  // The mockup's accent line at 30 % (dark) and 50 % (light) of the surface is the outline colour.
  line: { colour: color('outline') },
  accent: { colour: color('accent') },
  accentFill: { colour: color('accent'), opacity: 'var(--sb-opacity-picture-fill)' },
  grid: { colour: color('accent'), opacity: 'var(--sb-opacity-picture-grid)' },
  ghost: { colour: color('on-surface'), opacity: 'var(--sb-opacity-picture-ghost)' },
};

const paint = ({ fill, stroke }: Layer): CSSProperties => ({
  fill: paints[fill].colour,
  fillOpacity: paints[fill].opacity,
  stroke: paints[stroke].colour,
  strokeOpacity: paints[stroke].opacity,
});

/** The muscle icon's height in each box, as WebExercises draws it (its sizes 40 and 96, figures 0.6 of those). */
const iconSizes = { 40: 24, 46: 24, 120: 58 } as const;

export function ExercisePicture({
  slug,
  primary,
  secondary,
  size,
  label,
}: {
  slug: string | null;
  primary: MuscleGroup | null;
  secondary: readonly MuscleGroup[];
  /** 46 fills the exercise list's 48 px box. */
  size: 120 | 46 | 40;
  label: string;
}) {
  const layers = slug === null ? null : pictureLayers(slug);
  if (layers === null) {
    return (
      <span className="inline-flex shrink-0 items-center justify-center" style={{ width: size, height: size }}>
        <MuscleIcon primary={primary} secondary={secondary} size={iconSizes[size]} label={label} />
      </span>
    );
  }
  return (
    <svg
      role="img"
      aria-label={label}
      width={size}
      height={size}
      viewBox={`0 0 ${PICTURE_UNITS} ${PICTURE_UNITS}`}
      className="block shrink-0"
      style={{ background: color('surface') }}
    >
      {layers.map((layer, i) => (
        <path
          key={i}
          d={layer.d}
          strokeWidth={layer.w}
          strokeDasharray={layer.dash}
          strokeLinecap={layer.cap}
          style={paint(layer)}
        />
      ))}
    </svg>
  );
}
