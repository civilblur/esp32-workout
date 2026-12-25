import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBars, type SbBarItem } from './SbBars';

export const layer: SbComponentLayer = 'composites';

const bars: SbBarItem[] = [6, 9, 6, 3, 9, 6, 0, 6, 12, 9, 3, 9].map((main, i) => ({
  key: `W${40 + i}`,
  main,
  helping: i % 3 === 0 ? 3 : 0,
  current: i === 11,
}));

export const examples: SbExample[] = [
  {
    name: 'a muscle group',
    render: () => <SbBars label="Chest: sets per week" bars={bars} average={6.5} max={15} colorGroup="chest" />,
  },
  { name: 'all groups', render: () => <SbBars label="All groups: sets per week" bars={bars} max={15} /> },
  { name: 'no data', render: () => <SbBars label="Traps: sets per week" bars={[]} max={0} /> },
];
