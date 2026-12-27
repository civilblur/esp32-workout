/**
 * The selected exercise's own fields (`WebRoutineEditor.dc.html`'s panel): they change in every routine, and are
 * saved with this one.
 */
import { SbBox, SbCard, SbText } from '../../../ds';
import type { Exercise } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { Warning } from '../../ServerBanner';
import { groupsLine, validateExercise } from '../exercises/exerciseDraft';
import { EquipmentField, MuscleFields, NoteField, PictureField, StepsField } from '../exercises/exerciseFields';

const words = copy.routines;

interface PanelProps {
  snapshot: Snapshot;
  exercise: Exercise;
  /** SAVE was pressed: its errors show. */
  tried: boolean;
  onChange: (exercise: Exercise) => void;
}

/** The fields themselves: in the wide panel, and in the phone's sub-view of one exercise. */
export function SelectedExerciseFields({ snapshot, exercise, tried, onChange }: PanelProps) {
  const errors = tried ? validateExercise(exercise) : {};
  return (
    <>
      {/* There is no name field here: a stored name the server would refuse is said. */}
      {errors.name && <Warning>{errors.name}</Warning>}
      <MuscleFields draft={exercise} onChange={onChange} error={errors.primary} />
      <EquipmentField draft={exercise} onChange={onChange} snapshot={snapshot} />
      <NoteField draft={exercise} onChange={onChange} error={errors.note} />
      <StepsField draft={exercise} onChange={onChange} error={errors.how} />
      <PictureField draft={exercise} onChange={onChange} />
    </>
  );
}

/** In the editor panel (`WebTablet.dc.html`), whose header has the exercise's name: no card of its own. */
export function SelectedExerciseBody(props: PanelProps) {
  const { exercise } = props;
  return (
    <>
      <SbBox direction="row" gap="md" align="center" justify="between">
        <SbText variant="body" tone="description">
          {words.appliesEverywhere}
        </SbText>
        <MuscleIcon
          primary={exercise.primary}
          secondary={exercise.secondary}
          view="both"
          size={43}
          label={exercise.primary === null ? exercise.name : copy.trains(groupsLine(exercise))}
        />
      </SbBox>
      <SelectedExerciseFields {...props} />
    </>
  );
}

export function SelectedExercisePanel(props: PanelProps) {
  const { exercise } = props;
  return (
    <SbCard
      title={words.selected}
      action={
        <MuscleIcon
          primary={exercise.primary}
          secondary={exercise.secondary}
          view="both"
          size={43}
          label={exercise.primary === null ? exercise.name : copy.trains(groupsLine(exercise))}
        />
      }
    >
      <SbBox direction="column" gap="2xs">
        <SbText variant="title">{exercise.name}</SbText>
        <SbText variant="body" tone="description">
          {words.appliesEverywhere}
        </SbText>
      </SbBox>
      <SelectedExerciseFields {...props} />
    </SbCard>
  );
}
