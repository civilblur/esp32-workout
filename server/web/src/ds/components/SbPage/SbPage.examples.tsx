import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbButton } from '../SbButton';
import { SbText } from '../SbText';
import { SbPage } from './SbPage';

export const layer: SbComponentLayer = 'layouts';

const content = <SbText variant="body">Content</SbText>;
const link = { label: 'Routines', href: '#routines' };

export const examples: SbExample[] = [
  {
    name: 'title',
    render: () => <SbPage title="Stats">{content}</SbPage>,
  },
  {
    name: 'breadcrumb or back, status and action',
    render: () => (
      <SbPage
        title="Routine B"
        back={link}
        breadcrumb={link}
        status="Unsaved changes"
        actions={<SbButton label="Save" variant="primary" />}
      >
        {content}
      </SbPage>
    ),
  },
  {
    name: 'back with the title in the bar',
    render: () => (
      <SbPage title="Settings" back={link} titlePlacement="bar" actions={<SbButton label="Save" variant="primary" />}>
        {content}
      </SbPage>
    ),
  },
];
