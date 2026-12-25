import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbChip } from './SbChip';

export const layer: SbComponentLayer = 'elements';

function Toggles() {
  const [on, setOn] = useState<string[]>(['Back']);
  return (
    <SbBox direction="row" gap="xs" wrap>
      {['Chest', 'Back', 'Quads'].map((label) => (
        <SbChip
          key={label}
          label={label}
          pressed={on.includes(label)}
          onPressedChange={(pressed) => setOn(pressed ? [...on, label] : on.filter((other) => other !== label))}
        />
      ))}
    </SbBox>
  );
}

export const examples: SbExample[] = [
  { name: 'toggles', render: () => <Toggles /> },
  {
    name: 'disabled',
    render: () => (
      <SbBox direction="row" gap="xs">
        <SbChip label="Off" pressed={false} onPressedChange={() => {}} disabled />
        <SbChip label="On" pressed onPressedChange={() => {}} disabled />
      </SbBox>
    ),
  },
];
