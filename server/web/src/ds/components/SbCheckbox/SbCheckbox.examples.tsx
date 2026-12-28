import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbCheckbox } from './SbCheckbox';

export const layer: SbComponentLayer = 'elements';

function Held({ disabled, start = false }: { disabled?: boolean; start?: boolean }) {
  const [checked, setChecked] = useState(start);
  return (
    <SbCheckbox
      label="Play workout music when a session starts"
      checked={checked}
      onCheckedChange={setChecked}
      disabled={disabled}
    />
  );
}

export const examples: SbExample[] = [
  { name: 'cleared', render: () => <Held /> },
  { name: 'ticked', render: () => <Held start /> },
  { name: 'disabled', render: () => <Held disabled start /> },
];
