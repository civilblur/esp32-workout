import type { SbExample, SbLayer } from '../../foundation/types';
import { SbButton } from '../SbButton';
import { SbText } from '../SbText';
import { SbActionGroup } from './SbActionGroup';

export const layer: SbLayer = 'shells';

export const examples: SbExample[] = (['start', 'end', 'between'] as const).map((align) => ({
  name: align,
  render: () => (
    <SbActionGroup align={align}>
      <SbText variant="body" tone="description">
        Unsaved changes
      </SbText>
      <SbButton label="Save" variant="primary" />
    </SbActionGroup>
  ),
}));
