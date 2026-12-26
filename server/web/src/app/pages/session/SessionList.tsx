/** The session's exercises (`WebSession.dc.html`): wide a cut card of 64 px rows, else 48 px rows that scroll. */
import { SbCard, SbScroll, SbText } from '../../../ds';
import type { SessionRow } from '../../../model/session';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { groupsLine } from '../exercises/exerciseDraft';

const words = copy.session;

interface ListProps {
  rows: SessionRow[];
  selected: number;
  onSelect: (index: number) => void;
  wide: boolean;
}

export function SessionList({ rows, selected, onSelect, wide }: ListProps) {
  const items = rows.map((row, at) => (
    <li key={row.exercise.id}>
      <Row row={row} shown={at === selected} wide={wide} onSelect={() => onSelect(at)} />
    </li>
  ));
  if (wide) {
    return (
      <SbCard title={words.exercises}>
        {/* Edge to edge, as a card's button rows. */}
        <ul className="-mx-(--sb-card-px)">{items}</ul>
      </SbCard>
    );
  }
  return (
    // In a window too short for the list and the form (`SessionForm`), it takes its own height and comes after the form.
    <SbScroll className="grow border-b border-sb-outline [@container_session-room_(height<27rem)]:flex-none [@container_session-room_(height<27rem)]:border-t">
      <ul aria-label={words.exercisesLabel}>{items}</ul>
    </SbScroll>
  );
}

interface RowProps {
  row: SessionRow;
  shown: boolean;
  wide: boolean;
  onSelect: () => void;
}

/** Done sets solid, the next in the accent on the shown row, the rest dim; past the plan, a bar for each set done. */
function SetBars({ done, sets, shown, wide }: { done: number; sets: number; shown: boolean; wide: boolean }) {
  return (
    <span aria-hidden="true" className="flex flex-none gap-sb-2xs">
      {Array.from({ length: Math.max(sets, done) }, (_, k) => {
        const fill = k < done ? 'bg-sb-on-surface' : shown && k === done ? 'bg-sb-accent' : 'bg-sb-disabled';
        return <span key={k} className={`h-[3px] ${wide ? 'w-4' : 'w-3'} ${fill}`} />;
      })}
    </span>
  );
}

function Row({ row, shown, wide, onSelect }: RowProps) {
  const { exercise, done, sets, tag } = row;
  const lit = shown || done >= sets;
  const name = (
    <SbText variant={wide ? 'title' : 'body'} tone={lit ? 'default' : 'description'} truncate className="grow">
      {exercise.name}
    </SbText>
  );
  const tagText = tag && (
    <SbText variant="label" tone="description" className="flex-none">
      {tag}
    </SbText>
  );
  const bars = <SetBars done={done} sets={sets} shown={shown} wide={wide} />;
  const mark = shown ? 'border-sb-accent bg-(image:--sb-gradient-accent-fade)' : 'border-transparent';
  return (
    <button
      type="button"
      aria-label={words.rowLabel(exercise.name, tag, done, sets, shown)}
      aria-current={shown || undefined}
      onClick={onSelect}
      className={`sb-state-layer sb-state-line flex w-full items-center gap-sb-sm border-s-2 ps-[calc(var(--sb-space-md)-2px)] pe-sb-md text-start ${wide ? 'h-16' : 'h-12'} ${mark}`}
    >
      {wide ? (
        <>
          <MuscleIcon
            primary={exercise.primary}
            secondary={exercise.secondary}
            size={24}
            label={exercise.primary === null ? exercise.name : copy.trains(groupsLine(exercise))}
          />
          <span className="flex min-w-0 grow flex-col gap-sb-2xs">
            {name}
            <span className="flex h-4 items-center gap-sb-xs">
              {bars}
              {tagText}
            </span>
          </span>
        </>
      ) : (
        <>
          {name}
          {tagText}
          {bars}
        </>
      )}
    </button>
  );
}
