import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbPointChart, type SbChartPoint } from './SbPointChart';

export const layer: SbComponentLayer = 'composites';

const points: SbChartPoint[] = [
  { key: '1', day: '2026-09-28', value: 52.5, valueLabel: '×8' },
  { key: '2', day: '2026-10-12', value: 55, valueLabel: '×6', marked: true },
  { key: '3', day: '2026-10-22', value: 55, valueLabel: '×7' },
  { key: '4', day: '2026-11-05', value: 57.5, valueLabel: '×6', marked: true },
  { key: '5', day: '2026-11-20', value: 57.5, valueLabel: '×7' },
  { key: '6', day: '2026-12-02', value: 60, valueLabel: '×6', marked: true },
  { key: '7', day: '2026-12-23', value: 60, valueLabel: '×8', current: true },
];

const range = { points, first: '2026-09-28', last: '2026-12-27', unit: 'KG' };

export const examples: SbExample[] = [
  { name: 'large', render: () => <SbPointChart {...range} size="lg" label="Deadlifts, top set per session" /> },
  { name: 'small', render: () => <SbPointChart {...range} size="sm" label="Deadlifts, small" /> },
  {
    name: 'selectable',
    render: () => (
      <SbPointChart {...range} size="lg" label="Deadlifts, selectable" selectedKey="5" onPointSelect={() => {}} />
    ),
  },
  {
    name: 'a picture, for a card that is one button',
    render: () => <SbPointChart {...range} size="sm" label="Deadlifts, picture" interactive={false} />,
  },
  {
    name: 'the page’s own readings',
    render: () => (
      <SbPointChart
        {...range}
        points={[
          { key: 'sep', day: '2026-09-01', value: 52.5, dayText: 'SEP 2026', valueText: '52.5 KG × 8' },
          { key: 'oct', day: '2026-10-01', value: 55, dayText: 'OCT 2026', valueText: '55 KG × 7' },
        ]}
        first="2026-09-01"
        size="lg"
        label="Deadlifts, best set per month"
      />
    ),
  },
  { name: 'no data', render: () => <SbPointChart {...range} points={[]} size="sm" label="Sit-ups" /> },
];
