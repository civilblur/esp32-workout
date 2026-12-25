import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbBadge } from './SbBadge';

export const layer: SbComponentLayer = 'elements';

export const examples: SbExample[] = [
  {
    name: 'variants',
    render: () => (
      <SbBox direction="row" gap="md">
        <SbBadge label="Next" variant="accent" />
        <SbBadge label="Hidden" />
        <SbBadge label="Overdue" variant="warning" />
      </SbBox>
    ),
  },
];
