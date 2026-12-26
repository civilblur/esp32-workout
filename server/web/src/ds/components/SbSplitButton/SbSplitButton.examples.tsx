import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import { SbSplitButton } from './SbSplitButton';

export const layer: SbComponentLayer = 'composites';

const undo = (
  <button type="button" role="menuitem" className="sb-state-layer flex h-14 w-full items-center gap-sb-sm px-sb-md">
    <SbIcon name="undo" />
    <SbText variant="label" size="sm" className="grow text-start">
      UNDO SET 2
    </SbText>
    <SbText variant="body" tone="description" className="tabular-nums">
      8 kg × 10
    </SbText>
  </button>
);

export const examples: SbExample[] = [
  {
    name: 'with a menu',
    render: () => (
      <SbBox pt="xl" className="max-w-md">
        <SbSplitButton label="LOG SET 3" onClick={() => {}} menuLabel="More for this set" menu={undo} />
      </SbBox>
    ),
  },
  {
    name: 'nothing to undo yet',
    render: () => (
      <SbBox className="max-w-md">
        <SbSplitButton label="LOG SET 1" onClick={() => {}} menuLabel="More for this set" menu={undo} menuDisabled />
      </SbBox>
    ),
  },
  {
    name: 'disabled',
    render: () => (
      <SbBox className="max-w-md">
        <SbSplitButton label="LOG SET 1" onClick={() => {}} menuLabel="More for this set" menu={undo} disabled menuDisabled />
      </SbBox>
    ),
  },
];
