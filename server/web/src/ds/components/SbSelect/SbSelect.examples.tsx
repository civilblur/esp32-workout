import { useState } from 'react';
import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbField, type SbOptionItem } from '../SbField';
import { SbIcon } from '../SbIcon';
import { SbSelect } from './SbSelect';

export const layer: SbComponentLayer = 'composites';

const types: SbOptionItem[] = [
  { value: 'full_body', label: 'Full body' },
  { value: 'push', label: 'Push' },
  { value: 'pull', label: 'Pull', disabled: true },
  { value: 'legs', label: 'Legs' },
];

const kinds: SbOptionItem[] = (['dumbbell', 'barbell', 'bodyweight', 'machine'] as const).map((kind) => ({
  value: kind,
  label: kind[0]!.toUpperCase() + kind.slice(1),
  start: <SbIcon name={kind} />,
}));

function Held({ options, disabled }: { options: SbOptionItem[]; disabled?: boolean }) {
  const [value, setValue] = useState(options[1]!.value);
  return (
    <SbBox direction="column" maxWidth="layer">
      <SbField label="Type" description="What the routine trains">
        <SbSelect value={value} onValueChange={setValue} options={options} disabled={disabled} />
      </SbField>
    </SbBox>
  );
}

const players: SbOptionItem[] = [
  { value: '', label: 'None' },
  { value: 'media_player.bedroom', label: 'Bedroom speaker', description: 'media_player.bedroom', end: 'Idle' },
  { value: 'media_player.kitchen', label: 'Kitchen speaker', description: 'media_player.kitchen', end: 'Paused' },
  { value: 'media_player.living_room', label: 'Living room speaker', description: 'media_player.living_room', end: 'Playing' },
];

const kindsOfPlayer: SbOptionItem[] = [
  { value: 'all', label: 'ALL' },
  { value: 'active', label: 'ACTIVE' },
];

function Filtered(props: { loading?: boolean; notice?: string }) {
  const [value, setValue] = useState('media_player.living_room');
  const [kind, setKind] = useState('all');
  const shown = kind === 'active' ? players.filter((option) => option.end === 'Playing') : players;
  return (
    <SbBox direction="column" maxWidth="layer">
      <SbField label="Media player">
        <SbSelect
          filterable
          value={value}
          onValueChange={setValue}
          options={shown}
          segmentOptions={kindsOfPlayer}
          segmentValue={kind}
          onSegmentValueChange={setKind}
          segmentLabel="Kind"
          noticeTone="warning"
          noticeActionLabel={props.notice ? 'TRY AGAIN' : undefined}
          onNoticeAction={() => {}}
          {...props}
        />
      </SbField>
    </SbBox>
  );
}

function Several() {
  const [values, setValues] = useState(['media_player.kitchen', 'media_player.bedroom']);
  return (
    <SbBox direction="column" maxWidth="layer">
      <SbField label="Alarm speakers">
        <SbSelect
          filterable
          values={values}
          onValuesChange={setValues}
          summary={values.length === 0 ? 'Same as media player' : `${values.length} speakers`}
          options={players.map((p) => (p.value === '' ? { ...p, label: 'Same as media player', pinned: true } : p))}
        />
      </SbField>
    </SbBox>
  );
}

export const examples: SbExample[] = [
  { name: 'several, checkboxes', render: () => <Several /> },
  { name: 'one unavailable', render: () => <Held options={types} /> },
  { name: 'with icons', render: () => <Held options={kinds} /> },
  { name: 'disabled', render: () => <Held options={types} disabled /> },
  { name: 'filterable, second lines and segments', render: () => <Filtered /> },
  { name: 'loading', render: () => <Filtered loading /> },
  { name: 'a notice with its action', render: () => <Filtered notice="Can't reach Home Assistant" /> },
];
