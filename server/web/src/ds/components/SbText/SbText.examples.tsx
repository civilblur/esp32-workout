import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbText } from './SbText';

export const layer: SbComponentLayer = 'primitives';

export const examples: SbExample[] = [
  {
    name: 'roles',
    render: () => (
      <SbBox direction="column" gap="xs">
        <SbText variant="label">label</SbText>
        <SbText variant="label" size="sm">
          button label
        </SbText>
        <SbText variant="body">body</SbText>
        <SbText variant="title">title</SbText>
        <SbText variant="headline">headline</SbText>
        <SbText variant="display" size="2xl">
          1234.5
        </SbText>
        <SbText variant="display" size="3xl">
          72.5
        </SbText>
      </SbBox>
    ),
  },
  {
    name: 'tones',
    render: () => (
      <SbBox direction="column" gap="xs">
        {(['default', 'description', 'accent', 'warning'] as const).map((tone) => (
          <SbText key={tone} variant="body" tone={tone}>
            {tone}
          </SbText>
        ))}
      </SbBox>
    ),
  },
  {
    name: 'truncate',
    render: () => (
      <SbBox maxWidth="layer">
        <SbText variant="body" truncate>
          A very long line that does not fit in the width of a layer and is cut with an ellipsis at its end.
        </SbText>
      </SbBox>
    ),
  },
];
