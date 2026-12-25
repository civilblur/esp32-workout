import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbText } from '../SbText';
import { SbDivider } from './SbDivider';

export const layer: SbComponentLayer = 'primitives';

const word = (text: string) => <SbText variant="body">{text}</SbText>;

export const examples: SbExample[] = [
  {
    name: 'horizontal',
    render: () => (
      <SbBox direction="column" gap="sm">
        {word('above')}
        <SbDivider />
        {word('below')}
      </SbBox>
    ),
  },
  {
    name: 'vertical',
    render: () => (
      <SbBox direction="row" gap="md">
        {word('start')}
        <SbDivider orientation="vertical" />
        {word('end')}
      </SbBox>
    ),
  },
];
