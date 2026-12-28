import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbField } from './SbField';

export const layer: SbComponentLayer = 'shells';

function Form({ disabled }: { disabled?: boolean }) {
  const [name, setName] = useState('Routine B');
  const [note, setNote] = useState('');
  return (
    <SbBox direction="column" gap="md" maxWidth="layer">
      <SbField label="Name">
        <SbField.Input value={name} onValueChange={setName} disabled={disabled} />
      </SbField>
      <SbField label="Note">
        <SbField.TextArea value={note} onValueChange={setNote} placeholder="Cues, setup" disabled={disabled} />
      </SbField>
    </SbBox>
  );
}

export const examples: SbExample[] = [
  { name: 'input, text area', render: () => <Form /> },
  { name: 'disabled', render: () => <Form disabled /> },
  {
    name: 'error, and a hidden label',
    render: () => (
      <SbBox direction="column" gap="md" maxWidth="layer">
        <SbField label="Password" error="Wrong user name or password">
          <SbField.Input value="secret1" onValueChange={() => {}} type="password" />
        </SbField>
        <SbField label="Deadlifts sets" labelHidden>
          <SbField.Input value="3" onValueChange={() => {}} inputMode="numeric" />
        </SbField>
      </SbBox>
    ),
  },
];
