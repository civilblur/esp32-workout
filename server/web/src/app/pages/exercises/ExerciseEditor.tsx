/** One exercise's form (`WebExercises.dc.html`): a panel beside the list, the editor panel over it, or the phone's page. */
import { SbBox, SbButton, SbCard, SbDivider, SbField, SbStepper, SbText } from '../../../ds';
import type { Exercise } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { formatRest, parseRest } from '../../../model/restTime';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { renameExercise, usedIn, type ExerciseDraft, type validateExercise } from './exerciseDraft';
import { EquipmentField, Group, MuscleFields, NoteField, PictureField, StepsField } from './exerciseFields';

const words = copy.exercises;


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
  /** In the editor panel (`WebTablet.dc.html`), whose header has the title: no card of its own. @default false */
  bare?: boolean;
}

export function ExerciseEditor({ wide, title, bare = false, ...form }: EditorProps) {
  if (bare) return <Form wide {...form} />;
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
  // Derived from the stored name, so typing through a name that happens to fit does not take a chosen short name.
  const setName = (name: string) =>
    onChange({ ...draft, name, short: record ? renameExercise(record, name).short : draft.short });

  // The sizes are for the two beside each other: in a column they would be heights.
  const rest = (
    <Group label={words.rest} description={words.restHelp} className={wide ? 'grow basis-36' : undefined}>
      <SbStepper
        label={words.rest}
        value={draft.restS}
        onValueChange={(restS) => onChange({ ...draft, restS })}
        min={0}
        max={600}
        step={15}
        format={formatRest}
        parse={parseRest}
        inputMode="numeric"
        entryHint={words.restTyped}
        size={wide ? 'md' : 'lg'}
        lessLabel={words.restShorter}
        moreLabel={words.restLonger}
      />
    </Group>
  );
  const equipment = (
    <EquipmentField draft={draft} onChange={onChange} snapshot={snapshot} className={wide ? 'grow-[2] basis-64' : undefined} />
  );

  return (
    <>
      {problem && <Warning>{problem}</Warning>}
      <SbField label={words.name} error={errors.name}>
        <SbField.Input placeholder={words.namePlaceholder} value={draft.name} onValueChange={setName} />
      </SbField>
      <MuscleFields draft={draft} onChange={onChange} error={errors.primary} />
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
      <NoteField draft={draft} onChange={onChange} error={errors.note} />
      <StepsField draft={draft} onChange={onChange} error={errors.how} />
      <PictureField draft={draft} onChange={onChange} />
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
