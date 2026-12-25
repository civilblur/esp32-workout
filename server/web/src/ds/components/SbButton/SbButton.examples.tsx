import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbButton } from './SbButton';

export const layer: SbComponentLayer = 'elements';

const variants = ['primary', 'secondary', 'ghost'] as const;

export const examples: SbExample[] = [
  {
    name: 'variants',
    render: () => (
      <SbBox direction="row" gap="md" wrap>
        {variants.map((variant) => (
          <SbButton key={variant} label={variant} variant={variant} />
        ))}
      </SbBox>
    ),
  },
  {
    name: 'disabled and loading',
    render: () => (
      <SbBox direction="row" gap="md" wrap>
        {variants.map((variant) => (
          <SbButton key={variant} label={variant} variant={variant} disabled />
        ))}
        <SbButton label="Saving" variant="primary" loading />
      </SbBox>
    ),
  },
  {
    name: 'lg, full width, with an icon',
    render: () => (
      <SbBox gap="md">
        <SbButton label="Log in" variant="primary" size="lg" width="full" />
        <SbButton label="Add exercise" iconStart="plus" />
      </SbBox>
    ),
  },
];
