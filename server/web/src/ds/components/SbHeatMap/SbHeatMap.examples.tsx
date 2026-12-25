import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbHeatMap, type SbHeatWeek } from './SbHeatMap';

export const layer: SbComponentLayer = 'composites';

// A year of Mondays up to 21 Dec 2026, this week cut off after Wednesday.
const weeks: SbHeatWeek[] = Array.from({ length: 52 }, (_, i) => {
  const trained = i % 7 === 6 ? [] : i % 2 ? [1, 4] : [0, 3];
  const days = Array.from({ length: 7 }, (_, day) => trained.includes(day));
  const start = new Date(Date.UTC(2026, 11, 21) - (51 - i) * 7 * 864e5).toISOString().slice(0, 10);
  const current = i === 51;
  return { start, days, fulfilled: trained.length >= 2 && !current, current, futureFrom: current ? 3 : 7 };
});

export const examples: SbExample[] = [
  { name: 'a year, as many weeks as fit', render: () => <SbHeatMap label="Training days" weeks={weeks} /> },
  {
    name: 'narrow: fewer weeks, the same squares',
    render: () => (
      <SbBox maxWidth="layer">
        <SbHeatMap label="Training days, narrow" weeks={weeks} />
      </SbBox>
    ),
  },
  { name: 'no data', render: () => <SbHeatMap label="Training days" weeks={[]} /> },
];
