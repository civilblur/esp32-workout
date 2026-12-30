/** The fields of an exercise that the exercise editor and the routine editor's panel share. */
import { useId, useLayoutEffect, useRef, useState, type ReactNode } from 'react';

import { SbBox, SbButton, SbChip, SbField, SbIcon, SbSelect, SbText, useSbWidth } from '../../../ds';
import { MUSCLE_GROUPS, utf8Length, type MuscleGroup } from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import type { Snapshot } from '../../../model/replica';
import { useApi } from '../../context';
import { copy } from '../../copy';
import { ExercisePicture } from '../../graphics/ExercisePicture';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { pictureLayers } from '../../graphics/pictures';
import { makeJpeg, MakeJpegError } from '../../pictures/makeJpeg';
import { Warning } from '../../ServerBanner';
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

/** A caption over what is not one form control; `description`, a line under it that the group is described by. */
export function Group({
  label,
  description,
  className,
  children,
}: {
  label: string;
  description?: string;
  className?: string;
  children: ReactNode;
}) {
  const id = useId();
  const descriptionId = useId();
  return (
    <SbBox
      role="group"
      aria-labelledby={id}
      aria-describedby={description ? descriptionId : undefined}
      direction="column"
      gap="2xs"
      className={className}
    >
      <SbText id={id} variant="label" tone="description">
        {label}
      </SbText>
      {children}
      {description && (
        <SbText id={descriptionId} variant="body" tone="description">
          {description}
        </SbText>
      )}
    </SbBox>
  );
}

/** A group on the body map, alone and solid: it names the group (the label beside it says which). */
const groupFigure = (group: MuscleGroup, size: number) => (
  <MuscleIcon primary={group} secondary={[]} size={size} label={copy.groups[group]} />
);

export function MuscleFields({ draft, onChange, error }: FieldProps & { error: string | undefined }) {
  // A phone's select is a sheet of 56 px rows: the figure is bigger there, so the groups are told apart.
  const figurePx = useSbWidth() === 'phone' ? 40 : 32;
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
        <SbSelect
          value={draft.primary ?? ''}
          options={[
            ...(draft.primary === null ? [{ value: '', label: words.pickGroup }] : []),
            ...MUSCLE_GROUPS.map((group) => ({ value: group, label: copy.groups[group], start: groupFigure(group, figurePx) })),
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
              start={groupFigure(group, 24)}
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
      <SbSelect
        value={equipmentValue(draft, snapshot)}
        options={options.map((option) => ({ ...option, start: <SbIcon name={option.equipment} /> }))}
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

/** PICTURE: the built-in one, or an image chosen here, uploaded at once and saved with the exercise. */
export function PictureField(props: FieldProps) {
  // Per exercise: an upload still out when another one is shown is dropped.
  return <Picture key={props.draft.id} {...props} />;
}

function Picture({ draft, onChange }: FieldProps) {
  const api = useApi();
  const saved = useSnapshot().exercises.find((e) => e.id === draft.id)?.pictureUpload;
  const input = useRef<HTMLInputElement>(null);
  const helpId = useId();
  const [busy, setBusy] = useState(false);
  const [problem, setProblem] = useState<keyof typeof words.pictureErrors | null>(null);
  // The upload answers later: it goes on the draft as it is then.
  const latest = useRef<FieldProps | null>(null);
  useLayoutEffect(() => {
    latest.current = { draft, onChange };
    return () => {
      latest.current = null;
    };
  });

  const put = (pictureUpload: string | null) => {
    if (latest.current) latest.current.onChange({ ...latest.current.draft, pictureUpload });
  };
  const choose = async (file: File) => {
    setBusy(true);
    setProblem(null);
    try {
      const { picture_id } = await api.uploadPicture(await makeJpeg(file));
      put(picture_id);
    } catch (error) {
      setProblem(error instanceof MakeJpegError ? error.code : 'failed');
    }
    setBusy(false);
  };

  const builtIn = draft.picture !== null && pictureLayers(draft.picture) !== null;
  const status =
    draft.pictureUpload !== null
      ? draft.pictureUpload === saved
        ? words.pictureUploaded
        : words.pictureNew
      : builtIn
        ? words.builtIn
        : words.noPicture;
  return (
    <Group label={words.picture}>
      <SbBox direction="row" gap="md" align="end" wrap>
        <SbBox align="center" justify="center" className="size-[120px] shrink-0 overflow-hidden border border-sb-outline">
          <ExercisePicture
            slug={draft.picture}
            uploadId={draft.pictureUpload}
            uploadLabel={words.uploadedLabel(draft.name)}
            primary={draft.primary}
            secondary={draft.secondary}
            size={120}
            label={draft.primary === null ? draft.name : copy.trains(groupsLine(draft))}
          />
        </SbBox>
        <SbBox direction="column" gap="xs" align="start">
          {/* Read out when it changes. Not a second status role: the page's is "Unsaved changes". */}
          <SbBox aria-live="polite">
            <SbText variant="body" tone="description">
              {status}
            </SbText>
          </SbBox>
          <SbButton
            label={words.choosePicture}
            iconStart="upload"
            aria-describedby={helpId}
            loading={busy}
            onClick={() => input.current?.click()}
          />
          {draft.pictureUpload !== null && (
            <SbButton
              label={builtIn ? words.useBuiltIn : words.removePicture}
              disabled={busy}
              onClick={() => {
                setProblem(null);
                put(null);
              }}
            />
          )}
          <input
            ref={input}
            type="file"
            accept="image/*"
            hidden
            onChange={(event) => {
              const file = event.target.files?.[0];
              // Cleared, so the same file can be chosen again.
              event.target.value = '';
              if (file) void choose(file);
            }}
          />
        </SbBox>
      </SbBox>
      <SbText id={helpId} variant="body" tone="description">
        {words.pictureHelp}
      </SbText>
      {draft.pictureUpload !== null && (
        <SbText variant="body" tone="description">
          {words.pictureBoard}
        </SbText>
      )}
      {problem && <Warning>{words.pictureErrors[problem]}</Warning>}
    </Group>
  );
}
