import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { iconPaths } from './paths';
import { SbIcon, type SbIconName } from './SbIcon';

export const layer: SbComponentLayer = 'primitives';

const names = Object.keys(iconPaths) as SbIconName[];

export const examples: SbExample[] = [
  {
    name: 'all',
    render: () => (
      <SbBox direction="row" gap="md" wrap>
        {names.map((name) => (
          <SbIcon key={name} name={name} label={name} />
        ))}
      </SbBox>
    ),
  },
  {
    name: 'sizes, decorative',
    render: () => (
      <SbBox direction="row" gap="md" align="center">
        {(['sm', 'md', 'lg'] as const).map((size) => (
          <SbIcon key={size} name="plus" size={size} />
        ))}
      </SbBox>
    ),
  },
];
