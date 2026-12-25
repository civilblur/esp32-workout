/** One exercise's form (`WebExercises.dc.html`): a panel beside the list, or the phone's page. */
import { useId, type ReactNode } from 'react';

import { SbBox, SbButton, SbCard, SbChip, SbDivider, SbField, SbStepper, SbText } from '../../../ds';
import { MUSCLE_GROUPS, type Exercise, type MuscleGroup } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import { ExercisePicture } from '../../graphics/ExercisePicture';
import { pictureLayers } from '../../graphics/pictures';
import { Warning } from '../../ServerBanner';
import {
  equipmentOptions,
  equipmentValue,
  renameExercise,
  setEquipment,
  usedIn,
  type ExerciseDraft,
  type validateExercise,
} from './exerciseDraft';

const words = copy.exercises;

const mmss = (s: number) => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;

interface EditorProps {
  snapshot: Snapshot;
  draft: ExerciseDraft;
  /** The record the draft is of; a new exercise has none. */
  record: Exercise | undefined;
  errors: ReturnType<typeof validateExercise>;
  /** What went wrong with the last SAVE or DELETE. */
  problem: string | null;
  onChange: (draft: ExerciseDraft) => void;
  onDelete: () => void;
  wide: boolean;
  /** Wide: the panel's title. */
  title: string;
}

export function ExerciseEditor({ wide, title, ...form }: EditorProps) {
  if (!wide) {
    return (
      <SbBox direction="column" gap="md">
        <Form wide={false} {...form} />
      </SbBox>
    );
  }
  return (
    <SbCard title={title} className="grow basis-[22rem]">
      <Form wide {...form} />
    </SbCard>
  );
}

function Form({ snapshot, draft, record, errors, problem, onChange, onDelete, wide }: Omit<EditorProps, 'title'>) {
  const groups = MUSCLE_GROUPS.filter((group) => group !== draft.primary);
  const options = equipmentOptions(snapshot);

  const setPrimary = (value: string) => {
    const primary = MUSCLE_GROUPS.find((group) => group === value) ?? null;
    onChange({ ...draft, primary, secondary: draft.secondary.filter((group) => group !== primary) });
  };
  const toggle = (group: MuscleGroup, on: boolean) =>
    onChange({
      ...draft,
      secondary: on ? [...draft.secondary, group] : draft.secondary.filter((each) => each !== group),
    });
  // Derived from the stored name, so typing through a name that happens to fit does not take a chosen short name.
  const setName = (name: string) =>
    onChange({ ...draft, name, short: record ? renameExercise(record, name).short : draft.short });

  const rest = (
    <Group label={words.rest} className="grow basis-36">
      <SbStepper
        label={words.rest}
        value={draft.restS}
        onValueChange={(restS) => onChange({ ...draft, restS })}
        min={0}
        max={600}
        step={15}
        format={mmss}
        size={wide ? 'md' : 'lg'}
        lessLabel={words.restShorter}
        moreLabel={words.restLonger}
      />
    </Group>
  );
  const equipment = (
    <SbField label={words.equipment} className="grow-[2] basis-48">
      <SbField.Select
        value={equipmentValue(draft, snapshot)}
        options={options}
        onValueChange={(value) => onChange(setEquipment(draft, options.find((o) => o.value === value)!))}
      />
    </SbField>
  );

  return (
    <>
      {problem && <Warning>{problem}</Warning>}
      <SbField label={words.name} error={errors.name}>
        <SbField.Input placeholder={words.namePlaceholder} value={draft.name} onValueChange={setName} />
      </SbField>
      <SbField label={words.primary} error={errors.primary}>
        <SbField.Select
          value={draft.primary ?? ''}
          options={[
            ...(draft.primary === null ? [{ value: '', label: words.pickGroup }] : []),
            ...MUSCLE_GROUPS.map((group) => ({ value: group, label: copy.groups[group] })),
          ]}
          onValueChange={setPrimary}
        />
      </SbField>
      <Group label={words.secondary}>
        <SbBox direction="row" gap="2xs" wrap>
          {groups.map((group) => (
            <SbChip
              key={group}
              label={copy.groups[group]}
              pressed={draft.secondary.includes(group)}
              onPressedChange={(on) => toggle(group, on)}
            />
          ))}
        </SbBox>
      </Group>
      {wide ? (
        <SbBox direction="row" gap="md" wrap>
          {equipment}
          {rest}
        </SbBox>
      ) : (
        <>
          {equipment}
          {rest}
        </>
      )}
      <SbField label={words.note} error={errors.note}>
        <SbField.TextArea
          placeholder={words.notePlaceholder}
          value={draft.note}
          onValueChange={(note) => onChange({ ...draft, note })}
        />
      </SbField>
      <Group label={words.picture}>
        <SbBox direction="row" gap="md" align="end">
          <SbBox align="center" justify="center" className="size-[120px] shrink-0 overflow-hidden border border-sb-outline">
            <ExercisePicture
              slug={draft.picture}
              primary={draft.primary}
              secondary={draft.secondary}
              size={120}
              label={draft.name}
            />
          </SbBox>
          <SbText variant="body" tone="description">
            {draft.picture !== null && pictureLayers(draft.picture) ? words.builtIn : words.noPicture}
          </SbText>
        </SbBox>
      </Group>
      {record && (
        <>
          <SbDivider />
          <Group label={words.usedIn}>
            <SbText variant="body">{usedIn(snapshot, record.id) ?? words.notInRoutine}</SbText>
          </Group>
          <SbBox>
            <SbButton label={words.delete} ariaLabel={words.deleteLabel(record.name)} onClick={onDelete} />
          </SbBox>
        </>
      )}
    </>
  );
}

/** A caption over what is not one form control. */
function Group({ label, className, children }: { label: string; className?: string; children: ReactNode }) {
  const id = useId();
  return (
    <SbBox role="group" aria-labelledby={id} direction="column" gap="2xs" className={className}>
      <SbText id={id} variant="label" tone="description">
        {label}
      </SbText>
      {children}
    </SbBox>
  );
}
