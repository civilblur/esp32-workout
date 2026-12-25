import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbSegmented, type SbSegmentedProps } from './SbSegmented';

export const layer: SbComponentLayer = 'composites';

const ranges = ['4W', '12W', '6M', '1Y', 'ALL'].map((label) => ({ value: label, label }));

function Held(props: Pick<SbSegmentedProps<string>, 'options' | 'width'>) {
  const [value, setValue] = useState(props.options[1]!.value);
  return <SbSegmented label="Range" {...props} value={value} onValueChange={setValue} />;
}

export const examples: SbExample[] = [
  { name: 'auto', render: () => <Held options={ranges} /> },
  {
    name: 'full width, one unavailable',
    render: () => (
      <SbBox direction="column" maxWidth="layer">
        <Held width="full" options={ranges.map((range) => ({ ...range, disabled: range.value === 'ALL' }))} />
      </SbBox>
    ),
  },
];
