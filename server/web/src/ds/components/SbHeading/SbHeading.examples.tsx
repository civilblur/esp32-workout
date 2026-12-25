import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbHeading } from './SbHeading';

export const layer: SbComponentLayer = 'primitives';

export const examples: SbExample[] = [
  {
    name: 'levels',
    render: () => (
      <SbBox direction="column" gap="xs">
        <SbHeading level={1}>page title</SbHeading>
        <SbHeading level={2}>section label</SbHeading>
        <SbHeading level={3}>group label</SbHeading>
      </SbBox>
    ),
  },
  {
    name: 'layer title',
    render: () => (
      <SbHeading level={2} variant="title">
        Delete shoulder press?
      </SbHeading>
    ),
  },
];
