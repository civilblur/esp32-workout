/**
 * The routine below 900 px (`WebRoutineEditorPhone.dc.html`): rows that open in place or in a sub-view, both variants
 * at once, and a REORDER mode with move up / move down, since touch has no drag.
 */
import { useId, useLayoutEffect, useRef, useState, type ReactNode } from 'react';

import { SbBox, SbButton, SbField, SbHeading, SbIcon, SbIconButton, SbListRow, SbText } from '../../../ds';
import type { Snapshot } from '../../../model/replica';
import { nextVariant } from '../../../model/suggestion';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { addVariant, ROUTINE_TYPES, setRoutineField, type RoutineDraft } from './routineDraft';
import { draftVariantName, exerciseRows, mainPlaces, moveTo, typeLabel, type Row } from './routineView';

const words = copy.routines;

/** A row of this page: flush with the headings, its line drawn by the list's top and its own bottom. */
const FLUSH = 'border-s-0 border-t-0 ps-0 pe-0';
const LINE = 'border-b border-sb-outline';

type InfoField = 'name' | 'short' | 'type';

export interface RoutinePhoneEditorProps {
  draft: RoutineDraft;
  snapshot: Snapshot;
  errors: { name?: string; short?: string };
  /** The row or field to give the focus to, each time it is a new one: where a sub-view or SAVE leads back. */
  focus: { key: string } | null;
  onChange: (draft: RoutineDraft) => void;
  onOpen: (key: string) => void;
  onAdd: (to: 'main' | { variant: number }) => void;
}

export function RoutinePhoneEditor(props: RoutinePhoneEditorProps) {
  const { draft, snapshot, errors, onChange, onOpen, onAdd } = props;
  const { routine } = draft;
  const [editing, setEditing] = useState<InfoField | null>(null);
  const [reordering, setReordering] = useState(false);
  /** The row last moved: its name stays in the accent, so the eye can follow it. */
  const [moved, setMoved] = useState<string | null>(null);

  // The focus follows a row that moved or closed, and goes where the page says.
  const [focus, setFocus] = useState<{ key: string } | null>(null);
  const root = useRef<HTMLDivElement>(null);
  const give = (to: { key: string } | null) => {
    if (to) root.current?.querySelector<HTMLElement>(`[data-row="${CSS.escape(to.key)}"]`)?.focus();
  };
  useLayoutEffect(() => give(focus), [focus]);
  useLayoutEffect(() => give(props.focus), [props.focus]);

  const ids = { routine: useId(), exercises: useId(), variants: useId() };

  const main = exerciseRows(draft, snapshot, 'main');
  const blockAt = routine.items.findIndex((item) => item.kind === 'variant_block');
  const names = routine.variants.map((_, i) => draftVariantName(routine, i));
  const next = routine.variants.length > 0 ? nextVariant(snapshot, routine) : -1;

  const move = (key: string, direction: 'up' | 'down', changed: RoutineDraft) => {
    setMoved(key);
    setFocus({ key: `${direction}:${key}` });
    onChange(changed);
  };

  const info = (field: InfoField, label: string, value: string, name: string) => {
    const error = field === 'type' ? undefined : errors[field];
    if (editing !== field && !error) {
      return (
        <SbBox as="li">
          <SbListRow
            size="md"
            label={label}
            value={value}
            chevron
            ariaLabel={name}
            data-row={field}
            onClick={() => setEditing(field)}
            className={FLUSH}
          />
        </SbBox>
      );
    }
    const close = () => setEditing(null);
    const keys = (event: { key: string; preventDefault: () => void }) => {
      if (event.key !== 'Enter' && event.key !== 'Escape') return;
      // Else the key would press the row that gets the focus.
      event.preventDefault();
      close();
      setFocus({ key: field });
    };
    const types: string[] = [...ROUTINE_TYPES];
    if (!types.includes(routine.type)) types.push(routine.type);
    return (
      <SbBox as="li" direction="row" gap="md" align="center" className={`min-h-14 py-sb-2xs ${LINE}`}>
        <SbText variant="body" aria-hidden="true">
          {label}
        </SbText>
        <SbField label={label} labelHidden error={error} className="grow">
          {field === 'type' ? (
            <SbField.Select
              autoFocus
              value={routine.type}
              options={types.map((type) => ({ value: type, label: typeLabel(type) }))}
              onValueChange={(type) => onChange(setRoutineField(draft, 'type', type))}
              onBlur={close}
              onKeyDown={keys}
            />
          ) : (
            <SbField.Input
              data-row={field}
              autoFocus={editing === field}
              value={routine[field] ?? ''}
              onValueChange={(text) => onChange(setRoutineField(draft, field, text))}
              onFocus={() => setEditing(field)}
              onBlur={close}
              onKeyDown={keys}
            />
          )}
        </SbField>
      </SbBox>
    );
  };

  /** A row of REORDER mode. */
  const moveRow = (
    key: string,
    icon: ReactNode,
    name: string,
    places: number[],
    index: number,
    list: Row['ref'],
    labels: { up: string; down: string },
  ) => {
    const at = places.indexOf(index);
    const button = (direction: 'up' | 'down', to: number | undefined) => (
      <SbIconButton
        icon={direction}
        variant="secondary"
        className={moved === key && to !== undefined ? 'border-sb-accent' : undefined}
        label={labels[direction]}
        data-row={`${direction}:${key}`}
        aria-disabled={to === undefined || undefined}
        onClick={() => to !== undefined && move(key, direction, moveTo(draft, list, to))}
      />
    );
    return (
      <SbBox as="li" key={key} direction="row" gap="sm" align="center" className={`min-h-16 py-sb-xs ${LINE}`}>
        <SbBox as="span" aria-hidden="true">
          {icon}
        </SbBox>
        <SbText variant="title" tone={moved === key ? 'accent' : 'default'} truncate className="min-w-0 grow">
          {name}
        </SbText>
        <SbBox direction="row" gap="2xs">
          {button('up', places[at - 1])}
          {button('down', places[at + 1])}
        </SbBox>
      </SbBox>
    );
  };

  const exerciseRow = (row: Row, places: number[]) => {
    const { item, exercise, key } = row;
    const icon = (
      <MuscleIcon primary={exercise.primary} secondary={exercise.secondary} size={40} label={exercise.name} />
    );
    if (reordering) {
      return moveRow(key, icon, exercise.name, places, row.ref.index, row.ref, {
        up: words.moveUpLabel(exercise.name),
        down: words.moveDownLabel(exercise.name),
      });
    }
    return (
      <SbBox as="li" key={key}>
        <SbListRow
          label={exercise.name}
          description={words.plan(item.sets, item.reps, item.restS)}
          start={
            <SbBox as="span" aria-hidden="true">
              {icon}
            </SbBox>
          }
          chevron
          truncate
          ariaLabel={words.planLabel(exercise.name, item.sets, item.reps, item.restS)}
          data-row={key}
          onClick={() => onOpen(key)}
          className={`${FLUSH} min-h-16`}
        />
      </SbBox>
    );
  };

  /** The Variant row, at the block's place in the main list. */
  const blockRow = (places: number[]) => {
    const icon = <SbIcon name="branch" size="lg" className="text-sb-description" />;
    if (reordering) {
      const ref = { list: 'main', index: blockAt } as const;
      return moveRow('block', icon, words.variant, places, blockAt, ref, {
        up: words.moveBlockUp,
        down: words.moveBlockDown,
      });
    }
    return (
      <SbBox as="li" key="block" direction="row" gap="sm" align="center" className={`min-h-16 py-sb-xs ${LINE}`}>
        {icon}
        <SbBox direction="column" gap="2xs">
          <SbText variant="title">{words.variant}</SbText>
          <SbText variant="body" tone="description">
            {words.onePerSession(...names)}
          </SbText>
        </SbBox>
      </SbBox>
    );
  };

  const places = mainPlaces(draft, main);
  const before = main.filter((row) => blockAt < 0 || row.ref.index < blockAt);
  const after = main.filter((row) => blockAt >= 0 && row.ref.index > blockAt);
  const nextName = draftVariantName(routine, routine.variants.length);

  return (
    <SbBox ref={root} direction="column" gap="lg">
      <SbBox as="section" aria-labelledby={ids.routine} direction="column" gap="2xs">
        <SbHeading level={2} id={ids.routine}>
          {words.routine}
        </SbHeading>
        <SbBox as="ul" direction="column" className="border-t border-sb-outline">
          {info('name', words.rowName, routine.name, words.changeName(routine.name))}
          {info('short', words.rowShort, routine.short ?? '', words.changeShort(routine.short ?? ''))}
          {info('type', words.rowType, typeLabel(routine.type), words.changeType(typeLabel(routine.type)))}
        </SbBox>
      </SbBox>

      <SbBox as="section" aria-labelledby={ids.exercises} direction="column">
        <SbBox direction="row" gap="sm" align="center" justify="between">
          <SbHeading level={2} id={ids.exercises}>
            {words.exercisesHeading}
          </SbHeading>
          <SbButton
            variant={reordering ? 'primary' : 'secondary'}
            iconStart={reordering ? 'check' : 'reorder'}
            label={reordering ? words.done : words.reorder}
            onClick={() => {
              setReordering(!reordering);
              setMoved(null);
            }}
          />
        </SbBox>
        <SbBox as="ul" aria-label={words.exercisesHeading} direction="column" className="border-t border-sb-outline">
          {before.map((row) => exerciseRow(row, places))}
          {blockAt >= 0 && blockRow(places)}
          {after.map((row) => exerciseRow(row, places))}
        </SbBox>
        <SbBox mt="sm">
          <SbButton
            data-row="add:main"
            iconStart="plus"
            label={words.addExercise}
            ariaLabel={words.addExerciseTo(routine.name)}
            onClick={() => onAdd('main')}
          />
        </SbBox>
      </SbBox>

      <SbBox as="section" aria-labelledby={ids.variants} direction="column" gap="2xs">
        <SbHeading level={2} id={ids.variants}>
          {words.variants}
        </SbHeading>
        {names.length > 0 && (
          <SbBox direction="column" className="border-t border-sb-outline">
            {names.map((name, i) => {
              const rows = exerciseRows(draft, snapshot, i);
              const own = rows.map((row) => row.ref.index);
              return (
                <SbBox key={i} role="group" aria-label={words.variantList(name)} direction="column">
                  <SbBox direction="row" gap="sm" align="center" className={`min-h-14 ${LINE}`}>
                    <SbText variant="title" className="tabular-nums">
                      {name}
                    </SbText>
                    {i === next && (
                      <SbText variant="label" tone="accent">
                        {words.nextTag}
                      </SbText>
                    )}
                    <SbButton
                      data-row={`add:${i}`}
                      iconStart="plus"
                      label={words.addTo(name)}
                      ariaLabel={words.addToVariantLabel(name)}
                      onClick={() => onAdd({ variant: i })}
                      className="ms-auto"
                    />
                  </SbBox>
                  <SbBox as="ul" direction="column">
                    {rows.map((row) => exerciseRow(row, own))}
                  </SbBox>
                </SbBox>
              );
            })}
          </SbBox>
        )}
        <SbBox mt="xs">
          <SbButton
            iconStart="plus"
            label={words.addVariant}
            ariaLabel={words.addVariantNamed(nextName)}
            onClick={() => onChange(addVariant(draft))}
          />
        </SbBox>
      </SbBox>
    </SbBox>
  );
}
