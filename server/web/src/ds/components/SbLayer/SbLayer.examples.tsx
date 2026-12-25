import { useState } from 'react';
import type { SbExample, SbLayer as SbLayerName } from '../../foundation/types';
import { SbActionGroup } from '../SbActionGroup';
import { SbButton } from '../SbButton';
import { SbText } from '../SbText';
import { SbLayer } from './SbLayer';

// No annotation: `SbLayer` here is the component.
export const layer = 'composites' satisfies SbLayerName;

function Opened({ footer }: { footer?: boolean }) {
  const [open, setOpen] = useState(false);
  const close = () => setOpen(false);
  return (
    <>
      <SbButton label="Open the layer" onClick={() => setOpen(true)} />
      <SbLayer
        open={open}
        title="Pair a device"
        onClose={close}
        footer={
          footer && (
            <SbActionGroup align="end">
              <SbButton label="New code" onClick={close} />
            </SbActionGroup>
          )
        }
      >
        <SbText variant="body">Type this code on the device</SbText>
      </SbLayer>
    </>
  );
}

export const examples: SbExample[] = [
  { name: 'a look', render: () => <Opened /> },
  { name: 'with a footer', render: () => <Opened footer /> },
];
