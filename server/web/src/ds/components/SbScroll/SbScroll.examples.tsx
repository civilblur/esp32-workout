import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbText } from '../SbText';
import { SbScroll } from './SbScroll';

export const layer: SbComponentLayer = 'primitives';

const rows = Array.from({ length: 20 }, (_, i) => (
  <SbText key={i} as="p" variant="body">
    row {i + 1}
  </SbText>
));

export const examples: SbExample[] = [
  { name: 'down', render: () => <SbScroll className="h-40">{rows}</SbScroll> },
  {
    name: 'across',
    render: () => (
      <SbScroll axis="x">
        <SbBox direction="row" gap="xl" pb="xs">
          {rows}
        </SbBox>
      </SbScroll>
    ),
  },
];
