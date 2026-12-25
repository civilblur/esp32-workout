import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbText } from '../SbText';
import { SbSurface, type SbSurfaceProps } from './SbSurface';

export const layer: SbComponentLayer = 'primitives';
export const internal = true;

const surface = (props: SbSurfaceProps) => (
  <SbSurface {...props}>
    <SbBox p="md">
      <SbText variant="body">content</SbText>
    </SbBox>
  </SbSurface>
);

export const examples: SbExample[] = [
  { name: 'outline', render: () => surface({}) },
  { name: 'cut', render: () => surface({ cut: true }) },
  { name: 'accent container', render: () => surface({ fill: 'accent-container' }) },
  { name: 'accent fade', render: () => surface({ outline: false, fill: 'accent-fade' }) },
  { name: 'cut, accent container', render: () => surface({ cut: true, fill: 'accent-container' }) },
  { name: 'cut, accent fade', render: () => surface({ cut: true, fill: 'accent-fade' }) },
];
