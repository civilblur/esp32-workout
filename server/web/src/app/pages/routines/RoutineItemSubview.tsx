/**
 * One exercise of the routine below 900 px: this routine's sets, reps and rest, and the exercise's own fields, all in
 * the routine's draft.
 */
import { useLayoutEffect, useRef } from 'react';

import { SbBox, SbButton, SbDivider, SbStepper, SbText } from '../../../ds';
import type { Exercise } from '../../../model/records';
import type { Snapshot } from '../../../model/replica';
import { formatRest, parseRest } from '../../../model/restTime';
import { copy } from '../../copy';
import { Group } from '../exercises/exerciseFields';
import {
  MAX_REPS,
  MAX_REST_S,
  MAX_SETS,
  removeItem,
  REST_STEP_S,
  setItemNumber,
  type RoutineDraft,
} from './routineDraft';
import type { Row } from './routineView';
import { SelectedExerciseFields } from './SelectedExercisePanel';

const words = copy.routines;


interface SubviewProps {
  draft: RoutineDraft;
  /** The stored records: what the exercise's choices are read from. */
  snapshot: Snapshot;
  row: Row;
  /** SAVE was pressed: its errors show. */
  tried: boolean;
  onChange: (draft: RoutineDraft) => void;
  onExerciseChange: (exercise: Exercise) => void;
  onRemoved: (draft: RoutineDraft) => void;
}

export function RoutineItemSubview({ draft, snapshot, row, tried, onChange, onExerciseChange, onRemoved }: SubviewProps) {
  const { ref, item, exercise } = row;
  // The tapped row is gone: the focus comes here.
  const root = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => root.current?.focus({ preventScroll: true }), []);

  const number = (
    field: 'sets' | 'reps' | 'restS',
    label: string,
    [min, max, step]: [number, number, number],
    [lessLabel, moreLabel]: [string, string],
    format?: (value: number) => string,
    parse?: (text: string) => number | null,
    entryHint?: string,
  ) => (
    <Group label={label}>
      <SbStepper
        label={label}
        value={item[field]}
        onValueChange={(value) => onChange(setItemNumber(draft, ref, field, value))}
        min={min}
        max={max}
        step={step}
        format={format}
        parse={parse}
        inputMode="numeric"
        entryHint={entryHint}
        size="lg"
        lessLabel={lessLabel}
        moreLabel={moreLabel}
      />
    </Group>
  );

  return (
    <SbBox
      ref={root}
      role="group"
      aria-label={exercise.name}
      tabIndex={-1}
      direction="column"
      gap="md"
      className="outline-none"
    >
      {number('sets', words.sets, [1, MAX_SETS, 1], [words.setsLess, words.setsMore])}
      {number('reps', words.reps, [1, MAX_REPS, 1], [words.repsLess, words.repsMore])}
      {number(
        'restS',
        words.rest,
        [0, MAX_REST_S, REST_STEP_S],
        [copy.exercises.restShorter, copy.exercises.restLonger],
        formatRest,
        parseRest,
        copy.exercises.restTyped,
      )}
      <SbDivider />
      <SbText variant="body" tone="description">
        {words.appliesEverywhere}
      </SbText>
      <SelectedExerciseFields snapshot={snapshot} exercise={exercise} tried={tried} onChange={onExerciseChange} />
      <SbDivider />
      <SbBox>
        <SbButton
          label={words.removeFromRoutine}
          onClick={() => onRemoved(removeItem(draft, ref))}
        />
      </SbBox>
    </SbBox>
  );
}
