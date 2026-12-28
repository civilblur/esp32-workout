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

/** Nothing to undo yet: the item stays, greyed and `aria-disabled`, and says why; a click on it does nothing. */
const nothingToUndo = (
  <button
    type="button"
    role="menuitem"
    aria-disabled="true"
    aria-labelledby="example-undo-none"
    aria-describedby="example-undo-why"
    className="sb-state-layer flex w-full items-start gap-sb-sm px-sb-md py-sb-sm text-sb-disabled"
  >
    <SbIcon name="undo" />
    <span className="flex grow flex-col text-start">
      <SbText id="example-undo-none" variant="label" size="sm" tone="inherit">
        UNDO SET
      </SbText>
      <SbText id="example-undo-why" variant="body" tone="description">
        No set of this exercise logged yet
      </SbText>
    </span>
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
        <SbSplitButton label="LOG SET 1" onClick={() => {}} menuLabel="More for this set" menu={nothingToUndo} />
      </SbBox>
    ),
  },
  {
    name: 'disabled',
    render: () => (
      <SbBox className="max-w-md">
        <SbSplitButton label="LOG SET 1" onClick={() => {}} menuLabel="More for this set" menu={nothingToUndo} disabled />
      </SbBox>
    ),
  },
];
