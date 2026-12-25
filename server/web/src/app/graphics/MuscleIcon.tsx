/** The muscle groups on a body map (DESIGN-LANGUAGE "Muscle group icons"); the label names them. */
import type { CSSProperties } from 'react';

import type { MuscleGroup } from '../../model/records';
import { BACK_GROUPS, FIGURE_UNITS, figures, type BodyRegion, type BodyView } from './bodyMap';

const outline = 'rgb(var(--sb-color-on-surface) / 0.45)';

export function MuscleIcon({
  primary,
  secondary,
  view = 'auto',
  size = 28,
  label,
}: {
  /** A routine has more than one. */
  primary: MuscleGroup | readonly MuscleGroup[] | null;
  secondary: readonly MuscleGroup[];
  /** `auto`: the view that holds the first primary group; `both`: front and back side by side. */
  view?: 'auto' | 'both';
  /** A figure's height in px. */
  size?: number;
  label: string;
}) {
  const solid: readonly MuscleGroup[] = primary === null ? [] : typeof primary === 'string' ? [primary] : primary;
  const views: BodyView[] =
    view === 'both' ? ['front', 'back'] : [solid[0] && BACK_GROUPS.includes(solid[0]) ? 'back' : 'front'];

  const paint = (region: BodyRegion): CSSProperties => {
    const group = region === 'head' || region === 'hips' ? null : region;
    if (group === null || !(solid.includes(group) || secondary.includes(group))) {
      return { fill: 'none', stroke: outline };
    }
    const colour = `rgb(var(--sb-color-group-${group}))`;
    return { fill: colour, stroke: colour, fillOpacity: solid.includes(group) ? undefined : 0.5 };
  };

  return (
    // The mockup's gap: a twelfth of its size, the figure being 0.6 of that.
    <span role="img" aria-label={label} className="inline-flex shrink-0" style={{ gap: Math.round(size / 7.2) }}>
      {views.map((each) => (
        <svg
          key={each}
          data-view={each}
          width={size}
          height={size}
          viewBox={`0 0 ${FIGURE_UNITS} ${FIGURE_UNITS}`}
          aria-hidden="true"
        >
          {figures[each].map(([region, d]) => (
            <path key={region} data-region={region} d={d} strokeWidth={1} strokeLinejoin="round" style={paint(region)} />
          ))}
        </svg>
      ))}
    </span>
  );
}
