/** The fields of an exercise that the exercise editor and the routine editor's panel share. */
import { useId, type ReactNode } from 'react';

import { SbBox, SbChip, SbField, SbText } from '../../../ds';
import { MUSCLE_GROUPS, utf8Length, type MuscleGroup } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import { ExercisePicture } from '../../graphics/ExercisePicture';
import { pictureLayers } from '../../graphics/pictures';
import {
  equipmentOptions,
  equipmentValue,
  groupsLine,
  HOW_BYTES,
  setEquipment,
  unseenOnBoard,
  type ExerciseDraft,
} from './exerciseDraft';

const words = copy.exercises;

interface FieldProps {
  draft: ExerciseDraft;
  onChange: (draft: ExerciseDraft) => void;
}

/** A caption over what is not one form control. */
export function Group({ label, className, children }: { label: string; className?: string; children: ReactNode }) {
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

export function MuscleFields({ draft, onChange, error }: FieldProps & { error: string | undefined }) {
  const groups = MUSCLE_GROUPS.filter((group) => group !== draft.primary);
  const setPrimary = (value: string) => {
    const primary = MUSCLE_GROUPS.find((group) => group === value) ?? null;
    onChange({ ...draft, primary, secondary: draft.secondary.filter((group) => group !== primary) });
  };
  const toggle = (group: MuscleGroup, on: boolean) =>
    onChange({
      ...draft,
      secondary: on ? [...draft.secondary, group] : draft.secondary.filter((each) => each !== group),
    });
  return (
    <>
      <SbField label={words.primary} error={error}>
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
    </>
  );
}

export function EquipmentField({ draft, onChange, snapshot, className }: FieldProps & { snapshot: Snapshot; className?: string }) {
  const options = equipmentOptions(snapshot);
  return (
    <SbField label={words.equipment} className={className}>
      <SbField.Select
        value={equipmentValue(draft, snapshot)}
        options={options}
        onValueChange={(value) => onChange(setEquipment(draft, options.find((o) => o.value === value)!))}
      />
    </SbField>
  );
}

export function NoteField({ draft, onChange, error }: FieldProps & { error: string | undefined }) {
  return (
    <SbField label={words.note} error={error}>
      <SbField.TextArea
        placeholder={words.notePlaceholder}
        value={draft.note}
        onValueChange={(note) => onChange({ ...draft, note })}
      />
    </SbField>
  );
}

/** The exercise how-to (GLOSSARY): one step per line, after the note. */
export function StepsField({ draft, onChange, error }: FieldProps & { error: string | undefined }) {
  const unseen = unseenOnBoard(draft.how);
  const help = words.stepsHelp(utf8Length(draft.how), HOW_BYTES);
  return (
    <SbField
      label={words.steps}
      description={unseen.length > 0 ? `${help}. ${words.stepsUnseen(unseen.join(' '))}` : help}
      error={error}
    >
      <SbField.TextArea
        rows={10}
        grows
        placeholder={words.stepsPlaceholder}
        value={draft.how}
        onValueChange={(how) => onChange({ ...draft, how })}
      />
    </SbField>
  );
}

export function PictureField({ draft }: { draft: ExerciseDraft }) {
  return (
    <Group label={words.picture}>
      <SbBox direction="row" gap="md" align="end">
        <SbBox align="center" justify="center" className="size-[120px] shrink-0 overflow-hidden border border-sb-outline">
          <ExercisePicture
            slug={draft.picture}
            primary={draft.primary}
            secondary={draft.secondary}
            size={120}
            label={draft.primary === null ? draft.name : copy.trains(groupsLine(draft))}
          />
        </SbBox>
        <SbText variant="body" tone="description">
          {draft.picture !== null && pictureLayers(draft.picture) ? words.builtIn : words.noPicture}
        </SbText>
      </SbBox>
    </Group>
  );
}
