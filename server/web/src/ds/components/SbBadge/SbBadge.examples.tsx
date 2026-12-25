import type { SbExample, SbLayer } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbBadge } from './SbBadge';

export const layer: SbLayer = 'elements';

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
