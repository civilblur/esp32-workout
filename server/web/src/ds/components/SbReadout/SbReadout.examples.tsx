import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbReadout } from './SbReadout';

export const layer: SbComponentLayer = 'shells';

export const examples: SbExample[] = [
  {
    name: 'a readout with unit and description',
    render: () => <SbReadout label="This week" value="1" unit="/ 2" tone="accent" description="1 more by Sunday" />,
  },
  { name: 'hero', render: () => <SbReadout label="Training days" value="84" size="3xl" /> },
];
