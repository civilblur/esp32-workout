import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbButton } from '../SbButton';
import { SbListRow } from '../SbListRow';
import { SbText } from '../SbText';
import { SbCard } from './SbCard';

export const layer: SbComponentLayer = 'shells';

const body = <SbText variant="body">Content</SbText>;

export const examples: SbExample[] = [
  {
    name: 'title, description and action',
    render: () => (
      <SbCard title="Devices" description="What syncs here" action={<SbButton label="Add" variant="ghost" />}>
        {body}
      </SbCard>
    ),
  },
  { name: 'untitled', render: () => <SbCard>{body}</SbCard> },
  {
    name: 'not cut, as a div',
    render: () => (
      <SbCard as="div" cut={false} title="Accounts">
        {body}
      </SbCard>
    ),
  },
  {
    name: 'plain and opening rows',
    render: () => (
      <SbCard title="Exercises">
        <SbBox>
          <SbListRow label="Workout display" description="Synced 07:30" end={<SbButton label="Remove" variant="ghost" />} />
          <SbListRow label="Deadlifts" description="Back, hamstrings" chevron onClick={() => {}} />
          <SbListRow label="Bench press" description="Chest" chevron selected onClick={() => {}} />
        </SbBox>
      </SbCard>
    ),
  },
];
