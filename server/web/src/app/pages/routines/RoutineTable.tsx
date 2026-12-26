/**
 * The exercises in session order (`WebRoutineEditor.dc.html`): the Variant row at its place holds the variants' tabs
 * and the shown one's rows. A row moves by its drag handle: dragged with a mouse, a finger or a pen, or with the arrow
 * keys (`rowDrag`).
 */
import { useEffect, useId, useLayoutEffect, useRef, useState } from 'react';

import { SbBox, SbButton, SbCard, SbField, SbIconButton, SbListRow, SbScroll, SbSegmented, SbText } from '../../../ds';
import type { Snapshot } from '../../../model/replica';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { groupsLine } from '../exercises/exerciseDraft';
import { addVariant, removeItem, setItemNumber, type ItemRef, type RoutineDraft } from './routineDraft';
import { DRAG_ROW_CLASS, dragRowProps, useRowDrag } from './rowDrag';
import { draftVariantName, exerciseRows, mainPlaces as placesOf, moveTo, type Row } from './routineView';

const words = copy.routines;

/** The mockup's columns: handle, muscles, exercise, sets × reps, rest, remove. */
const COLUMNS = 'grid grid-cols-[44px_24px_minmax(9rem,1fr)_120px_84px_44px] items-center gap-sb-xs';
const BLOCK_KEY = 'block';

export interface RoutineTableProps {
  draft: RoutineDraft;
  snapshot: Snapshot;
  /** The variant whose rows show, from 0. */
  variant: number;
  selectedId: string | undefined;
  onChange: (draft: RoutineDraft) => void;
  onVariantChange: (variant: number) => void;
  onSelect: (exerciseId: string) => void;
  /**
   * With the selected exercise as a panel (`WebTablet.dc.html`): a row's exercise (its name, with a chevron, and its
   * icon) opens it. Focusing the row's numbers does not. @default undefined
   */
  onOpen?: (exerciseId: string) => void;
  onAdd: (to: 'main' | { variant: number }) => void;
  /** A number is being typed and not yet committed. */
  onTyping: (typing: boolean) => void;
}

/** What moving needs of one list. */
interface Mover {
  ref: ItemRef;
  /** The indexes it can move to, in order: its own list's rows that show. */
  places: number[];
}

export function RoutineTable(props: RoutineTableProps) {
  const { draft, snapshot, variant, onChange, onAdd, onVariantChange } = props;
  const { routine } = draft;
  const blockAt = routine.items.findIndex((item) => item.kind === 'variant_block');
  const hasVariants = blockAt >= 0 || routine.variants.length > 0;
  const shown = Math.min(variant, Math.max(routine.variants.length - 1, 0));
  const shownName = routine.variants.length > 0 ? draftVariantName(routine, shown) : '';
  const nextName = draftVariantName(routine, routine.variants.length);

  const main = exerciseRows(draft, snapshot, 'main');
  const rows = hasVariants ? exerciseRows(draft, snapshot, shown) : [];
  // The variant block is an entry of the main list like any other.
  const mainPlaces = placesOf(draft, main);
  const before = main.filter((row) => blockAt < 0 || row.ref.index < blockAt);
  const after = main.filter((row) => blockAt >= 0 && row.ref.index > blockAt);

  const root = useRef<HTMLDivElement>(null);
  const hintId = useId();
  const drag = useRowDrag();

  // A moved row may lose the focus when its element is moved: give it back to its handle.
  const [moved, setMoved] = useState<{ key: string } | null>(null);
  /** Read out after a move: the row's name and its new place. */
  const [announced, setAnnounced] = useState('');
  useLayoutEffect(() => {
    if (moved) root.current?.querySelector<HTMLElement>(`[data-move="${CSS.escape(moved.key)}"]`)?.focus();
  }, [moved]);

  const handle = ({ ref, places }: Mover, key: string, label: string, name: string) => ({
    icon: 'drag' as const,
    tone: 'description' as const,
    label,
    'aria-describedby': hintId,
    'data-move': key,
    ...drag({
      places,
      at: ref.index,
      onMove: (to, position) => {
        setMoved({ key });
        setAnnounced(words.movedTo(name, position + 1, places.length));
        onChange(moveTo(draft, ref, to));
      },
    }),
  });

  const exerciseRow = (row: Row, places: number[], dashed: boolean) => {
    const { ref, item, exercise } = row;
    const selected = exercise.id === props.selectedId;
    const number = (field: 'sets' | 'reps' | 'restS', label: string, width: string) => (
      <NumberCell
        label={label}
        value={item[field]}
        className={width}
        onCommit={(value) => onChange(setItemNumber(draft, ref, field, value))}
        onTyping={props.onTyping}
      />
    );
    return (
      <SbBox
        as="li"
        key={row.key}
        {...dragRowProps}
        // Moving a row is not choosing it: the drag handle's focus leaves the selection.
        onFocus={(event) => {
          if (!event.target.hasAttribute('data-move')) props.onSelect(exercise.id);
        }}
        className={`${COLUMNS} min-h-16 border-b border-sb-outline py-sb-xs ${DRAG_ROW_CLASS} ${dashed ? 'border-dashed' : ''}`}
      >
        <SbIconButton {...handle({ ref, places }, row.key, words.moveLabel(exercise.name), exercise.name)} />
        {/* A pointer on the icon opens the exercise as its name does (the name is the one in the Tab order). */}
        <span onClick={props.onOpen && (() => props.onOpen?.(exercise.id))} className={props.onOpen && 'cursor-pointer'}>
          <MuscleIcon
            primary={exercise.primary}
            secondary={exercise.secondary}
            size={24}
            label={exercise.primary === null ? exercise.name : copy.trains(groupsLine(exercise))}
          />
        </span>
        <SbListRow
          label={exercise.name}
          description={groupsLine(exercise)}
          badgeLabel={ref.list === 'variant' ? shownName : undefined}
          selected={selected}
          chevron={props.onOpen !== undefined}
          onClick={() => (props.onOpen ? props.onOpen(exercise.id) : props.onSelect(exercise.id))}
          // In the row's column, not edge to edge as a card's rows are.
          className="mx-0 w-full min-w-0 border-b-0 border-t-0 px-sb-xs"
        />
        <SbBox direction="row" gap="xs" align="center">
          {number('sets', words.setsLabel(exercise.name), 'w-12')}
          <SbText variant="body" tone="description">
            {words.times}
          </SbText>
          {number('reps', words.repsLabel(exercise.name), 'w-12')}
        </SbBox>
        <SbBox direction="row" gap="xs" align="center">
          {number('restS', words.restLabel(exercise.name), 'w-14')}
          <SbText variant="body" tone="description">
            {words.seconds}
          </SbText>
        </SbBox>
        <SbIconButton
          icon="close"
          tone="description"
          label={words.removeLabel(exercise.name)}
          onClick={() => onChange(removeItem(draft, ref))}
        />
      </SbBox>
    );
  };

  const block = hasVariants && (
    <SbBox
      as="li"
      key={BLOCK_KEY}
      {...(blockAt >= 0 ? dragRowProps : {})}
      className={`border-b border-sb-outline ${DRAG_ROW_CLASS}`}
    >
      <SbBox direction="row" gap="xs" align="center" className="min-h-16 py-sb-xs">
        {blockAt >= 0 && (
          <SbIconButton
            {...handle(
              { ref: { list: 'main', index: blockAt }, places: mainPlaces },
              BLOCK_KEY,
              words.moveBlock,
              words.variant,
            )}
          />
        )}
        <SbBox direction="row" gap="lg" align="center" wrap>
          <SbText variant="title">{words.variant}</SbText>
          <SbBox direction="row" gap="2xs" align="center">
            {routine.variants.length > 0 && (
              <SbSegmented
                label={words.variantsOf(routine.name)}
                value={String(shown)}
                options={routine.variants.map((_, i) => ({ value: String(i), label: draftVariantName(routine, i) }))}
                onValueChange={(value) => onVariantChange(Number(value))}
              />
            )}
            <SbIconButton
              icon="plus"
              tone="description"
              label={words.addVariantNamed(nextName)}
              onClick={() => {
                onChange(addVariant(draft));
                onVariantChange(routine.variants.length);
              }}
            />
          </SbBox>
        </SbBox>
      </SbBox>
      {routine.variants.length > 0 && (
        <SbBox direction="column" gap="xs" align="start" mb="md" ps="sm" className="ms-12 border-s border-sb-outline">
          <SbBox as="ul" aria-label={words.variantList(shownName)} direction="column" className="self-stretch">
            {rows.map((row) =>
              exerciseRow(
                row,
                rows.map((each) => each.ref.index),
                true,
              ),
            )}
          </SbBox>
          <SbButton variant="ghost" iconStart="plus" label={words.addTo(shownName)} onClick={() => onAdd({ variant: shown })} />
        </SbBox>
      )}
    </SbBox>
  );

  return (
    <SbCard title={words.inOrder}>
      <SbText variant="body" id={hintId} className="sr-only">
        {words.moveHint}
      </SbText>
      <SbBox aria-live="polite" className="sr-only">
        {announced}
      </SbBox>
      <SbScroll axis="x">
        <SbBox ref={root} direction="column" className="min-w-[32rem]">
          <SbBox aria-hidden="true" className={`${COLUMNS} border-b border-sb-outline pb-sb-xs`}>
            {['', '', words.colExercise, words.colSetsReps, words.colRest, ''].map((header, i) => (
              <SbText key={i} variant="label" tone="description">
                {header}
              </SbText>
            ))}
          </SbBox>
          <SbBox as="ul" aria-label={words.inOrder} direction="column">
            {before.map((row) => exerciseRow(row, mainPlaces, false))}
            {block}
            {after.map((row) => exerciseRow(row, mainPlaces, false))}
          </SbBox>
        </SbBox>
      </SbScroll>
      <SbBox direction="row" gap="sm" wrap>
        <SbButton iconStart="plus" label={words.addExercise} onClick={() => onAdd('main')} />
        {!hasVariants && (
          <SbButton
            variant="ghost"
            iconStart="plus"
            label={words.addVariant}
            onClick={() => {
              onChange(addVariant(draft));
              onVariantChange(0);
            }}
          />
        )}
      </SbBox>
    </SbCard>
  );
}

interface NumberCellProps {
  label: string;
  value: number;
  className: string;
  onCommit: (value: number) => void;
  onTyping: (typing: boolean) => void;
}

/** A number typed in full, taken on blur or Enter; anything but digits brings the old one back. */
function NumberCell({ label, value, className, onCommit, onTyping }: NumberCellProps) {
  const [text, setText] = useState<string | null>(null);

  // A row can go while a number is in it (a sync hid its exercise): nothing is being typed then.
  const pending = useRef(false);
  const forget = useRef(onTyping);
  useEffect(
    () => () => {
      if (pending.current) forget.current(false);
    },
    [],
  );

  const commit = () => {
    if (text === null) return;
    setText(null);
    pending.current = false;
    onTyping(false);
    if (/^\d+$/.test(text.trim())) onCommit(Number(text));
  };

  return (
    <SbField label={label} labelHidden className={className}>
      <SbField.Input
        inputMode="numeric"
        value={text ?? String(value)}
        onValueChange={(next) => {
          setText(next);
          pending.current = next !== String(value);
          onTyping(pending.current);
        }}
        onBlur={commit}
        onKeyDown={(event) => {
          if (event.key === 'Enter') commit();
        }}
        className="px-0 text-center tabular-nums"
      />
    </SbField>
  );
}
