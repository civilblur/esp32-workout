import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbField, type SbOptionItem } from '../SbField';
import { SbIcon } from '../SbIcon';
import { SbSelect } from './SbSelect';

export const layer: SbComponentLayer = 'composites';

const types: SbOptionItem[] = [
  { value: 'full_body', label: 'Full body' },
  { value: 'push', label: 'Push' },
  { value: 'pull', label: 'Pull', disabled: true },
  { value: 'legs', label: 'Legs' },
];

const kinds: SbOptionItem[] = (['dumbbell', 'barbell', 'bodyweight', 'machine'] as const).map((kind) => ({
  value: kind,
  label: kind[0]!.toUpperCase() + kind.slice(1),
  start: <SbIcon name={kind} />,
}));

function Held({ options, disabled }: { options: SbOptionItem[]; disabled?: boolean }) {
  const [value, setValue] = useState(options[1]!.value);
  return (
    <SbBox direction="column" maxWidth="layer">
      <SbField label="Type" description="What the routine trains">
        <SbSelect value={value} onValueChange={setValue} options={options} disabled={disabled} />
      </SbField>
    </SbBox>
  );
}

export const examples: SbExample[] = [
  { name: 'one unavailable', render: () => <Held options={types} /> },
  { name: 'with icons', render: () => <Held options={kinds} /> },
  { name: 'disabled', render: () => <Held options={types} disabled /> },
];
