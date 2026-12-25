import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbButton } from '../SbButton';
import { SbIcon } from '../SbIcon';
import { SbListRow } from '../SbListRow';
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
    name: 'media and description; the headline over the content below 900 px',
    render: () => (
      <SbPage
        title="Routine B"
        back={link}
        titlePlacement="body"
        media={<SbIcon name="exercises" size="lg" />}
        description="28 Sep to 23 Dec 2026"
      >
        {content}
      </SbPage>
    ),
  },
  {
    name: 'rows edge to edge below 900 px',
    render: () => (
      <SbPage title="Exercises" bodyPx="none">
        <div>
          <SbListRow label="Deadlifts" description="Back, hamstrings" chevron onClick={() => {}} />
          <SbListRow label="Bench press" description="Chest" chevron onClick={() => {}} />
        </div>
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
