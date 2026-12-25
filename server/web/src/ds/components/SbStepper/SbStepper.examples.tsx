import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbStepper, type SbStepperProps } from './SbStepper';

export const layer: SbComponentLayer = 'composites';

function Held({ initial, ...rest }: Omit<SbStepperProps, 'value' | 'onValueChange'> & { initial: number }) {
  const [value, setValue] = useState(initial);
  return <SbStepper {...rest} value={value} onValueChange={setValue} />;
}

const words = { label: 'Weekly target', lessLabel: 'One less', moreLabel: 'One more' };

export const examples: SbExample[] = [
  {
    name: 'in a row (44 | 64 | 44)',
    render: () => (
      <SbBox direction="row" gap="md" wrap>
        <Held {...words} initial={2} min={1} max={7} />
        <Held {...words} initial={4} min={2} max={14} unit="days" />
        <Held {...words} initial={90} min={0} max={600} step={15} format={(s) => `${s} s`} />
      </SbBox>
    ),
  },
  {
    name: 'lg, 56 px buttons',
    render: () => <Held {...words} size="lg" initial={3} min={1} max={7} />,
  },
  {
    name: 'xl, a readout with 56 px buttons',
    render: () => <Held {...words} size="xl" initial={8} min={0} max={100} step={0.25} unit="KG" />,
  },
  {
    name: 'stretched, at its bound, disabled',
    render: () => (
      <SbBox direction="column" gap="md" maxWidth="layer">
        <Held {...words} initial={1} min={1} max={7} />
        <Held {...words} initial={3} min={1} max={7} disabled />
      </SbBox>
    ),
  },
];
