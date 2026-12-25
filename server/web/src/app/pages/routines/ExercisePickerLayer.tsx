/** Every exercise, to add one: a tap picks it and closes. */
import { SbBox, SbLayer, SbListRow } from '../../../ds';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { groupsLine, visibleExercises } from '../exercises/exerciseDraft';

interface PickerProps {
  title: string;
  snapshot: Snapshot;
  onPick: (exerciseId: string) => void;
  onClose: () => void;
}

export function ExercisePickerLayer({ title, snapshot, onPick, onClose }: PickerProps) {
  return (
    <SbLayer open title={title} onClose={onClose}>
      <SbBox as="ul" direction="column">
        {visibleExercises(snapshot).map((exercise) => (
          <SbBox as="li" key={exercise.id}>
            <SbListRow
              label={exercise.name}
              description={groupsLine(exercise)}
              ariaLabel={copy.routines.pickLabel(exercise.name, groupsLine(exercise))}
              start={
                <MuscleIcon
                  primary={exercise.primary}
                  secondary={exercise.secondary}
                  size={24}
                  label={exercise.name}
                />
              }
              onClick={() => onPick(exercise.id)}
            />
          </SbBox>
        ))}
      </SbBox>
    </SbLayer>
  );
}
