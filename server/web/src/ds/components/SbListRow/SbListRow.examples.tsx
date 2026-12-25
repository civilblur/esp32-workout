import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbIcon } from '../SbIcon';
import { SbListRow } from './SbListRow';

export const layer: SbComponentLayer = 'shells';

export const examples: SbExample[] = [
  {
    name: 'static, button, link, selected',
    render: () => (
      <SbBox>
        <SbListRow label="Workout display" description="Synced 07:30" />
        <SbListRow label="Deadlifts" description="Back, hamstrings" value="Barbell" onClick={() => {}} />
        <SbListRow label="Settings" href="/settings" chevron />
        <SbListRow label="Bench press" description="Chest" selected onClick={() => {}} />
      </SbBox>
    ),
  },
  {
    name: 'one line each, 16 px (the exercise list)',
    render: () => (
      <SbBox maxWidth="layer">
        <SbListRow
          label="Single-arm dumbbell bent-over row with a pause at the top"
          description="Back, biceps, forearms, traps, core"
          value="Routine B, Routine C"
          size="md"
          truncate
          onClick={() => {}}
        />
        <SbListRow label="Deadlifts" description="Back, hamstrings" size="md" truncate onClick={() => {}} />
      </SbBox>
    ),
  },
  {
    name: 'tag, slots and a toned value',
    render: () => (
      <SbListRow
        label="Routine B"
        description="Pull, 6 exercises"
        badgeLabel="Next"
        start={<SbIcon name="routines" />}
        value="2 days ago"
        valueTone="accent"
        chevron
        onClick={() => {}}
      />
    ),
  },
];
