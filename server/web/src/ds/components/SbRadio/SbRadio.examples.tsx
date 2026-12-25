import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbRadio } from './SbRadio';

export const layer: SbComponentLayer = 'elements';

// Each theme's showcase run renders its own group, so the name is per example.
function Choice({ name, disabled }: { name: string; disabled?: boolean }) {
  const [value, setValue] = useState('a');
  return (
    <SbBox direction="row" gap="xs">
      {['a', 'b'].map((option) => (
        <SbRadio
          key={option}
          name={name}
          value={option}
          label={`Option ${option}`}
          checked={value === option}
          onCheckedChange={() => setValue(option)}
          disabled={disabled}
        />
      ))}
    </SbBox>
  );
}

export const examples: SbExample[] = [
  { name: 'a choice', render: () => <Choice name="showcase-choice" /> },
  { name: 'disabled', render: () => <Choice name="showcase-disabled" disabled /> },
];
