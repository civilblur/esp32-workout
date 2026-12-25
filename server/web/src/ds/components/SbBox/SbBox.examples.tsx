import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from './SbBox';

export const layer: SbComponentLayer = 'primitives';

// This box alone: the other primitives' examples are laid out with it, and one layer holds no cycle.
const items = ['one', 'two', 'three'].map((word) => (
  <SbBox as="span" key={word}>
    {word}
  </SbBox>
));

export const examples: SbExample[] = [
  { name: 'column', render: () => <SbBox direction="column" gap="xs">{items}</SbBox> },
  {
    name: 'row, space between, padded',
    render: () => (
      <SbBox direction="row" justify="between" p="md">
        {items}
      </SbBox>
    ),
  },
  {
    name: 'a list',
    render: () => (
      <SbBox as="ul" direction="column" gap="2xs">
        <SbBox as="li">item</SbBox>
      </SbBox>
    ),
  },
];
