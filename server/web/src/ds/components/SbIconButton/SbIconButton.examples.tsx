import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbIconButton } from './SbIconButton';

export const layer: SbComponentLayer = 'elements';

export const examples: SbExample[] = [
  {
    name: 'variants and disabled',
    render: () => (
      <SbBox direction="row" gap="md">
        <SbIconButton icon="plus" label="One more" />
        <SbIconButton icon="close" label="Remove" tone="description" />
        <SbIconButton icon="close" label="Close" iconSize="md" />
        <SbIconButton icon="up" label="Move up" variant="secondary" />
        <SbIconButton icon="close" label="Remove, unavailable" disabled />
        <SbIconButton icon="up" label="Move up, unavailable" variant="secondary" disabled />
      </SbBox>
    ),
  },
];
