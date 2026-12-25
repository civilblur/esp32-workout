import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbButton } from '../SbButton';
import { SbConfirm } from './SbConfirm';

export const layer: SbComponentLayer = 'composites';

function Opened() {
  const [open, setOpen] = useState(false);
  return (
    <>
      <SbButton label="Delete" onClick={() => setOpen(true)} />
      <SbConfirm
        open={open}
        title="Delete shoulder press?"
        description="It leaves Routine B. The sets you logged with it stay in your history."
        confirmLabel="DELETE"
        onConfirm={() => setOpen(false)}
        onCancel={() => setOpen(false)}
      />
    </>
  );
}

export const examples: SbExample[] = [{ name: 'a question', render: () => <Opened /> }];
