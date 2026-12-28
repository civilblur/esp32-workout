/** The exercises: count, search, NEW and a row each (`WebExercises.dc.html`). */
import { SbBox, SbButton, SbCard, SbField, SbIcon, SbListRow, SbText } from '../../../ds';
import type { Exercise } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import { ExercisePicture } from '../../graphics/ExercisePicture';
import { hrefOf, navigate, openInApp } from '../../router';
import { groupsLine, usedIn, visibleExercises } from './exerciseDraft';

const words = copy.exercises;

export const newExercise = () => navigate(hrefOf({ name: 'exercise', id: 'new' }));

interface ListProps {
  snapshot: Snapshot;
  query: string;
  onQueryChange: (query: string) => void;
  selectedId: string | undefined;
  /** Wide: a panel with two more columns. Else the page itself. */
  wide: boolean;
  /** In a pane of its own: its head stays at the pane's top. @default false */
  sticky?: boolean;
}

export function ExerciseList({ snapshot, query, onQueryChange, selectedId, wide, sticky = false }: ListProps) {
  const all = visibleExercises(snapshot);
  const wanted = query.trim().toLowerCase();
  const shown = all.filter((exercise) => exercise.name.toLowerCase().includes(wanted));
  const search = (
    <SbField label={words.search} labelHidden className={wide ? 'w-48' : undefined}>
      <SbField.Input
        role="searchbox"
        placeholder={words.searchPlaceholder}
        value={query}
        onValueChange={onQueryChange}
      />
    </SbField>
  );
  const rows = (
    <SbBox as="ul" aria-label={words.list} direction="column">
      {shown.map((exercise) => (
        <SbBox as="li" key={exercise.id}>
          <Row snapshot={snapshot} exercise={exercise} selected={exercise.id === selectedId} wide={wide} />
        </SbBox>
      ))}
    </SbBox>
  );

  if (!wide) {
    return (
      <SbBox direction="column" gap="sm">
        <SbBox px="md">{search}</SbBox>
        {rows}
      </SbBox>
    );
  }
  return (
    <SbCard
      title={words.count(all.length)}
      action={
        <SbBox direction="row" gap="xs">
          {search}
          <SbButton label={words.newExercise} iconStart="plus" onClick={newExercise} />
        </SbBox>
      }
      sticky={sticky}
      className="grow-[999] basis-[30rem]"
    >
      {rows}
    </SbCard>
  );
}

interface RowProps {
  snapshot: Snapshot;
  exercise: Exercise;
  selected: boolean;
  wide: boolean;
}

function Row({ snapshot, exercise, selected, wide }: RowProps) {
  const href = hrefOf({ name: 'exercise', id: exercise.id });
  const used = usedIn(snapshot, exercise.id);
  const group = exercise.primary === null ? '' : copy.groups[exercise.primary];
  return (
    <SbListRow
      href={href}
      onClick={(event) => openInApp(href, event)}
      ariaLabel={words.rowLabel(exercise.name, group, used)}
      selected={selected}
      chevron={!wide}
      size="md"
      truncate
      label={exercise.name}
      description={groupsLine(exercise)}
      start={
        <SbBox align="center" justify="center" className="size-12 overflow-hidden border border-sb-outline">
          <ExercisePicture
            slug={exercise.picture}
            uploadId={exercise.pictureUpload}
            primary={exercise.primary}
            secondary={exercise.secondary}
            size={46}
            label={exercise.name}
          />
        </SbBox>
      }
      end={
        wide && (
          <SbBox direction="row" gap="md">
            <SbBox direction="row" gap="xs" align="center" className="w-32 text-sb-description">
              <SbIcon name={exercise.equipment} />
              <SbText variant="body" tone="inherit" truncate>
                {words.equipmentNames[exercise.equipment]}
              </SbText>
            </SbBox>
            {/* Two lines, so a list of routines shows whole. */}
            <SbText variant="body" tone="description" className="line-clamp-2 w-32">
              {used ?? words.notInRoutine}
            </SbText>
          </SbBox>
        )
      }
    />
  );
}
