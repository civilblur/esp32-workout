import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbActionGroup } from '../SbActionGroup';
import { SbButton } from '../SbButton';
import { SbText } from '../SbText';
import { SbLayer } from './SbLayer';

export const layer: SbComponentLayer = 'composites';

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
